// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include "yuzu/douswitch/pad.h"

namespace Douswitch {

/// Ring drawn around the focused widget of a dialog, so the focus can be seen from the couch
class FocusRing : public QWidget {
public:
    explicit FocusRing(QWidget* window);
    void SetTarget(QRect rect);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QRect target;
    QElapsedTimer clock;
};

/// Bar listing what the controller buttons do in dialogs
class HintBar : public QWidget {
public:
    HintBar();

protected:
    void paintEvent(QPaintEvent* event) override;
};

/// Drives the regular Qt dialogs, menus and popups with the controller, by turning the buttons
/// into the keys Qt already understands (Tab, arrows, Space, Escape...)
class DialogNav : public QObject {
    Q_OBJECT

public:
    explicit DialogNav(QObject* parent = nullptr);
    ~DialogNav() override;

    void SetEnabled(bool enabled);

    /// Handles the button if a dialog or a popup is active. Returns false otherwise.
    bool HandleButton(Button button);

private:
    void Refresh();
    void SendKey(QWidget* target, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
    void MoveFocus(QWidget* window, bool next);
    void SwitchTab(QWidget* window, QWidget* focus, int step);
    void SwitchCategory(QWidget* window, int step);
    void Accept(QWidget* window);

    bool enabled = false;
    QTimer refresh_timer;
    QPointer<FocusRing> ring;
    HintBar* hints = nullptr;
};

} // namespace Douswitch
