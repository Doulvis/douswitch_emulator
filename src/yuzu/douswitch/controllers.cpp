// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>

#include <QCoreApplication>
#include <QObject>

#include "common/param_package.h"
#include "common/settings.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "hid_core/hid_types.h"
#include "input_common/main.h"
#include "qt_common/config/qt_config.h"
#include "yuzu/douswitch/controllers.h"
#include "yuzu/douswitch/input_text.h"

namespace Douswitch {

namespace {

using Core::HID::EmulatedController;
using Core::HID::NpadStyleIndex;
namespace NB = Settings::NativeButton;

constexpr int Players = 8;

struct Context {
    Home* home;
    Core::HID::HIDCore* hid;
    InputCommon::InputSubsystem* input;
    std::function<void()> save;
};

bool IsAutomatic() {
    const auto mode = Settings::values.controller_applet_mode.GetValue();
    return mode == Settings::AppletMode::ConsoleMode ||
           mode == Settings::AppletMode::HandheldConsoleMode;
}

/// The controller a player uses: player 1 in handheld mode is the handheld controller
EmulatedController* ControllerOf(const Context& c, int player) {
    if (player == 0) {
        auto* p1 = c.hid->GetEmulatedController(Core::HID::NpadIdType::Player1);
        if (p1->GetNpadStyleIndex(true) == NpadStyleIndex::Handheld) {
            return c.hid->GetEmulatedController(Core::HID::NpadIdType::Handheld);
        }
        return p1;
    }
    return c.hid->GetEmulatedControllerByIndex(player);
}

QString TypeName(NpadStyleIndex type) {
    switch (type) {
    case NpadStyleIndex::Fullkey:
        return QObject::tr("Manette Pro");
    case NpadStyleIndex::Handheld:
        return QObject::tr("Mode portable");
    case NpadStyleIndex::JoyconDual:
        return QObject::tr("Deux Joy-Con");
    case NpadStyleIndex::JoyconLeft:
        return QObject::tr("Joy-Con gauche");
    case NpadStyleIndex::JoyconRight:
        return QObject::tr("Joy-Con droit");
    case NpadStyleIndex::GameCube:
        return QObject::tr("Manette GameCube");
    default:
        return QObject::tr("Autre");
    }
}

bool SameDevice(const Common::ParamPackage& a, const Common::ParamPackage& b) {
    return a.Get("engine", "") == b.Get("engine", "") && a.Get("guid", "") == b.Get("guid", "") &&
           a.Get("port", 0) == b.Get("port", 0) && a.Get("pad", 0) == b.Get("pad", 0);
}

/// Real controllers and the keyboard, as the controls settings list them (without "Any")
std::vector<Common::ParamPackage> Devices(const Context& c) {
    std::vector<Common::ParamPackage> devices;
    for (const auto& device : c.input->GetInputDevices()) {
        const auto engine = device.Get("engine", "");
        if (engine.empty() || engine == "any") {
            continue;
        }
        devices.push_back(device);
    }
    return devices;
}

QString DeviceName(const Context& c, const EmulatedController& controller) {
    const auto mapped = controller.GetMappedDevices();
    if (mapped.empty()) {
        return QObject::tr("Aucune");
    }
    for (const auto& device : c.input->GetInputDevices()) {
        if (SameDevice(device, mapped[0])) {
            return QString::fromStdString(device.Get("display", "?"));
        }
    }
    if (mapped[0].Get("engine", "") == "keyboard") {
        return QObject::tr("Clavier");
    }
    return QObject::tr("Manette absente");
}

void Persist(const Context& c, EmulatedController& controller) {
    controller.SaveCurrentConfig();
    if (c.save) {
        c.save();
    }
}

/// Maps every button of the player to the device, with the device's default layout
void UseDevice(const Context& c, int player, const Common::ParamPackage& device) {
    EmulatedController* controller = ControllerOf(c, player);
    for (int i = 0; i < NB::NumButtons; ++i) {
        controller->SetButtonParam(i, {});
    }
    for (int i = 0; i < Settings::NativeAnalog::NumAnalogs; ++i) {
        controller->SetStickParam(i, {});
    }
    for (int i = 0; i < Settings::NativeMotion::NumMotions; ++i) {
        controller->SetMotionParam(i, {});
    }
    if (device.Get("engine", "") == "keyboard") {
        for (int i = 0; i < NB::NumButtons; ++i) {
            controller->SetButtonParam(i, Common::ParamPackage{InputCommon::GenerateKeyboardParam(
                                              QtConfig::default_buttons[i])});
        }
        for (int i = 0; i < Settings::NativeAnalog::NumAnalogs; ++i) {
            const auto& keys = QtConfig::default_analogs[i];
            controller->SetStickParam(
                i, Common::ParamPackage{InputCommon::GenerateAnalogParamFromKeys(
                       keys[0], keys[1], keys[2], keys[3], QtConfig::default_stick_mod[i], 0.5f)});
        }
    } else {
        for (const auto& [index, param] : c.input->GetButtonMappingForDevice(device)) {
            controller->SetButtonParam(index, param);
        }
        for (const auto& [index, param] : c.input->GetAnalogMappingForDevice(device)) {
            controller->SetStickParam(index, param);
        }
        for (const auto& [index, param] : c.input->GetMotionMappingForDevice(device)) {
            controller->SetMotionParam(index, param);
        }
    }
    if (!controller->IsConnected(true)) {
        controller->Connect(true);
    }
    Persist(c, *controller);
}

void SetType(const Context& c, int player, NpadStyleIndex type) {
    if (player == 0) {
        auto* p1 = c.hid->GetEmulatedController(Core::HID::NpadIdType::Player1);
        auto* handheld = c.hid->GetEmulatedController(Core::HID::NpadIdType::Handheld);
        const bool connected = p1->IsConnected(true) || handheld->IsConnected(true);
        EmulatedController* from = ControllerOf(c, 0);
        // The handheld and player 1 share the bindings
        for (int i = 0; i < NB::NumButtons; ++i) {
            (from == p1 ? handheld : p1)->SetButtonParam(i, from->GetButtonParam(i));
        }
        for (int i = 0; i < Settings::NativeAnalog::NumAnalogs; ++i) {
            (from == p1 ? handheld : p1)->SetStickParam(i, from->GetStickParam(i));
        }
        p1->Disconnect();
        handheld->Disconnect();
        p1->SetNpadStyleIndex(type);
        handheld->SetNpadStyleIndex(type);
        if (connected) {
            (type == NpadStyleIndex::Handheld ? handheld : p1)->Connect(true);
        }
        p1->SaveCurrentConfig();
        handheld->SaveCurrentConfig();
        if (c.save) {
            c.save();
        }
        return;
    }
    EmulatedController* controller = ControllerOf(c, player);
    const bool connected = controller->IsConnected(true);
    controller->Disconnect();
    controller->SetNpadStyleIndex(type);
    if (connected) {
        controller->Connect(true);
    }
    Persist(c, *controller);
}

struct ButtonDef {
    NB::Values id;
    const char* name;
};

const std::array<ButtonDef, 18> Buttons{{
    {NB::A, "A"},
    {NB::B, "B"},
    {NB::X, "X"},
    {NB::Y, "Y"},
    {NB::L, "L"},
    {NB::R, "R"},
    {NB::ZL, "ZL"},
    {NB::ZR, "ZR"},
    {NB::Plus, "Plus (+)"},
    {NB::Minus, "Moins (−)"},
    {NB::DUp, QT_TRANSLATE_NOOP("Douswitch", "Croix : haut")},
    {NB::DDown, QT_TRANSLATE_NOOP("Douswitch", "Croix : bas")},
    {NB::DLeft, QT_TRANSLATE_NOOP("Douswitch", "Croix : gauche")},
    {NB::DRight, QT_TRANSLATE_NOOP("Douswitch", "Croix : droite")},
    {NB::LStick, QT_TRANSLATE_NOOP("Douswitch", "Clic du stick gauche")},
    {NB::RStick, QT_TRANSLATE_NOOP("Douswitch", "Clic du stick droit")},
    {NB::Home, QT_TRANSLATE_NOOP("Douswitch", "Home")},
    {NB::Screenshot, QT_TRANSLATE_NOOP("Douswitch", "Capture")},
}};

QVector<MenuEntry> ButtonsMenu(Context c, int player) {
    QVector<MenuEntry> entries;
    EmulatedController* controller = ControllerOf(c, player);
    for (const auto& def : Buttons) {
        MenuEntry entry;
        const QString name = QCoreApplication::translate("Douswitch", def.name);
        entry.label = name;
        entry.detail = BindingText(*c.input, controller->GetButtonParam(def.id));
        const auto id = def.id;
        entry.activate = [c, player, id, name] {
            c.home->StartCapture(
                QObject::tr("Appuie sur le bouton à utiliser pour « %1 »").arg(name),
                InputCommon::Polling::InputType::Button,
                [c, player, id](const Common::ParamPackage& params) {
                    EmulatedController* target = ControllerOf(c, player);
                    target->SetButtonParam(id, params);
                    Persist(c, *target);
                });
        };
        entries << entry;
    }
    MenuEntry reset;
    reset.label = QObject::tr("Remettre les boutons par défaut");
    reset.activate = [c, player] {
        const auto mapped = ControllerOf(c, player)->GetMappedDevices();
        for (const auto& device : Devices(c)) {
            if (!mapped.empty() && SameDevice(device, mapped[0])) {
                UseDevice(c, player, device);
                return;
            }
        }
    };
    entries << reset;
    return entries;
}

QVector<MenuEntry> PlayerMenu(Context c, int player) {
    QVector<MenuEntry> entries;
    EmulatedController* controller = ControllerOf(c, player);

    MenuEntry connected;
    connected.label = QObject::tr("Joueur actif");
    connected.checked = [c, player] { return ControllerOf(c, player)->IsConnected(true); };
    connected.activate = [c, player] {
        EmulatedController* target = ControllerOf(c, player);
        if (target->IsConnected(true)) {
            target->Disconnect();
        } else {
            target->Connect(true);
        }
        Persist(c, *target);
    };
    entries << connected;

    MenuEntry device;
    device.label = QObject::tr("Manette utilisée");
    device.detail = DeviceName(c, *controller);
    device.submenu = [c, player] {
        QVector<MenuEntry> list;
        const auto mapped = ControllerOf(c, player)->GetMappedDevices();
        for (const auto& d : Devices(c)) {
            MenuEntry entry;
            entry.label = QString::fromStdString(d.Get("display", "?"));
            if (!mapped.empty() && SameDevice(d, mapped[0])) {
                entry.detail = QObject::tr("Actuelle");
            }
            entry.activate = [c, player, d] { UseDevice(c, player, d); };
            entry.pops_page = true;
            list << entry;
        }
        return list;
    };
    entries << device;

    MenuEntry type;
    type.label = QObject::tr("Type de manette");
    type.detail = TypeName(controller->GetNpadStyleIndex(true));
    type.submenu = [c, player] {
        QVector<MenuEntry> list;
        std::vector<NpadStyleIndex> types{NpadStyleIndex::Fullkey, NpadStyleIndex::JoyconDual,
                                          NpadStyleIndex::JoyconLeft, NpadStyleIndex::JoyconRight,
                                          NpadStyleIndex::GameCube};
        if (player == 0) {
            types.insert(types.begin() + 1, NpadStyleIndex::Handheld);
        }
        const auto current = ControllerOf(c, player)->GetNpadStyleIndex(true);
        for (const auto t : types) {
            MenuEntry entry;
            entry.label = TypeName(t);
            if (t == current) {
                entry.detail = QObject::tr("Actuel");
            }
            entry.activate = [c, player, t] { SetType(c, player, t); };
            entry.pops_page = true;
            list << entry;
        }
        return list;
    };
    entries << type;

    MenuEntry vibration;
    vibration.label = QObject::tr("Vibrations");
    vibration.checked = [player] {
        return Settings::values.players.GetValue()[player].vibration_enabled;
    };
    vibration.activate = [c, player] {
        auto& p = Settings::values.players.GetValue()[player];
        p.vibration_enabled = !p.vibration_enabled;
        if (c.save) {
            c.save();
        }
    };
    entries << vibration;

    MenuEntry buttons;
    buttons.label = QObject::tr("Boutons");
    buttons.detail = QObject::tr("Changer un bouton");
    buttons.submenu = [c, player] { return ButtonsMenu(c, player); };
    entries << buttons;
    return entries;
}

} // namespace

QVector<MenuEntry> ControllersMenu(Home& home, Core::HID::HIDCore& hid_core,
                                   InputCommon::InputSubsystem& input_subsystem,
                                   std::function<void()> save) {
    const Context c{&home, &hid_core, &input_subsystem, std::move(save)};
    QVector<MenuEntry> entries;

    MenuEntry automatic;
    automatic.label = QObject::tr("Attribution automatique des manettes");
    automatic.detail = QObject::tr("Chaque manette prend le joueur suivant");
    automatic.checked = [] { return IsAutomatic(); };
    automatic.activate = [c] {
        Settings::values.controller_applet_mode.SetValue(IsAutomatic()
                                                             ? Settings::AppletMode::HLE
                                                             : Settings::AppletMode::ConsoleMode);
        if (c.save) {
            c.save();
        }
    };
    entries << automatic;

    for (int player = 0; player < Players; ++player) {
        const EmulatedController* controller = ControllerOf(c, player);
        MenuEntry entry;
        entry.label = QObject::tr("Joueur %1").arg(player + 1);
        entry.detail = controller->IsConnected(true)
                           ? QStringLiteral("%1 · %2").arg(
                                 TypeName(controller->GetNpadStyleIndex(true)),
                                 DeviceName(c, *controller))
                           : QObject::tr("Inactif");
        entry.submenu = [c, player] { return PlayerMenu(c, player); };
        entries << entry;
    }

    MenuEntry detected;
    detected.label = QObject::tr("Manettes détectées");
    detected.submenu = [c] {
        QVector<MenuEntry> list;
        for (const auto& d : Devices(c)) {
            MenuEntry entry;
            entry.label = QString::fromStdString(d.Get("display", "?"));
            list << entry;
        }
        return list;
    };
    entries << detected;
    return entries;
}

} // namespace Douswitch
