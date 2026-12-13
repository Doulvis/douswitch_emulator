// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/settings_input.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "yuzu/douswitch/pad.h"

namespace Douswitch {

namespace {
constexpr quint32 Bit(Button b) {
    return 1u << static_cast<int>(b);
}

constexpr quint32 DirectionMask =
    Bit(Button::Up) | Bit(Button::Down) | Bit(Button::Left) | Bit(Button::Right);

constexpr int RepeatDelayMs = 380;
constexpr int RepeatIntervalMs = 95;

quint32 ReadState(const Core::HID::EmulatedController& c) {
    using NB = Settings::NativeButton::Values;
    const auto buttons = c.GetButtonsValues();
    const auto sticks = c.GetSticksValues();
    quint32 s = 0;
    const auto map = [&](NB native, Button b) {
        if (buttons[native].value) {
            s |= Bit(b);
        }
    };
    map(NB::A, Button::A);
    map(NB::B, Button::B);
    map(NB::X, Button::X);
    map(NB::Y, Button::Y);
    map(NB::L, Button::L);
    map(NB::R, Button::R);
    map(NB::ZL, Button::ZL);
    map(NB::ZR, Button::ZR);
    map(NB::Plus, Button::Plus);
    map(NB::Minus, Button::Minus);
    map(NB::Home, Button::Home);
    map(NB::DUp, Button::Up);
    map(NB::DDown, Button::Down);
    map(NB::DLeft, Button::Left);
    map(NB::DRight, Button::Right);

    const auto& stick = sticks[Settings::NativeAnalog::LStick];
    if (stick.up) {
        s |= Bit(Button::Up);
    }
    if (stick.down) {
        s |= Bit(Button::Down);
    }
    if (stick.left) {
        s |= Bit(Button::Left);
    }
    if (stick.right) {
        s |= Bit(Button::Right);
    }
    return s;
}
} // namespace

Pad::Pad(Core::HID::HIDCore& hid_core, QObject* parent) : QObject{parent} {
    player1 = hid_core.GetEmulatedController(Core::HID::NpadIdType::Player1);
    handheld = hid_core.GetEmulatedController(Core::HID::NpadIdType::Handheld);
    const Core::HID::ControllerUpdateCallback callback{
        .on_change = [this](Core::HID::ControllerTriggerType type) { OnControllerEvent(type); },
        .is_npad_service = false,
    };
    player1_key = player1->SetCallback(callback);
    handheld_key = handheld->SetCallback(callback);

    repeat_timer.setSingleShot(false);
    connect(&repeat_timer, &QTimer::timeout, this, &Pad::Repeat);
}

Pad::~Pad() {
    player1->DeleteCallback(player1_key);
    handheld->DeleteCallback(handheld_key);
}

bool Pad::IsConnected() const {
    return player1->IsConnected() || handheld->IsConnected();
}

void Pad::OnControllerEvent(Core::HID::ControllerTriggerType type) {
    if (type != Core::HID::ControllerTriggerType::Button &&
        type != Core::HID::ControllerTriggerType::Stick) {
        return;
    }
    // Called from the input threads: read here, apply on the interface thread
    const quint32 new_state = ReadState(*player1) | ReadState(*handheld);
    QMetaObject::invokeMethod(this, [this, new_state] { ApplyState(new_state); },
                              Qt::QueuedConnection);
}

void Pad::ApplyState(quint32 new_state) {
    const quint32 pressed = new_state & ~state;
    state = new_state;

    for (int i = 0; i <= static_cast<int>(Button::Right); ++i) {
        const auto b = static_cast<Button>(i);
        if (pressed & Bit(b)) {
            if (Bit(b) & DirectionMask) {
                repeat_button = b;
                repeat_timer.start(RepeatDelayMs);
            }
            emit Pressed(b);
        }
    }

    if (!(state & Bit(repeat_button)) || !(state & DirectionMask)) {
        repeat_timer.stop();
    }
}

void Pad::Repeat() {
    if (!(state & Bit(repeat_button))) {
        repeat_timer.stop();
        return;
    }
    repeat_timer.setInterval(RepeatIntervalMs);
    emit Pressed(repeat_button);
}

} // namespace Douswitch
