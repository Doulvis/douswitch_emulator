// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>

#ifdef _WIN32
#include <windows.h>
#endif

#include "common/fs/path_util.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/douswitch/ludusavi.h"

namespace Douswitch {

namespace {

QString Yaml(QString text) {
    text.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    text.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + text + QLatin1Char('"');
}

QString SamePathKey(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

QString Unquote(QString text) {
    text = text.trimmed();
    if (text.size() >= 2 && (text.front() == QLatin1Char('"') || text.front() == QLatin1Char('\''))) {
        text = text.mid(1, text.size() - 2);
        text.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    }
    return text;
}

QString Hex(u64 id) {
    return QStringLiteral("%1").arg(id, 16, 16, QLatin1Char('0')).toUpper();
}

void HideConsole(QProcess& process) {
#ifdef _WIN32
    process.setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments* args) { args->flags |= CREATE_NO_WINDOW; });
#endif
    // Ludusavi waits for its input to end before it answers some commands ("backups --api"
    // never ended, and the interface stayed frozen 15 s, then showed no copy): give it none
    process.setStandardInputFile(QProcess::nullDevice());
}

QHash<QString, QVector<Ludusavi::Backup>> ParseBackups(const QByteArray& out) {
    QHash<QString, QVector<Ludusavi::Backup>> result;
    const QJsonObject games = QJsonDocument::fromJson(out)[QStringLiteral("games")].toObject();
    for (auto it = games.begin(); it != games.end(); ++it) {
        QVector<Ludusavi::Backup> list;
        for (const auto& item : it.value()[QStringLiteral("backups")].toArray()) {
            Ludusavi::Backup backup;
            backup.id = item[QStringLiteral("name")].toString();
            backup.when = QDateTime::fromString(item[QStringLiteral("when")].toString(),
                                                Qt::ISODateWithMs);
            backup.locked = item[QStringLiteral("locked")].toBool();
            backup.comment = item[QStringLiteral("comment")].toString();
            list << backup;
        }
        std::sort(list.begin(), list.end(),
                  [](const Ludusavi::Backup& a, const Ludusavi::Backup& b) { return a.when > b.when; });
        result.insert(it.key(), list);
    }
    return result;
}

QString ErrorText(const QByteArray& out, const QByteArray& err) {
    QString text = QString::fromUtf8(err).trimmed();
    if (text.isEmpty()) {
        text = QString::fromUtf8(out).trimmed();
    }
    const auto lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    return lines.isEmpty() ? QObject::tr("Ludusavi a échoué") : lines.back().trimmed();
}

} // namespace

Ludusavi::Ludusavi(QObject* parent) : QObject{parent} {
    Locate();
    // Read in the background once the window is up, so that the saves menu has them at once
    QTimer::singleShot(5000, this, [this] {
        if (UISettings::values.douswitch_ludusavi.GetValue()) {
            RefreshBackups({});
        }
    });
}

void Ludusavi::Locate() {
    executable.clear();
    version.clear();
    backups_cache.clear();
    backups_known = false;
    backups_stale = true;
    ForgetConfig();

    QStringList candidates;
    const QString chosen = QString::fromStdString(UISettings::values.douswitch_ludusavi_path.GetValue());
    if (!chosen.isEmpty()) {
        candidates << chosen;
    }
    candidates << QStandardPaths::findExecutable(QStringLiteral("ludusavi"));
    const QString home = QDir::homePath();
    const QString local = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    for (const QString& dir : QStringList{
             local + QStringLiteral("/Programs/ludusavi"), local + QStringLiteral("/ludusavi"),
          QStringLiteral("C:/Program Files/ludusavi"), home + QStringLiteral("/scoop/shims"),
          QCoreApplication::applicationDirPath()}) {
        candidates << dir + QStringLiteral("/ludusavi.exe");
    }
    // Extracted as the release archive is (ludusavi-v0.30.0-win64/...): next to the downloads,
    // or moved to the programs
    for (const QString& base :
         QStringList{home + QStringLiteral("/Downloads"), home + QStringLiteral("/Desktop"),
                     home + QStringLiteral("/Documents"), QStringLiteral("C:/Program Files"),
                     QStringLiteral("C:/Program Files (x86)"), local + QStringLiteral("/Programs")}) {
        QDirIterator it(base, {QStringLiteral("ludusavi*")}, QDir::Dirs | QDir::NoDotAndDotDot);
        QStringList dirs;
        while (it.hasNext()) {
            dirs << it.next();
        }
        // The newest version first
        std::sort(dirs.begin(), dirs.end(), std::greater<>());
        for (const QString& dir : dirs) {
            candidates << dir + QStringLiteral("/ludusavi.exe");
        }
    }

    for (const QString& candidate : candidates) {
        if (candidate.isEmpty() || !QFileInfo(candidate).isFile()) {
            continue;
        }
        executable = QDir::toNativeSeparators(candidate);
        bool ok = false;
        const QString text = QString::fromUtf8(RunSync({QStringLiteral("--version")}, &ok)).trimmed();
        if (!ok) {
            executable.clear();
            continue;
        }
        version = text.section(QLatin1Char(' '), 1);
        return;
    }
}

QByteArray Ludusavi::RunSync(const QStringList& args, bool* ok) {
    if (ok) {
        *ok = false;
    }
    if (executable.isEmpty()) {
        return {};
    }
    QProcess process;
    HideConsole(process);
    process.start(executable, args);
    if (!process.waitForFinished(15000)) {
        process.kill();
        return {};
    }
    if (ok) {
        *ok = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    }
    return process.readAllStandardOutput();
}

void Ludusavi::RunAsync(const QStringList& args,
                        std::function<void(int, QByteArray, QByteArray)> done,
                        bool counts_as_busy) {
    auto* process = new QProcess(this);
    HideConsole(*process);
    if (counts_as_busy) {
        busy = true;
    }
    connect(process, &QProcess::finished, this,
            [this, process, done, counts_as_busy](int code, QProcess::ExitStatus status) {
                if (counts_as_busy) {
                    busy = false;
                }
                const QByteArray out = process->readAllStandardOutput();
                const QByteArray err = process->readAllStandardError();
                process->deleteLater();
                done(status == QProcess::NormalExit ? code : -1, out, err);
            });
    connect(process, &QProcess::errorOccurred, this,
            [this, process, done, counts_as_busy](QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart) {
                    return;
                }
                if (counts_as_busy) {
                    busy = false;
                }
                process->deleteLater();
                done(-1, {}, tr("Impossible de lancer Ludusavi").toUtf8());
            });
    process->start(executable, args);
}

QString Ludusavi::NameFor(const Game& game) const {
    const auto it = names.find(Hex(game.program_id));
    if (it != names.end()) {
        return it.value();
    }
    return QStringLiteral("%1 (Douswitch)").arg(game.title);
}

QString Ludusavi::ManifestPath() const {
    const auto dir = Common::FS::GetEdenPath(Common::FS::EdenPath::EdenDir) / "ludusavi";
    return QDir::fromNativeSeparators(QString::fromStdString(Common::FS::PathToUTF8String(dir))) +
           QStringLiteral("/douswitch.yaml");
}

void Ludusavi::WriteManifest(const QVector<Game>& games) {
    const QString nand = QDir::fromNativeSeparators(QString::fromStdString(
        Common::FS::PathToUTF8String(Common::FS::GetEdenPath(Common::FS::EdenPath::SaveDir))));
    const QString saves = nand + QStringLiteral("/user/save");

    names.clear();
    QSet<QString> used;
    QString text = QStringLiteral("# Douswitch games, for Ludusavi. Douswitch rewrites this file.\n");
    for (const Game& game : games) {
        if (game.program_id == 0) {
            continue;
        }
        const QString id = Hex(game.program_id);
        if (names.contains(id)) {
            continue;
        }
        QString name = QStringLiteral("%1 (Douswitch)").arg(game.title);
        if (used.contains(name.toLower())) {
            name = QStringLiteral("%1 (Douswitch %2)").arg(game.title, id);
        }
        used.insert(name.toLower());
        names.insert(id, name);

        // Every user's saves of the game, in both layouts the emulator uses
        const QString base_id = Hex(game.program_id & ~0xFFULL);
        text += Yaml(name) + QStringLiteral(":\n  files:\n");
        for (const QString& path : QStringList{saves + QStringLiteral("/0000000000000000/*/") + id,
                                    saves + QStringLiteral("/account/*/") + base_id,
                                    saves + QStringLiteral("/device/") + base_id}) {
            text += QStringLiteral("    ") + Yaml(path) + QStringLiteral(":\n      tags:\n        - save\n");
        }
    }

    if (names.isEmpty()) {
        // An empty map: a file with only the comment is no YAML document for Ludusavi
        text += QStringLiteral("{}\n");
    }

    const QString path = ManifestPath();
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == text.toUtf8()) {
        return;
    }
    current.close();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(text.toUtf8());
        file.commit();
    }
}

QString Ludusavi::ConfigFile() {
    bool ok = false;
    const QString path = QString::fromUtf8(RunSync({QStringLiteral("config"), QStringLiteral("path")}, &ok)).trimmed();
    return ok ? path : QString{};
}

QByteArray Ludusavi::ConfigJson() {
    if (config_age.isValid() && config_age.elapsed() < 3000) {
        return config_json;
    }
    bool ok = false;
    const QByteArray out =
        RunSync({QStringLiteral("config"), QStringLiteral("show"), QStringLiteral("--api")}, &ok);
    if (!ok) {
        config_age.invalidate();
        return {};
    }
    config_json = out;
    config_age.start();
    return config_json;
}

bool Ludusavi::IsRegistered() {
    const auto json = QJsonDocument::fromJson(ConfigJson());
    if (json.isNull()) {
        return false;
    }
    const QString mine = SamePathKey(ManifestPath());
    for (const auto& item : json[QStringLiteral("manifest")][QStringLiteral("secondary")].toArray()) {
        if (SamePathKey(item[QStringLiteral("path")].toString()) == mine &&
            item[QStringLiteral("enable")].toBool(true)) {
            return true;
        }
    }
    return false;
}

bool Ludusavi::SetRegistered(bool registered, QString& error) {
    const QString path = ConfigFile();
    if (path.isEmpty()) {
        error = tr("La configuration de Ludusavi est introuvable");
        return false;
    }
    QFile file(path);
    QString text;
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) {
            error = tr("Impossible de lire %1").arg(path);
            return false;
        }
        text = QString::fromUtf8(file.readAll());
        file.close();
    }
    const QString nl = text.contains(QStringLiteral("\r\n")) ? QStringLiteral("\r\n")
                                                             : QStringLiteral("\n");
    QStringList lines = text.split(nl);
    const QString mine = SamePathKey(ManifestPath());

    // The secondary manifests are a list under "manifest:"
    const auto is_mine = [&](const QString& line) {
        const QString t = line.trimmed();
        return t.startsWith(QStringLiteral("- path:")) &&
               SamePathKey(Unquote(t.mid(7))) == mine;
    };
    // Removes ours first: adding it then leaves a single entry
    for (int i = 0; i < lines.size(); ++i) {
        if (!is_mine(lines[i])) {
            continue;
        }
        const int indent = lines[i].indexOf(QLatin1Char('-'));
        int end = i + 1;
        while (end < lines.size() && !lines[end].trimmed().isEmpty() &&
               lines[end].indexOf(QRegularExpression(QStringLiteral("\\S"))) > indent &&
               !lines[end].trimmed().startsWith(QLatin1Char('-'))) {
            ++end;
        }
        lines.remove(i, end - i);
        // An empty list left behind
        if (i > 0 && lines[i - 1].trimmed() == QStringLiteral("secondary:") &&
            (i >= lines.size() || !lines[i].trimmed().startsWith(QLatin1Char('-')))) {
            lines.removeAt(i - 1);
        }
        break;
    }

    if (registered) {
        const QStringList entry{QStringLiteral("    - path: ") + Yaml(ManifestPath()),
                                QStringLiteral("      enable: true")};
        int manifest = lines.indexOf(QStringLiteral("manifest:"));
        if (manifest < 0) {
            // A file without a manifest section (or none at all)
            if (!lines.isEmpty() && lines.back().isEmpty()) {
                lines.removeLast();
            }
            if (lines.isEmpty()) {
                lines << QStringLiteral("---");
            }
            lines << QStringLiteral("manifest:") << QStringLiteral("  enable: true")
                  << QStringLiteral("  secondary:") << entry << QString{};
        } else {
            int end = manifest + 1;
            int secondary = -1;
            while (end < lines.size() && (lines[end].startsWith(QLatin1Char(' ')) ||
                                          lines[end].trimmed().isEmpty())) {
                if (lines[end].startsWith(QStringLiteral("  secondary:"))) {
                    secondary = end;
                }
                ++end;
            }
            if (secondary < 0) {
                lines.insert(end, QStringLiteral("  secondary:"));
                for (int k = 0; k < entry.size(); ++k) {
                    lines.insert(end + 1 + k, entry[k]);
                }
            } else {
                lines[secondary] = QStringLiteral("  secondary:"); // "secondary: []" too
                int last = secondary + 1;
                while (last < lines.size() && lines[last].startsWith(QStringLiteral("    "))) {
                    ++last;
                }
                for (int k = 0; k < entry.size(); ++k) {
                    lines.insert(last + k, entry[k]);
                }
            }
        }
    }

    const QString result = lines.join(nl);
    if (result == text) {
        return true;
    }
    // Ludusavi's own config: a copy of it before the first change
    const QString copy = path + QStringLiteral(".douswitch-backup");
    if (file.exists() && !QFile::exists(copy)) {
        QFile::copy(path, copy);
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(result.toUtf8()) < 0 || !out.commit()) {
        error = tr("Impossible d'écrire %1").arg(path);
        return false;
    }
    ForgetConfig();
    backups_stale = true;
    if (IsRegistered() != registered) {
        error = tr("Ludusavi n'a pas pris en compte la modification");
        return false;
    }
    return true;
}

QString Ludusavi::BackupFolder() {
    const auto json = QJsonDocument::fromJson(ConfigJson());
    return json.isNull() ? QString{} : json[QStringLiteral("backup")][QStringLiteral("path")].toString();
}

bool Ludusavi::RefreshBackups(std::function<void()> done) {
    if (backups_age.isValid() && backups_age.elapsed() > 30000) {
        backups_stale = true;
    }
    if (!Found() || !backups_stale) {
        return false;
    }
    if (backups_reading) {
        // Already under way: its callers are told (the menu asks again on each repaint)
        return true;
    }
    if (done) {
        backups_waiting.push_back(std::move(done));
    }
    const QString folder = BackupFolder();
    const auto finish = [this](QHash<QString, QVector<Backup>> result, bool ok) {
        backups_reading = false;
        if (ok) {
            backups_cache = std::move(result);
        }
        // Read, or failed: not asked again on every repaint of the menu either way
        backups_known = true;
        backups_stale = false;
        backups_age.start();
        auto waiting = std::move(backups_waiting);
        backups_waiting.clear();
        for (auto& callback : waiting) {
            callback();
        }
    };
    if (folder.isEmpty()) {
        finish({}, false);
        return true;
    }
    backups_reading = true;
    RunAsync(
        {QStringLiteral("backups"), QStringLiteral("--api"), QStringLiteral("--path"), folder},
        [finish](int code, const QByteArray& out, const QByteArray&) {
            finish(ParseBackups(out), code == 0);
        },
        false);
    return true;
}

void Ludusavi::BackUp(const QStringList& games, Done done) {
    const QString folder = BackupFolder();
    if (!Found() || folder.isEmpty()) {
        done(false, tr("Ludusavi est introuvable"));
        return;
    }
    QStringList args{QStringLiteral("--try-manifest-update"), QStringLiteral("backup"),
                     QStringLiteral("--force"), QStringLiteral("--api"), QStringLiteral("--path"),
                     folder};
    args << games;
    RunAsync(args, [this, games, done](int code, const QByteArray& out, const QByteArray& err) {
        backups_stale = true;
        const auto json = QJsonDocument::fromJson(out);
        if (code != 0 && json.isNull()) {
            done(false, ErrorText(out, err));
            return;
        }
        const QJsonObject overall = json[QStringLiteral("overall")].toObject();
        const int processed = overall[QStringLiteral("processedGames")].toInt();
        const QJsonObject changed = overall[QStringLiteral("changedGames")].toObject();
        const int same = changed[QStringLiteral("same")].toInt();
        if (processed == 0) {
            done(false, games.size() == 1
                            ? tr("Aucune sauvegarde à copier : joue d'abord à ce jeu")
                            : tr("Aucune sauvegarde à copier"));
            return;
        }
        if (code != 0) {
            done(false, tr("Sauvegarde incomplète : %1").arg(ErrorText(out, err)));
            return;
        }
        if (processed == same) {
            done(true, tr("Déjà à jour : rien n'a changé depuis la dernière copie"));
            return;
        }
        done(true, processed == 1 ? tr("Sauvegarde copiée")
                                  : tr("%1 jeux sauvegardés").arg(processed));
    });
}

void Ludusavi::Restore(const QString& name, const QString& backup_id, Done done) {
    const QString folder = BackupFolder();
    if (!Found() || folder.isEmpty()) {
        done(false, tr("Ludusavi est introuvable"));
        return;
    }
    QStringList args{QStringLiteral("--try-manifest-update"), QStringLiteral("restore"),
                     QStringLiteral("--force"), QStringLiteral("--api"), QStringLiteral("--path"),
                     folder};
    if (!backup_id.isEmpty()) {
        args << QStringLiteral("--backup") << backup_id;
    }
    args << name;
    RunAsync(args, [this, done](int code, const QByteArray& out, const QByteArray& err) {
        backups_stale = true;
        const auto json = QJsonDocument::fromJson(out);
        if (code != 0) {
            done(false, ErrorText(out, err));
            return;
        }
        const int processed =
            json[QStringLiteral("overall")][QStringLiteral("processedGames")].toInt();
        if (processed == 0) {
            done(false, tr("Rien à restaurer"));
            return;
        }
        done(true, tr("Sauvegarde restaurée"));
    });
}

} // namespace Douswitch
