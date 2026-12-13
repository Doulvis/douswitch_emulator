// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <optional>

#include <QObject>
#include <QString>
#include <QTimer>

class QProcess;

namespace Douswitch {

/// Douswitch's version, as its GitHub releases are tagged (v1.1.0, v1.2.0-beta...)
inline constexpr char AppVersion[] = "1.1.0";

/// Updates from the GitHub releases, as JellyMax does: a public channel (the releases) and a beta
/// channel (the pre-releases too), chosen in Paramètres → À propos
class Updater : public QObject {
    Q_OBJECT

public:
    struct Release {
        QString version; ///< "1.2.0" or "1.2.0-beta"
        QString name;
        QString notes; ///< Markdown
        bool beta = false;
        QString asset_url;
        qint64 asset_size = 0;
    };

    explicit Updater(QObject* parent = nullptr);

    static bool BetaChannel();
    static bool IsBetaBuild();

    /// Looks for a release newer than this one in the chosen channel
    void Check(std::function<void(bool ok, std::optional<Release> release, QString error)> done);
    /// The release found by the last check, if any
    const std::optional<Release>& Available() const {
        return available;
    }

    /// Whether the folder of Douswitch can be replaced (it is not in Program Files, say)
    static bool CanInstall();

    /// Downloads and unpacks the release; progress goes from 0 to 1
    void Download(const Release& release, std::function<void(double)> progress,
                  std::function<void(bool ok, QString error)> done);
    /// Starts the script that replaces the files once Douswitch has closed, then relaunches it
    bool StartInstall(QString& error);

    bool Busy() const {
        return busy;
    }

    /// Whether version a comes after version b ("1.2.0" after "1.2.0-beta")
    static bool Newer(const QString& a, const QString& b);

private:
    QString WorkDir() const;

    std::optional<Release> available;
    QString staged_dir; ///< the unpacked folder that holds douswitch.exe
    bool busy = false;
    QTimer progress_timer;
};

} // namespace Douswitch
