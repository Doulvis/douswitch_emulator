// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QVector>

#include "yuzu/douswitch/home.h"

namespace Douswitch {

class Ludusavi;

struct SavesContext {
    Home* home;
    Ludusavi* ludusavi;
    std::function<void()> save_config;
    /// Asks where ludusavi.exe is (empty: cancelled)
    std::function<QString()> pick_executable;
};

/// The "Sauvegardes" page: the link with Ludusavi and every game's backups
QVector<MenuEntry> SavesMenu(const SavesContext& c);
/// The backups of one game
QVector<MenuEntry> GameSavesMenu(const SavesContext& c, const GameEntry& game);
/// Writes the manifest of the games for Ludusavi, if the link is on
void UpdateLudusaviManifest(Ludusavi& ludusavi, const QVector<GameEntry>& games);

} // namespace Douswitch
