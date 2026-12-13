// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "qt_common/config/uisettings.h"
#include "yuzu/douswitch/sounds.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace Douswitch {

namespace {

constexpr int SampleRate = 44100;

enum class Wave { Sine, Triangle, Square };

struct Tone {
    double freq;
    double start;    // seconds
    double duration; // seconds
    double gain;
    Wave wave = Wave::Sine;
};

double Oscillator(Wave wave, double phase) {
    switch (wave) {
    case Wave::Triangle:
        return 2.0 * std::abs(2.0 * (phase - std::floor(phase + 0.5))) - 1.0;
    case Wave::Square:
        return phase - std::floor(phase) < 0.5 ? 1.0 : -1.0;
    case Wave::Sine:
    default:
        return std::sin(2.0 * 3.14159265358979 * phase);
    }
}

/// Builds a 16-bit mono WAV file in memory from a few enveloped tones
std::vector<char> Render(const std::vector<Tone>& tones) {
    double length = 0;
    for (const auto& t : tones) {
        length = std::max(length, t.start + t.duration + 0.02);
    }
    const auto frames = static_cast<std::size_t>(length * SampleRate);
    std::vector<double> mix(frames, 0.0);
    for (const auto& t : tones) {
        const auto first = static_cast<std::size_t>(t.start * SampleRate);
        const auto count = static_cast<std::size_t>(t.duration * SampleRate);
        for (std::size_t i = 0; i < count && first + i < frames; ++i) {
            const double time = static_cast<double>(i) / SampleRate;
            const double attack = std::min(1.0, time / 0.005);
            const double decay = std::exp(-6.9 * time / t.duration); // ~ -60 dB at the end
            mix[first + i] += Oscillator(t.wave, t.freq * time) * t.gain * attack * decay;
        }
    }

    const auto data_bytes = static_cast<std::uint32_t>(frames * 2);
    std::vector<char> wav(44 + data_bytes);
    const auto put32 = [&](std::size_t at, std::uint32_t v) { std::memcpy(&wav[at], &v, 4); };
    const auto put16 = [&](std::size_t at, std::uint16_t v) { std::memcpy(&wav[at], &v, 2); };
    std::memcpy(&wav[0], "RIFF", 4);
    put32(4, 36 + data_bytes);
    std::memcpy(&wav[8], "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1); // PCM
    put16(22, 1); // mono
    put32(24, SampleRate);
    put32(28, SampleRate * 2);
    put16(32, 2);
    put16(34, 16);
    std::memcpy(&wav[36], "data", 4);
    put32(40, data_bytes);
    for (std::size_t i = 0; i < frames; ++i) {
        const double v = std::clamp(mix[i] * 1.6, -1.0, 1.0);
        put16(44 + i * 2, static_cast<std::uint16_t>(static_cast<std::int16_t>(v * 32767)));
    }
    return wav;
}

const std::vector<char>& Get(Sound sound) {
    static const std::array<std::vector<char>, 6> sounds{
        Render({{1320, 0, 0.045, 0.06, Wave::Triangle}}),
        Render({{880, 0, 0.08, 0.1}, {1320, 0.05, 0.12, 0.1}}),
        Render({{740, 0, 0.07, 0.09}, {494, 0.045, 0.1, 0.08}}),
        Render({{1046, 0, 0.06, 0.08, Wave::Triangle}}),
        Render({{523, 0, 0.35, 0.09},
                {659, 0.07, 0.31, 0.09},
                {784, 0.14, 0.27, 0.09},
                {1046, 0.21, 0.23, 0.09}}),
        Render({{220, 0, 0.14, 0.12, Wave::Square}, {196, 0.12, 0.18, 0.1, Wave::Square}}),
    };
    return sounds[static_cast<std::size_t>(sound)];
}

} // namespace

void Play(Sound sound) {
    if (!UISettings::values.douswitch_sounds.GetValue()) {
        return;
    }
#ifdef _WIN32
    const auto& wav = Get(sound);
    PlaySoundA(wav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#else
    (void)Get;
    (void)sound;
#endif
}

} // namespace Douswitch
