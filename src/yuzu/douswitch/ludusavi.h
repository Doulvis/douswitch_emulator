// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <vector>

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "common/common_types.h"

namespace Douswitch {

/// Ludusavi (https://github.com/mtkennerly/ludusavi), driven through its command line: Douswitch
/// lists its games in a secondary manifest that Ludusavi's config points to, so they show in
/// Ludusavi too, and backs them up or restores them from the console interface
class Ludusavi : public QObject {
    Q_OBJECT

public:
    struct Game {
        QString title;
        u64 program_id{};
    };

    struct Backup {
        QString id;
        QDateTime when;
        bool locked = false;
        QString comment;
    };

    using Done = std::function<void(bool ok, const QString& message)>;

    explicit Ludusavi(QObject* parent = nullptr);

    /// Looks for ludusavi.exe again (setting, PATH, usual folders)
    void Locate();
    QString Executable() const {
        return executable;
    }
    bool Found() const {
        return !executable.isEmpty();
    }
    QString Version() const {
        return version;
    }

    /// The name a game has in Ludusavi
    QString NameFor(const Game& game) const;
    /// Writes the manifest of the games; their names in Ludusavi are kept
    void WriteManifest(const QVector<Game>& games);
    QString ManifestPath() const;

    /// Whether Ludusavi's config lists the manifest
    bool IsRegistered();
    /// Adds the manifest to Ludusavi's config, or removes it
    bool SetRegistered(bool registered, QString& error);

    /// Where Ludusavi keeps its backups (its config's backup folder)
    QString BackupFolder();

    /// Backups of every game, by name in Ludusavi, the newest first, as last read: reading them
    /// takes Ludusavi about a second, so it is done in the background (RefreshBackups)
    const QHash<QString, QVector<Backup>>& KnownBackups() const {
        return backups_cache;
    }
    /// Whether a first reading of the backups ended
    bool BackupsKnown() const {
        return backups_known;
    }
    /// Reads the backups again in the background if they may have changed (never read, or
    /// marked by ForgetBackups); `done` runs on this thread when the new list is there.
    /// Returns false when there was nothing to read again.
    bool RefreshBackups(std::function<void()> done);
    /// The backups changed (a copy, a restore): the next RefreshBackups reads them again
    void ForgetBackups() {
        backups_stale = true;
    }

    bool Busy() const {
        return busy;
    }
    void BackUp(const QStringList& names, Done done);
    void Restore(const QString& name, const QString& backup_id, Done done);

private:
    QByteArray RunSync(const QStringList& args, bool* ok = nullptr);
    /// `counts_as_busy`: a backup or a restore, during which no other one starts
    void RunAsync(const QStringList& args, std::function<void(int, QByteArray, QByteArray)> done,
                  bool counts_as_busy = true);
    QString ConfigFile();
    /// "config show --api", kept a few seconds: the saves menu asks it twice per repaint
    QByteArray ConfigJson();
    void ForgetConfig() {
        config_age.invalidate();
    }

    QString executable;
    QString version;
    QHash<QString, QString> names; ///< program id (hex) → name in Ludusavi
    bool busy = false;

    QByteArray config_json;
    QElapsedTimer config_age;

    QHash<QString, QVector<Backup>> backups_cache;
    bool backups_known = false;
    bool backups_stale = true;
    bool backups_reading = false;
    QElapsedTimer backups_age; ///< read again after a while: Ludusavi's own window may copy too
    std::vector<std::function<void()>> backups_waiting;
};

} // namespace Douswitch
