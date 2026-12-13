// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace Common {
class ParamPackage;
}
namespace InputCommon {
class InputSubsystem;
}

namespace Douswitch {

/// What a controller binding is, as text ("A", "Croix Haut", "Clavier Q"...)
QString BindingText(InputCommon::InputSubsystem& input_subsystem,
                    const Common::ParamPackage& param);

} // namespace Douswitch
