// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QTimer>

namespace Core::HID {
class EmulatedController;
class HIDCore;
enum class ControllerTriggerType;
} // namespace Core::HID

namespace Douswitch {

/// Buttons of the console interface, read from player 1 / handheld
enum class Button {
    A,
    B,
    X,
    Y,
    L,
    R,
    ZL,
    ZR,
    Plus,
    Minus,
    Home,
    Up,
    Down,
    Left,
    Right,
};

/// Reads the emulated player 1 (and handheld) controller outside of games and turns it into
/// button presses for the interface, with auto-repeat on the directions.
class Pad : public QObject {
    Q_OBJECT

public:
    explicit Pad(Core::HID::HIDCore& hid_core, QObject* parent = nullptr);
    ~Pad() override;

    /// Whether a controller is connected as player 1 or handheld
    bool IsConnected() const;

signals:
    void Pressed(Douswitch::Button button);

private:
    void OnControllerEvent(Core::HID::ControllerTriggerType type);
    void ApplyState(quint32 state);
    void Repeat();

    Core::HID::EmulatedController* player1{};
    Core::HID::EmulatedController* handheld{};
    int player1_key{};
    int handheld_key{};

    quint32 state{};
    QTimer repeat_timer;
    Button repeat_button{};
};

} // namespace Douswitch
