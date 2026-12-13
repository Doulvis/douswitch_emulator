// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QKeyEvent>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QTabBar>
#include <QTabWidget>

#include "yuzu/douswitch/dialog_nav.h"
#include "yuzu/douswitch/sounds.h"

namespace Douswitch {

namespace {

const QColor Accent{0x1f, 0xd3, 0xec};
const QColor Accent2{0x6f, 0xf4, 0xff};

/// The window the controller drives: a popup, or a window that is not the main window
QWidget* TargetWindow() {
    if (QWidget* popup = QApplication::activePopupWidget()) {
        return popup;
    }
    QWidget* active = QApplication::activeWindow();
    if (active && !qobject_cast<QMainWindow*>(active)) {
        return active;
    }
    if (QWidget* modal = QApplication::activeModalWidget()) {
        return modal;
    }
    return nullptr;
}

bool CanTakeFocus(const QWidget* w) {
    return w->isVisible() && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus);
}

template <typename T>
T* Ancestor(QWidget* w) {
    for (; w != nullptr; w = w->parentWidget()) {
        if (auto* t = qobject_cast<T*>(w)) {
            return t;
        }
        if (w->isWindow()) {
            break;
        }
    }
    return nullptr;
}

double Scale(const QWidget* w) {
    const QScreen* screen = w->screen();
    return screen ? std::max(1.0, screen->geometry().height() / 1080.0) : 1.0;
}

} // namespace

// ---------------------------------------------------------------- FocusRing

FocusRing::FocusRing(QWidget* window) : QWidget{window} {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    clock.start();
}

void FocusRing::SetTarget(QRect rect) {
    target = rect;
    update();
}

void FocusRing::paintEvent(QPaintEvent*) {
    if (target.isNull()) {
        return;
    }
    QPainter p{this};
    p.setRenderHint(QPainter::Antialiasing);
    const double s = Scale(this);
    const double t = 0.5 + 0.5 * std::sin(clock.elapsed() / 1300.0 * 2 * 3.14159265);
    const QColor ring{static_cast<int>(Accent.red() + (Accent2.red() - Accent.red()) * t),
                      static_cast<int>(Accent.green() + (Accent2.green() - Accent.green()) * t),
                      static_cast<int>(Accent.blue() + (Accent2.blue() - Accent.blue()) * t)};
    QColor glow = ring;
    glow.setAlpha(70);
    const QRectF r = QRectF(target).adjusted(-3 * s, -3 * s, 3 * s, 3 * s);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(glow, 6 * s));
    p.drawRoundedRect(r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 6 * s, 6 * s);
    p.setPen(QPen(ring, 3 * s));
    p.drawRoundedRect(r, 5 * s, 5 * s);
}

// ---------------------------------------------------------------- HintBar

HintBar::HintBar()
    : QWidget{nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                           Qt::WindowDoesNotAcceptFocus} {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
}

namespace {
const std::array<std::pair<const char*, const char*>, 6> DialogHints{{
    {"A", QT_TRANSLATE_NOOP("Douswitch", "Choisir")},
    {"B", QT_TRANSLATE_NOOP("Douswitch", "Annuler")},
    {"+", QT_TRANSLATE_NOOP("Douswitch", "Valider")},
    {"−", QT_TRANSLATE_NOOP("Douswitch", "Appliquer")},
    {"L R", QT_TRANSLATE_NOOP("Douswitch", "Onglets")},
    {"ZL ZR", QT_TRANSLATE_NOOP("Douswitch", "Catégories")},
}};
}

void HintBar::paintEvent(QPaintEvent*) {
    QPainter p{this};
    p.setRenderHint(QPainter::Antialiasing);
    const double s = Scale(this);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(20, 20, 22, 230));
    p.drawRoundedRect(QRectF(rect()), height() / 2.0, height() / 2.0);

    QFont label{QStringLiteral("Segoe UI")};
    label.setPixelSize(static_cast<int>(17 * s));
    QFont glyph = label;
    glyph.setPixelSize(static_cast<int>(12 * s));
    glyph.setWeight(QFont::ExtraBold);
    const QFontMetricsF fm{label};
    const QFontMetricsF gm{glyph};
    double x = 22 * s;
    const double cy = height() / 2.0;
    for (const auto& [g, text] : DialogHints) {
        const QString glyph_text = QString::fromUtf8(g);
        const double gw = std::max(24 * s, gm.horizontalAdvance(glyph_text) + 14 * s);
        const QRectF gr(x, cy - 12 * s, gw, 24 * s);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xf4, 0xf4, 0xf5));
        p.drawRoundedRect(gr, 12 * s, 12 * s);
        p.setPen(QColor(0x14, 0x14, 0x16));
        p.setFont(glyph);
        p.drawText(gr, Qt::AlignCenter, glyph_text);
        x += gw + 8 * s;
        const QString label_text = QCoreApplication::translate("Douswitch", text);
        p.setPen(QColor(0xf4, 0xf4, 0xf5));
        p.setFont(label);
        p.drawText(QRectF(x, 0, fm.horizontalAdvance(label_text) + 2, height()),
                   Qt::AlignLeft | Qt::AlignVCenter, label_text);
        x += fm.horizontalAdvance(label_text) + 26 * s;
    }
    const int wanted = static_cast<int>(x);
    if (width() != wanted) {
        resize(wanted, height());
    }
}

// ---------------------------------------------------------------- DialogNav

DialogNav::DialogNav(QObject* parent) : QObject{parent} {
    hints = new HintBar();
    refresh_timer.setInterval(60);
    connect(&refresh_timer, &QTimer::timeout, this, &DialogNav::Refresh);
}

DialogNav::~DialogNav() {
    delete hints;
    delete ring.data();
}

void DialogNav::SetEnabled(bool enabled_) {
    enabled = enabled_;
    if (enabled) {
        refresh_timer.start();
    } else {
        refresh_timer.stop();
        hints->hide();
        if (ring) {
            ring->hide();
        }
    }
}

void DialogNav::Refresh() {
    QWidget* window = TargetWindow();
    const bool dialog = window && !QApplication::activePopupWidget();
    if (!dialog) {
        hints->hide();
        if (ring) {
            ring->hide();
        }
        return;
    }

    // Ring around the focused widget
    QWidget* focus = QApplication::focusWidget();
    if (!ring || ring->parentWidget() != window) {
        delete ring.data();
        ring = new FocusRing(window);
    }
    ring->setGeometry(window->rect());
    if (focus && focus->window() == window && focus->isVisible()) {
        ring->SetTarget(QRect(focus->mapTo(window, QPoint(0, 0)), focus->size()));
        ring->show();
        ring->raise();
    } else {
        ring->hide();
    }

    // Hint bar below the dialog, or at the bottom of the screen
    const double s = Scale(window);
    const int h = static_cast<int>(44 * s);
    if (hints->height() != h) {
        hints->resize(std::max(hints->width(), 600), h);
    }
    const QRect frame = window->frameGeometry();
    const QRect screen =
        window->screen() ? window->screen()->availableGeometry() : QRect(0, 0, 1920, 1080);
    int y = frame.bottom() + static_cast<int>(10 * s);
    if (y + h > screen.bottom() - 8) {
        y = screen.bottom() - h - static_cast<int>(16 * s);
    }
    const int x = std::clamp(frame.center().x() - hints->width() / 2, screen.left(),
                             screen.right() - hints->width());
    hints->move(x, y);
    if (!hints->isVisible()) {
        hints->show();
    }
    hints->raise();
}

void DialogNav::SendKey(QWidget* target, int key, Qt::KeyboardModifiers modifiers) {
    if (!target) {
        return;
    }
    QKeyEvent press{QEvent::KeyPress, key, modifiers};
    QCoreApplication::sendEvent(target, &press);
    QKeyEvent release{QEvent::KeyRelease, key, modifiers};
    QCoreApplication::sendEvent(target, &release);
}

void DialogNav::MoveFocus(QWidget* window, bool next) {
    QWidget* focus = QApplication::focusWidget();
    if (!focus || focus->window() != window) {
        // Nothing focused yet: start on the first widget that can take it
        for (QWidget* child : window->findChildren<QWidget*>()) {
            if (CanTakeFocus(child)) {
                child->setFocus(Qt::TabFocusReason);
                return;
            }
        }
        return;
    }
    SendKey(focus, next ? Qt::Key_Tab : Qt::Key_Backtab,
            next ? Qt::NoModifier : Qt::ShiftModifier);
}

void DialogNav::SwitchTab(QWidget* window, QWidget* focus, int step) {
    QTabWidget* tabs = focus ? Ancestor<QTabWidget>(focus) : nullptr;
    if (!tabs) {
        for (auto* candidate : window->findChildren<QTabWidget*>()) {
            if (candidate->isVisible()) {
                tabs = candidate;
                break;
            }
        }
    }
    if (!tabs || tabs->count() < 2) {
        Play(Sound::Error);
        return;
    }
    int index = tabs->currentIndex();
    for (int tries = 0; tries < tabs->count(); ++tries) {
        index = (index + step + tabs->count()) % tabs->count();
        if (tabs->isTabEnabled(index) && tabs->isTabVisible(index)) {
            break;
        }
    }
    tabs->setCurrentIndex(index);
    tabs->tabBar()->setFocus(Qt::TabFocusReason);
    Play(Sound::Move);
}

void DialogNav::SwitchCategory(QWidget* window, int step) {
    // The configuration window: the list of categories on the left
    auto* list = window->findChild<QListWidget*>(QStringLiteral("selectorList"));
    if (!list || list->count() < 2) {
        Play(Sound::Error);
        return;
    }
    const int row = (list->currentRow() + step + list->count()) % list->count();
    list->setCurrentRow(row);
    list->setFocus(Qt::TabFocusReason);
    Play(Sound::Move);
}

void DialogNav::Accept(QWidget* window) {
    for (auto* box : window->findChildren<QDialogButtonBox*>()) {
        if (!box->isVisible()) {
            continue;
        }
        for (QAbstractButton* button : box->buttons()) {
            const auto role = box->buttonRole(button);
            if ((role == QDialogButtonBox::AcceptRole || role == QDialogButtonBox::YesRole) &&
                button->isEnabled()) {
                Play(Sound::Select);
                button->click();
                return;
            }
        }
    }
    for (auto* button : window->findChildren<QPushButton*>()) {
        if (button->isDefault() && button->isVisible() && button->isEnabled()) {
            Play(Sound::Select);
            button->click();
            return;
        }
    }
    SendKey(QApplication::focusWidget() ? QApplication::focusWidget() : window, Qt::Key_Return);
}

bool DialogNav::HandleButton(Button button) {
    if (!enabled) {
        return false;
    }
    QWidget* window = TargetWindow();
    if (!window) {
        return false;
    }
    // A controller button is being bound (controls, hotkeys): leave it to the dialog
    if (QWidget::keyboardGrabber() || QWidget::mouseGrabber()) {
        return true;
    }

    QWidget* focus = QApplication::focusWidget();
    if (focus && focus->window() != window) {
        focus = nullptr;
    }

    // Menus and dropdown lists
    if (window == QApplication::activePopupWidget()) {
        QWidget* target = focus ? focus : window;
        switch (button) {
        case Button::Up:
            SendKey(target, Qt::Key_Up);
            break;
        case Button::Down:
            SendKey(target, Qt::Key_Down);
            break;
        case Button::Left:
            SendKey(target, Qt::Key_Left);
            break;
        case Button::Right:
            SendKey(target, Qt::Key_Right);
            break;
        case Button::A:
            Play(Sound::Select);
            SendKey(target, Qt::Key_Return);
            return true;
        case Button::B:
            Play(Sound::Back);
            SendKey(target, Qt::Key_Escape);
            return true;
        default:
            return true;
        }
        Play(Sound::Move);
        return true;
    }

    if (!focus) {
        MoveFocus(window, true);
        focus = QApplication::focusWidget();
        if (button == Button::Up || button == Button::Down) {
            Play(Sound::Move);
            return true;
        }
    }

    auto* view = qobject_cast<QAbstractItemView*>(focus);
    auto* combo = qobject_cast<QComboBox*>(focus);
    auto* spin = qobject_cast<QAbstractSpinBox*>(focus);
    auto* slider = qobject_cast<QAbstractSlider*>(focus);
    auto* tab_bar = qobject_cast<QTabBar*>(focus);
    auto* abstract_button = qobject_cast<QAbstractButton*>(focus);

    switch (button) {
    case Button::Up:
    case Button::Down: {
        const bool down = button == Button::Down;
        if (view && view->model()) {
            // Inside the list first, then out of it at its ends
            const QModelIndex before = view->currentIndex();
            SendKey(view, down ? Qt::Key_Down : Qt::Key_Up);
            if (view->currentIndex() == before) {
                MoveFocus(window, down);
            }
        } else {
            MoveFocus(window, down);
        }
        Play(Sound::Move);
        return true;
    }
    case Button::Left:
    case Button::Right: {
        const bool right = button == Button::Right;
        if (spin) {
            SendKey(spin, right ? Qt::Key_Up : Qt::Key_Down);
        } else if (combo) {
            const int index = combo->currentIndex() + (right ? 1 : -1);
            if (index >= 0 && index < combo->count()) {
                combo->setCurrentIndex(index);
            }
        } else if (slider || tab_bar || view) {
            SendKey(focus, right ? Qt::Key_Right : Qt::Key_Left);
        } else if (abstract_button) {
            MoveFocus(window, right);
        } else if (focus) {
            SendKey(focus, right ? Qt::Key_Right : Qt::Key_Left);
        }
        Play(Sound::Move);
        return true;
    }
    case Button::A:
        if (combo) {
            Play(Sound::Select);
            combo->showPopup();
        } else if (view) {
            const QModelIndex index = view->currentIndex();
            Play(Sound::Select);
            if (index.isValid() && (index.flags() & Qt::ItemIsUserCheckable)) {
                SendKey(view, Qt::Key_Space);
            } else {
                SendKey(view, Qt::Key_Return);
            }
        } else if (abstract_button) {
            Play(Sound::Select);
            abstract_button->animateClick();
        } else if (auto* group = Ancestor<QGroupBox>(focus); group && group->isCheckable() &&
                                                            focus == group) {
            Play(Sound::Toggle);
            group->setChecked(!group->isChecked());
        } else if (focus) {
            Play(Sound::Select);
            SendKey(focus, Qt::Key_Return);
        }
        return true;
    case Button::B:
        Play(Sound::Back);
        SendKey(focus ? focus : window, Qt::Key_Escape);
        return true;
    case Button::Plus:
        Accept(window);
        return true;
    case Button::Minus:
        for (auto* box : window->findChildren<QDialogButtonBox*>()) {
            if (QPushButton* apply = box->button(QDialogButtonBox::Apply);
                apply && apply->isVisible() && apply->isEnabled()) {
                Play(Sound::Select);
                apply->click();
                return true;
            }
        }
        Play(Sound::Error);
        return true;
    case Button::L:
    case Button::R:
        SwitchTab(window, focus, button == Button::R ? 1 : -1);
        return true;
    case Button::ZL:
    case Button::ZR:
        SwitchCategory(window, button == Button::ZR ? 1 : -1);
        return true;
    default:
        return true;
    }
}

} // namespace Douswitch
