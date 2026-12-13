// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "qt_common/config/uisettings.h"
#include "yuzu/douswitch/updater.h"

namespace Douswitch {

namespace {

constexpr char ReleasesUrl[] =
    "https://api.github.com/repos/Doulvis/douswitch_emulator/releases?per_page=30";
constexpr char AssetSuffix[] = "-windows-x64.zip";

QString SystemTool(const QString& name) {
#ifdef _WIN32
    wchar_t dir[MAX_PATH];
    if (GetSystemDirectoryW(dir, MAX_PATH) > 0) {
        const QString path = QString::fromWCharArray(dir) + QLatin1Char('\\') + name;
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
#endif
    return name;
}

void HideConsole(QProcess& process) {
#ifdef _WIN32
    process.setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments* args) { args->flags |= CREATE_NO_WINDOW; });
#else
    (void)process;
#endif
}

/// Runs a tool, then calls done with its exit code, its output and its errors
void Run(QObject* owner, const QString& program, const QStringList& args,
         std::function<void(int, QByteArray, QByteArray)> done) {
    auto* process = new QProcess(owner);
    HideConsole(*process);
    QObject::connect(process, &QProcess::finished, owner,
                     [process, done](int code, QProcess::ExitStatus status) {
                         const QByteArray out = process->readAllStandardOutput();
                         const QByteArray err = process->readAllStandardError();
                         process->deleteLater();
                         done(status == QProcess::NormalExit ? code : -1, out, err);
                     });
    QObject::connect(process, &QProcess::errorOccurred, owner,
                     [process, done, program](QProcess::ProcessError error) {
                         if (error != QProcess::FailedToStart) {
                             return;
                         }
                         process->deleteLater();
                         done(-1, {}, QObject::tr("%1 est introuvable").arg(program).toUtf8());
                     });
    process->start(program, args);
}

QString LastLine(const QByteArray& text, const QString& fallback) {
    const auto lines = QString::fromLocal8Bit(text).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    return lines.isEmpty() ? fallback : lines.back().trimmed();
}

std::array<int, 3> Numbers(const QString& version) {
    std::array<int, 3> n{};
    const auto parts = version.section(QLatin1Char('-'), 0, 0).split(QLatin1Char('.'));
    for (int i = 0; i < 3 && i < parts.size(); ++i) {
        n[i] = parts[i].toInt();
    }
    return n;
}

bool IsBeta(const QString& version) {
    return version.contains(QLatin1Char('-'));
}

} // namespace

Updater::Updater(QObject* parent) : QObject{parent} {
    progress_timer.setInterval(200);
}

bool Updater::BetaChannel() {
    return UISettings::values.douswitch_update_beta.GetValue();
}

bool Updater::IsBetaBuild() {
    return IsBeta(QString::fromLatin1(AppVersion));
}

bool Updater::Newer(const QString& a, const QString& b) {
    const auto x = Numbers(a);
    const auto y = Numbers(b);
    if (x != y) {
        return x > y;
    }
    // The release of a version comes after its beta
    return !IsBeta(a) && IsBeta(b);
}

QString Updater::WorkDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
           QStringLiteral("/douswitch-update");
}

void Updater::Check(std::function<void(bool, std::optional<Release>, QString)> done) {
    if (busy) {
        done(false, std::nullopt, tr("Une recherche est déjà en cours"));
        return;
    }
    busy = true;
    const QStringList args{QStringLiteral("-sS"),
                           QStringLiteral("-L"),
                           QStringLiteral("--fail"),
                           QStringLiteral("--max-time"),
                           QStringLiteral("20"),
                           QStringLiteral("-H"),
                           QStringLiteral("Accept: application/vnd.github+json"),
                           QStringLiteral("-H"),
                           QStringLiteral("User-Agent: Douswitch-Updater"),
                           QString::fromLatin1(ReleasesUrl)};
    Run(this, SystemTool(QStringLiteral("curl.exe")), args,
        [this, done](int code, const QByteArray& out, const QByteArray& err) {
            busy = false;
            if (code != 0) {
                done(false, std::nullopt,
                     tr("Impossible de joindre GitHub (%1)")
                         .arg(LastLine(err, tr("pas de connexion"))));
                return;
            }
            const bool beta = BetaChannel();
            std::optional<Release> best;
            for (const auto& value : QJsonDocument::fromJson(out).array()) {
                const QJsonObject item = value.toObject();
                if (item[QStringLiteral("draft")].toBool()) {
                    continue;
                }
                Release release;
                release.version = item[QStringLiteral("tag_name")].toString();
                if (release.version.startsWith(QLatin1Char('v'))) {
                    release.version.remove(0, 1);
                }
                release.beta = item[QStringLiteral("prerelease")].toBool() || IsBeta(release.version);
                if (release.beta && !beta) {
                    continue;
                }
                for (const auto& asset : item[QStringLiteral("assets")].toArray()) {
                    const QString name = asset[QStringLiteral("name")].toString();
                    if (name.endsWith(QString::fromLatin1(AssetSuffix), Qt::CaseInsensitive)) {
                        release.asset_url = asset[QStringLiteral("browser_download_url")].toString();
                        release.asset_size = asset[QStringLiteral("size")].toInteger();
                    }
                }
                if (release.asset_url.isEmpty() ||
                    !Newer(release.version, QString::fromLatin1(AppVersion))) {
                    continue;
                }
                release.name = item[QStringLiteral("name")].toString();
                release.notes = item[QStringLiteral("body")].toString();
                if (!best || Newer(release.version, best->version)) {
                    best = release;
                }
            }
            available = best;
            done(true, best, {});
        });
}

bool Updater::CanInstall() {
    QFile probe(QCoreApplication::applicationDirPath() + QStringLiteral("/.douswitch-write-test"));
    if (!probe.open(QIODevice::WriteOnly)) {
        return false;
    }
    probe.close();
    probe.remove();
    return true;
}

void Updater::Download(const Release& release, std::function<void(double)> progress,
                       std::function<void(bool, QString)> done) {
    if (busy) {
        done(false, tr("Une opération est déjà en cours"));
        return;
    }
    busy = true;
    staged_dir.clear();
    QDir work(WorkDir());
    work.removeRecursively();
    QDir().mkpath(work.absolutePath() + QStringLiteral("/files"));
    const QString zip = work.absolutePath() + QStringLiteral("/douswitch.zip");

    const qint64 size = release.asset_size;
    progress_timer.disconnect();
    connect(&progress_timer, &QTimer::timeout, this, [zip, size, progress] {
        if (size > 0) {
            progress(std::min(1.0, static_cast<double>(QFileInfo(zip).size()) / size));
        }
    });
    progress_timer.start();

    const QStringList args{QStringLiteral("-sS"),        QStringLiteral("-L"),
                           QStringLiteral("--fail"),     QStringLiteral("-H"),
                           QStringLiteral("User-Agent: Douswitch-Updater"),
                           QStringLiteral("-o"),         QDir::toNativeSeparators(zip),
                           release.asset_url};
    Run(this, SystemTool(QStringLiteral("curl.exe")), args,
        [this, zip, size, work, done](int code, const QByteArray&, const QByteArray& err) {
            progress_timer.stop();
            if (code != 0) {
                busy = false;
                done(false, tr("Téléchargement impossible (%1)").arg(LastLine(err, tr("erreur"))));
                return;
            }
            if (size > 0 && QFileInfo(zip).size() != size) {
                busy = false;
                done(false, tr("Le téléchargement est incomplet"));
                return;
            }
            const QString files = work.absolutePath() + QStringLiteral("/files");
            Run(this, SystemTool(QStringLiteral("tar.exe")),
                {QStringLiteral("-xf"), QDir::toNativeSeparators(zip), QStringLiteral("-C"),
                 QDir::toNativeSeparators(files)},
                [this, files, done](int code, const QByteArray&, const QByteArray& err) {
                    busy = false;
                    if (code != 0) {
                        done(false,
                             tr("Archive illisible (%1)").arg(LastLine(err, tr("erreur"))));
                        return;
                    }
                    QDirIterator it(files, {QStringLiteral("douswitch.exe")}, QDir::Files,
                                    QDirIterator::Subdirectories);
                    if (!it.hasNext()) {
                        done(false, tr("L'archive ne contient pas douswitch.exe"));
                        return;
                    }
                    staged_dir = QFileInfo(it.next()).absolutePath();
                    done(true, {});
                });
        });
}

bool Updater::StartInstall(QString& error) {
    if (staged_dir.isEmpty()) {
        error = tr("Aucune mise à jour téléchargée");
        return false;
    }
    const QString app_dir = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
    const QString from = QDir::toNativeSeparators(staged_dir);
    const QString exe = app_dir + QStringLiteral("\\douswitch.exe");
    const QString pid = QString::number(QCoreApplication::applicationPid());

    // Waits for Douswitch to close, copies the new files over the old ones, then relaunches it
    QString script;
    script += QStringLiteral("@echo off\r\nchcp 65001 >nul\r\n");
    script += QStringLiteral(":wait\r\n");
    script += QStringLiteral("\"%SystemRoot%\\System32\\tasklist.exe\" /FI \"PID eq %1\" /NH | "
                             "\"%SystemRoot%\\System32\\find.exe\" \"%1\" >nul\r\n")
                  .arg(pid);
    // A second's pause (timeout.exe refuses to run without a console)
    script += QStringLiteral("if not errorlevel 1 (\r\n  \"%SystemRoot%\\System32\\PING.EXE\" -n 2 "
                             "127.0.0.1 >nul\r\n  goto wait\r\n)\r\n");
    script += QStringLiteral("\"%SystemRoot%\\System32\\robocopy.exe\" \"%1\" \"%2\" /E /R:10 /W:1 /NFL /NDL /NJH /NJS /NP >nul\r\n")
                  .arg(from, app_dir);
    script += QStringLiteral("start \"\" \"%1\"\r\n").arg(exe);

    const QString path = WorkDir() + QStringLiteral("/install.cmd");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(script.toUtf8()) < 0) {
        error = tr("Impossible de préparer l'installation");
        return false;
    }
    file.close();

    QProcess process;
    HideConsole(process);
    process.setProgram(SystemTool(QStringLiteral("cmd.exe")));
    process.setNativeArguments(
        QStringLiteral("/c \"\"%1\"\"").arg(QDir::toNativeSeparators(path)));
    if (!process.startDetached()) {
        error = tr("Impossible de lancer l'installation");
        return false;
    }
    return true;
}

} // namespace Douswitch
