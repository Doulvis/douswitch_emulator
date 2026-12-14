// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: 2023 yuzu Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/fs/file.h"
#include "common/fs/fs.h"
#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/settings.h"
#include "common/thread.h"
#include "core/hle/service/acc/profile_manager.h"
#include "core/play_time_manager.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <mutex>
#include <system_error>

namespace PlayTime {

namespace {

struct PlayTimeElement {
    ProgramId program_id;
    PlayTime play_time;
};

std::optional<std::filesystem::path> GetCurrentUserPlayTimePath() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::PlayTimeDir) /
           "playtime.bin";
}

std::filesystem::path WithSuffix(std::filesystem::path path, const char* suffix) {
    path += suffix;
    return path;
}

std::uintmax_t SizeOf(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    return ec ? 0 : size;
}

bool ExistsAt(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

/// Reads one play time file; false if it cannot be read or is not one (size, read error)
[[nodiscard]] bool ReadElements(const std::filesystem::path& path, PlayTimeDatabase& out) {
    const auto size = SizeOf(path);
    if (size % sizeof(PlayTimeElement) != 0) {
        return false;
    }
    std::vector<PlayTimeElement> elements(size / sizeof(PlayTimeElement));
    if (!elements.empty()) {
        Common::FS::IOFile file{path, Common::FS::FileAccessMode::Read,
                                Common::FS::FileType::BinaryFile};
        if (!file.IsOpen() || file.ReadSpan<PlayTimeElement>(elements) != elements.size()) {
            return false;
        }
    }
    out.clear();
    for (const auto& [program_id, play_time] : elements) {
        if (program_id != 0) {
            out[program_id] = play_time;
        }
    }
    return true;
}

[[nodiscard]] bool ReadPlayTimeFile(PlayTimeDatabase& out_play_time_db) {
    const auto filename = GetCurrentUserPlayTimePath();

    if (!filename.has_value()) {
        LOG_ERROR(Frontend, "Failed to get current user path");
        return false;
    }

    out_play_time_db.clear();
    const auto& path = filename.value();
    const auto backup = WithSuffix(path, ".bak");

    if (!ExistsAt(path) && !ExistsAt(backup)) {
        return true;
    }
    // An empty file, with a backup beside it, is a write that did not end: the backup is
    // the last complete one
    const bool empty_with_backup = SizeOf(path) == 0 && SizeOf(backup) > 0;
    if (ExistsAt(path) && !empty_with_backup && ReadElements(path, out_play_time_db)) {
        return true;
    }
    if (ReadElements(backup, out_play_time_db) && !out_play_time_db.empty()) {
        LOG_WARNING(Frontend, "Play time file unreadable or empty, its backup is used");
        return true;
    }
    // Neither can be read: the file is kept aside, not written over with an empty database
    if (ExistsAt(path)) {
        std::error_code ec;
        std::filesystem::rename(path, WithSuffix(path, ".unreadable"), ec);
    }
    return false;
}

[[nodiscard]] bool WritePlayTimeFile(const PlayTimeDatabase& play_time_db) {
    // Saved by the play time thread and on exit: one at a time
    static std::mutex write_mutex;
    std::scoped_lock lock{write_mutex};

    const auto filename = GetCurrentUserPlayTimePath();

    if (!filename.has_value()) {
        LOG_ERROR(Frontend, "Failed to get current user path");
        return false;
    }

    std::vector<PlayTimeElement> elements;
    elements.reserve(play_time_db.size());

    for (auto& [program_id, play_time] : play_time_db) {
        if (program_id != 0) {
            elements.push_back(PlayTimeElement{program_id, play_time});
        }
    }

    // Written beside, then put in place: the file was truncated first, so a stop at the wrong
    // moment left it empty and every play time was lost
    const auto& path = filename.value();
    const auto temp = WithSuffix(path, ".tmp");
    {
        Common::FS::IOFile file{temp, Common::FS::FileAccessMode::Write,
                                Common::FS::FileType::BinaryFile};
        if (!file.IsOpen() || file.WriteSpan<PlayTimeElement>(elements) != elements.size() ||
            !file.Flush()) {
            LOG_ERROR(Frontend, "Failed to write play time file: {}",
                      Common::FS::PathToUTF8String(temp));
            return false;
        }
    }
    std::error_code ec;
    const auto backup = WithSuffix(path, ".bak");
    if (SizeOf(path) > 0) {
        std::filesystem::copy_file(path, backup, std::filesystem::copy_options::overwrite_existing,
                                   ec);
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        // Replaced in place then (the file may be held open by another program a moment)
        std::filesystem::remove(temp, ec);
        Common::FS::IOFile file{path, Common::FS::FileAccessMode::Write,
                                Common::FS::FileType::BinaryFile};
        if (!file.IsOpen() || file.WriteSpan<PlayTimeElement>(elements) != elements.size()) {
            LOG_ERROR(Frontend, "Failed to open play time file: {}",
                      Common::FS::PathToUTF8String(path));
            return false;
        }
    }
    if (elements.empty()) {
        // Every play time was reset on purpose: the backup must not bring them back
        std::filesystem::remove(backup, ec);
    }
    return true;
}

} // namespace

PlayTimeManager::PlayTimeManager() : running_program_id() {
    if (!ReadPlayTimeFile(database)) {
        LOG_ERROR(Frontend, "Failed to read play time database! Resetting to default.");
    }
}

PlayTimeManager::~PlayTimeManager() {
    Save();
}

void PlayTimeManager::SetProgramId(u64 program_id) {
    running_program_id = program_id;
}

void PlayTimeManager::Start() {
    play_time_thread = std::jthread([&](std::stop_token stop_token) { AutoTimestamp(stop_token); });
}

void PlayTimeManager::Stop() {
    play_time_thread = {};
}

void PlayTimeManager::AutoTimestamp(std::stop_token stop_token) {
    Common::SetCurrentThreadName("PlayTimeReport");

    using namespace std::literals::chrono_literals;
    using std::chrono::seconds;
    using std::chrono::steady_clock;

    auto timestamp = steady_clock::now();

    const auto GetDuration = [&]() -> u64 {
        const auto last_timestamp = std::exchange(timestamp, steady_clock::now());
        const auto duration = std::chrono::duration_cast<seconds>(timestamp - last_timestamp);
        return static_cast<u64>(duration.count());
    };

    while (!stop_token.stop_requested()) {
        Common::StoppableTimedWait(stop_token, 30s);

        database[running_program_id] += GetDuration();
        Save();
    }
}

void PlayTimeManager::Save() {
    if (!WritePlayTimeFile(database)) {
        LOG_ERROR(Frontend, "Failed to update play time database!");
    }
}

u64 PlayTimeManager::GetPlayTime(u64 program_id) const {
    auto it = database.find(program_id);
    if (it != database.end()) {
        return it->second;
    } else {
        return 0;
    }
}

void PlayTimeManager::SetPlayTime(u64 program_id, u64 play_time) {
    database[program_id] = play_time;
    Save();
}

void PlayTimeManager::ResetProgramPlayTime(u64 program_id) {
    database.erase(program_id);
    Save();
}

std::string PlayTimeManager::GetReadablePlayTime(u64 t) {
    return t > 0 ? std::format("{:02}:{:02}:{:02}", t / 3600, (t / 60) % 60, t % 60)
        : std::string{};
}

std::string PlayTimeManager::GetPlayTimeHours(u64 time_seconds) {
    return std::format("{}", time_seconds / 3600);
}

std::string PlayTimeManager::GetPlayTimeMinutes(u64 time_seconds) {
    return std::format("{}", (time_seconds % 3600) / 60);
}

std::string PlayTimeManager::GetPlayTimeSeconds(u64 time_seconds) {
    return std::format("{}", time_seconds % 60);
}

} // namespace PlayTime
