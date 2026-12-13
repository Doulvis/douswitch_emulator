// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QDateTime>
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

    /// Backups of every game, by name in Ludusavi, the newest first
    QHash<QString, QVector<Backup>> ListBackups();

    bool Busy() const {
        return busy;
    }
    void BackUp(const QStringList& names, Done done);
    void Restore(const QString& name, const QString& backup_id, Done done);

private:
    QByteArray RunSync(const QStringList& args, bool* ok = nullptr);
    void RunAsync(const QStringList& args, std::function<void(int, QByteArray, QByteArray)> done);
    QString ConfigFile();

    QString executable;
    QString version;
    QHash<QString, QString> names; ///< program id (hex) → name in Ludusavi
    bool busy = false;
};

} // namespace Douswitch
