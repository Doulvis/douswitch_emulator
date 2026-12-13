// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QVector>

#include "yuzu/douswitch/home.h"

namespace Core::HID {
class HIDCore;
}

namespace Douswitch {

/// The "Manettes" page of the console interface: players, controller used, type, vibration and
/// buttons, all set with the controller, without opening a window
QVector<MenuEntry> ControllersMenu(Home& home, Core::HID::HIDCore& hid_core,
                                   InputCommon::InputSubsystem& input_subsystem,
                                   std::function<void()> save);

} // namespace Douswitch
