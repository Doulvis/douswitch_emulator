// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <optional>

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include "common/common_types.h"
#include "yuzu/douswitch/pad.h"

class QAction;
class QMenu;

namespace Common {
class ParamPackage;
}
namespace InputCommon {
class InputSubsystem;
namespace Polling {
enum class InputType;
}
} // namespace InputCommon

namespace Service::Account {
class ProfileManager;
}

namespace Douswitch {

struct GameEntry {
    QString title;
    QString path;
    QString version;
    QString add_ons;
    QString file_type;
    u64 program_id{};
    u64 play_time{}; ///< seconds
    QPixmap icon;
};

/// One row of a console menu page
struct MenuEntry {
    QString label;
    QString detail;
    QPixmap icon;
    std::function<void()> activate;            ///< action (none = submenu or disabled)
    std::function<QVector<MenuEntry>()> submenu; ///< lazily built page
    std::function<bool()> checked;             ///< set for on/off entries
    std::function<bool()> enabled;             ///< optional
    bool closes_menus = false;                 ///< back to the home screen once activated
    bool pops_page = false;                    ///< back to the page below once activated
};

/// A high resolution picture of a game, if there is one in the "covers" folder of the user
/// directory (where the Douswitch launcher puts them): <kind>-<program id>.jpg or .png, kind
/// "cover" being the square art the tiles and game pages show. A null image when there is none;
/// the 256 px icon of the game is shown then.
QImage GameArt(const QString& kind, u64 program_id);

/// Turns a Qt menu (and its submenus) into console menu entries that trigger its actions
QVector<MenuEntry> EntriesFromMenu(QMenu* menu);

/// Removes the keyboard accelerators and the shortcut part of a menu text
QString CleanMenuText(QString text);

/// Full-screen home menu of the Douswitch console interface
class Home : public QWidget {
    Q_OBJECT

public:
    struct Callbacks {
        std::function<QVector<GameEntry>()> load_games;
        std::function<void(const GameEntry&)> launch;
        std::function<QVector<MenuEntry>(const GameEntry&, std::shared_ptr<QMenu>&)> game_menu;
        std::function<QVector<MenuEntry>()> add_games_menu;
        std::function<QVector<MenuEntry>()> multiplayer_menu;
        std::function<QVector<MenuEntry>()> all_menus;
        std::function<QVector<MenuEntry>()> power_menu;
        std::function<QVector<MenuEntry>()> settings_menu;
        std::function<QVector<MenuEntry>()> controllers_menu;
        std::function<QVector<MenuEntry>()> saves_menu;
        std::function<QVector<MenuEntry>(const GameEntry&)> game_saves_menu;
        std::function<void()> save_config;
    };

    Home(Service::Account::ProfileManager& profile_manager, Pad& pad,
         InputCommon::InputSubsystem& input_subsystem, QWidget* parent = nullptr);
    ~Home() override;

    Callbacks callbacks;

    /// Reloads the games shortly (several model changes in a row make one reload)
    void ScheduleReload();
    /// Handles a controller button; the caller routes buttons here only when the home has focus
    void HandleButton(Button button);
    /// Closes every menu page and selects the most recent game
    void ResetToHome();
    /// Opens the profile picker (as the avatar does)
    void OpenProfiles();
    /// Waits for a button (or a stick) of any controller, then calls done with it
    void StartCapture(const QString& prompt, InputCommon::Polling::InputType type,
                      std::function<void(const Common::ParamPackage&)> done);
    /// Rebuilds the entries of the page shown (after a change made outside of it)
    void RefreshPage();
    /// Whether the developer mode (advanced settings and menus) is on
    static bool DevMode();
    /// Shows a wait message over everything and ignores the input (empty text: done)
    void SetBusy(const QString& text);
    /// Shows a short message at the bottom for a few seconds
    void Notify(const QString& text, bool error = false);
    /// A dot on the settings icon (an update is available)
    void SetSettingsBadge(bool on);
    const QVector<GameEntry>& Games() const {
        return games;
    }

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;

private:
    enum class Zone { Top, Games };
    enum class TopId { AddGames, Controllers, Settings, Multiplayer, AllMenus, Power, Saves };
    int MinusTarget() const;
    QVector<TopId> TopIds() const;
    int TopCount() const;

    struct Page {
        QString title;
        QString subtitle;
        QPixmap hero;
        QVector<MenuEntry> entries;
        std::function<QVector<MenuEntry>()> refresh;
        std::shared_ptr<QMenu> menu; ///< keeps the actions of a game menu alive
        int index = 0;
        double scroll = 0;
    };

    struct Hint {
        QString glyph;
        QString label;
        Button button;
    };

    void Reload();
    void Tick();
    void SelectGame(int index);
    void SelectTop(int index);
    void ActivateTop(int index);
    void Launch(const GameEntry& game);
    void OpenGameMenu(const GameEntry& game);
    void OpenProfilesFor(std::optional<GameEntry> then_launch);
    void PollCapture();
    void EndCapture(bool cancelled);
    void PaintCapture(QPainter& p);
    void PaintBusy(QPainter& p);
    void PaintToast(QPainter& p);
    void PushPage(Page page);
    void PopPage();
    void ActivateEntry(int index);
    void HandlePageButton(Button button);
    QVector<Hint> CurrentHints() const;

    QPixmap CurrentAvatar() const;
    QString CurrentUserName() const;

    // Painting
    double U() const;
    /// Whether something moves (then every frame repaints; otherwise only the focus ring)
    bool Animating() const;
    /// The picture of a game's tile, rounded, at the size of a large tile in device pixels
    const QPixmap& TileArt(const GameEntry& game);
    /// The best picture of a game for a page: its cover if there is one, else its icon
    QPixmap HeroArt(const GameEntry& game) const;
    void PaintBackground(QPainter& p);
    void PaintTopBar(QPainter& p);
    void PaintInfoCard(QPainter& p);
    void PaintShelf(QPainter& p);
    void PaintFooter(QPainter& p, const QVector<Hint>& hints);
    void PaintPage(QPainter& p, Page& page);
    void PaintRing(QPainter& p, const QRectF& rect, double radius) const;
    QRectF TopItemRect(int index) const;
    QRectF PageRowRect(const Page& page, int row) const;
    int PageVisibleRows() const;

    Service::Account::ProfileManager& profile_manager;
    Pad& pad;
    InputCommon::InputSubsystem& input_subsystem;

    // Waiting for a controller input (button mapping)
    bool capturing = false;
    QString capture_prompt;
    QTimer capture_timer;
    QElapsedTimer capture_clock;
    std::function<void(const Common::ParamPackage&)> capture_done;

    QString busy_text;
    bool settings_badge = false;
    QString toast_text;
    bool toast_error = false;
    QElapsedTimer toast_clock;

    QVector<GameEntry> games;
    Zone zone = Zone::Games;
    int game_index = 0;
    int top_index = 1;
    QString selected_path;
    QVector<Page> pages;

    // Animation
    QTimer frame_timer;
    QTimer reload_timer;
    QElapsedTimer clock;
    qint64 last_tick = 0;
    double shelf_offset = 0;
    QVector<double> tile_grow;

    // Caches, in device pixels (sharp on a 4K screen or with a display scale)
    QPixmap bg_cache;                  ///< the whole background: art and gradients
    QString bg_cache_key;              ///< the game it shows (its path)
    QSize bg_cache_size;
    qreal bg_cache_dpr = 0;
    QHash<QString, QPixmap> tile_cache; ///< rounded tile pictures, by game path and icon
    int tile_cache_side = 0;
    mutable QHash<QString, QPixmap> avatar_cache; ///< by profile, read once
    mutable QRect ring_dirty; ///< where the focus ring was painted (repainted when nothing moves)
    qint64 last_full_paint = 0; ///< when nothing moves, the whole screen repaints once a second
    int ring_frame = 0;

    // Mouse
    QVector<QPair<QRectF, Button>> hint_rects;
    QPointF last_mouse;
};

} // namespace Douswitch
