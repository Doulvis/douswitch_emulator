// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace Douswitch {

enum class Sound { Move, Select, Back, Toggle, Launch, Error };

/// Plays a short synthesized interface sound (no audio files). Silent when disabled in settings.
void Play(Sound sound);

} // namespace Douswitch
