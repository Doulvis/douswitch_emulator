// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

#include "common/fs/path_util.h"
#include "common/settings.h"
#include "common/string_util.h"
#include "core/constants.h"
#include "core/hle/service/acc/profile_manager.h"
#include "common/param_package.h"
#include "input_common/main.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/douswitch/home.h"
#include "yuzu/douswitch/sounds.h"

namespace Douswitch {

namespace {

// Theme (dark), same values as the first Douswitch
const QColor Bg{0x14, 0x14, 0x16};
const QColor Surface{58, 58, 64, 184};
const QColor TextColor{0xf4, 0xf4, 0xf5};
const QColor TextDim{0xa1, 0xa1, 0xaa};
const QColor Line{255, 255, 255, 140};
const QColor TileBg{0x2f, 0x2f, 0x35};
const QColor Accent{0x1f, 0xd3, 0xec};
const QColor Accent2{0x6f, 0xf4, 0xff};

// Sizes, in units of 1/54 of the window height (as the rem of the first Douswitch)
constexpr double Gutter = 3.2;
constexpr double TileL = 20.0;
constexpr double TileS = 15.5;
constexpr double TileGap = 0.8;
constexpr double TileRadius = 1.0;
constexpr double TopIcon = 3.6;
constexpr double FooterH = 5.2;

QFont Font(double px, int weight = QFont::Normal) {
    QFont f{QStringLiteral("Segoe UI")};
    f.setPixelSize(std::max(1, static_cast<int>(std::lround(px))));
    f.setWeight(static_cast<QFont::Weight>(weight));
    return f;
}

QPainterPath Rounded(const QRectF& r, double radius) {
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    return path;
}

QString FormatPlayTime(u64 seconds) {
    const u64 hours = seconds / 3600;
    const u64 minutes = (seconds % 3600) / 60;
    if (hours == 0) {
        return QObject::tr("%1 min jouées").arg(std::max<u64>(1, minutes));
    }
    if (minutes == 0) {
        return QObject::tr("%1 h jouées").arg(hours);
    }
    return QObject::tr("%1 h %2 min jouées").arg(hours).arg(minutes);
}

// ---- Original icons, drawn in a 48x48 box (no proprietary artwork) ----

void IconAddGames(QPainter& p) {
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x22, 0xc5, 0x5e));
    p.drawRoundedRect(QRectF(6, 6, 36, 36), 9, 9);
    p.setPen(QPen(Qt::white, 3.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(24, 15), QPointF(24, 33));
    p.drawLine(QPointF(15, 24), QPointF(33, 24));
}

void IconGamepad(QPainter& p) {
    QPainterPath body;
    body.addRoundedRect(QRectF(4, 13, 40, 20), 10, 10);
    QPainterPath grips;
    grips.addEllipse(QRectF(5, 22, 13, 15));
    grips.addEllipse(QRectF(30, 22, 13, 15));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xff, 0x9f, 0x1c));
    p.drawPath(body.united(grips));
    p.setPen(QPen(Qt::white, 3, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(15.5, 19.5), QPointF(15.5, 26.5));
    p.drawLine(QPointF(12, 23), QPointF(19, 23));
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(32, 20.5), 2.2, 2.2);
    p.drawEllipse(QPointF(36, 25), 2.2, 2.2);
}

void IconSettings(QPainter& p) {
    QPainterPath gear;
    gear.addEllipse(QPointF(24, 24), 15, 15);
    for (int k = 0; k < 8; ++k) {
        QPainterPath tooth;
        tooth.addRoundedRect(QRectF(20.5, 3.5, 7, 10), 1.5, 1.5);
        QTransform t;
        t.translate(24, 24);
        t.rotate(45.0 * k);
        t.translate(-24, -24);
        gear = gear.united(t.map(tooth));
    }
    QPainterPath hole;
    hole.addEllipse(QPointF(24, 24), 7, 7);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xa7, 0xad, 0xb5));
    p.drawPath(gear.subtracted(hole));
}

void IconMultiplayer(QPainter& p) {
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x8b, 0x5c, 0xf6));
    p.drawEllipse(QPointF(24, 24), 19, 19);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(18, 19), 4.2, 4.2);
    p.drawEllipse(QPointF(30, 19), 4.2, 4.2);
    p.drawPie(QRectF(10, 25, 16, 14), 0, 180 * 16);
    p.drawPie(QRectF(22, 25, 16, 14), 0, 180 * 16);
}

void IconAllMenus(QPainter& p) {
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x2f, 0x9b, 0xff));
    p.drawRoundedRect(QRectF(6, 6, 36, 36), 9, 9);
    p.setBrush(Qt::white);
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j) {
            p.drawRoundedRect(QRectF(13.5 + i * 12, 13.5 + j * 12, 9, 9), 2.2, 2.2);
        }
    }
}

void IconPower(QPainter& p) {
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xff, 0x4d, 0x5a));
    p.drawEllipse(QPointF(24, 24), 19, 19);
    p.setPen(QPen(Qt::white, 3.4, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(24, 13), QPointF(24, 24));
    p.drawArc(QRectF(14, 14.5, 20, 20), 120 * 16, 300 * 16);
}

void IconSaves(QPainter& p) {
    // A floppy disk
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x14, 0xb8, 0xa6));
    QPainterPath body;
    body.moveTo(9, 6);
    body.lineTo(34, 6);
    body.lineTo(42, 14);
    body.lineTo(42, 39);
    body.quadTo(42, 42, 39, 42);
    body.lineTo(9, 42);
    body.quadTo(6, 42, 6, 39);
    body.lineTo(6, 9);
    body.quadTo(6, 6, 9, 6);
    p.drawPath(body);
    p.setBrush(Qt::white);
    p.drawRoundedRect(QRectF(13, 6, 18, 11), 1.5, 1.5);
    p.drawRoundedRect(QRectF(12, 25, 24, 17), 2, 2);
    p.setBrush(QColor(0x14, 0xb8, 0xa6));
    p.drawRect(QRectF(25, 8, 3.5, 7));
}

void IconController(QPainter& p, const QRectF& r, const QColor& color) {
    // Outline controller in a 24x24 box
    p.save();
    p.translate(r.topLeft());
    p.scale(r.width() / 24.0, r.height() / 24.0);
    p.setPen(QPen(color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(2.5, 7, 19, 10), 5, 5);
    p.drawLine(QPointF(7.5, 10.5), QPointF(7.5, 13.5));
    p.drawLine(QPointF(6, 12), QPointF(9, 12));
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QPointF(16, 11), 0.9, 0.9);
    p.drawEllipse(QPointF(17.6, 13), 0.9, 0.9);
    p.restore();
}

struct TopIconDef {
    const char* label;
    void (*draw)(QPainter&);
};

// In the order of Home::TopId
const std::array<TopIconDef, 7> TopIcons{{
    {QT_TRANSLATE_NOOP("Douswitch", "Ajouter des jeux"), IconAddGames},
    {QT_TRANSLATE_NOOP("Douswitch", "Manettes"), IconGamepad},
    {QT_TRANSLATE_NOOP("Douswitch", "Paramètres"), IconSettings},
    {QT_TRANSLATE_NOOP("Douswitch", "Multijoueur"), IconMultiplayer},
    {QT_TRANSLATE_NOOP("Douswitch", "Tous les menus"), IconAllMenus},
    {QT_TRANSLATE_NOOP("Douswitch", "Quitter"), IconPower},
    {QT_TRANSLATE_NOOP("Douswitch", "Sauvegardes"), IconSaves},
}};

QPixmap AvatarFor(Common::UUID uuid) {
    const auto path =
        Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir) /
        std::format("system/save/8000000000000010/su/avators/{}.jpg", uuid.FormattedString());
    QPixmap icon{QString::fromStdString(Common::FS::PathToUTF8String(path))};
    if (icon.isNull()) {
        icon.loadFromData(Core::Constants::ACCOUNT_BACKUP_JPEG.data(),
                          static_cast<u32>(Core::Constants::ACCOUNT_BACKUP_JPEG.size()));
    }
    return icon;
}

QString UserName(const Service::Account::ProfileManager& manager, Common::UUID uuid) {
    Service::Account::ProfileBase profile{};
    if (!manager.GetProfileBase(uuid, profile)) {
        return {};
    }
    return QString::fromStdString(Common::StringFromFixedZeroTerminatedBuffer(
        reinterpret_cast<const char*>(profile.username.data()), profile.username.size()));
}

} // namespace

QImage GameArt(const QString& kind, u64 program_id) {
    // Where each picture is, looked for once (the pictures are not kept: the tiles keep
    // their own scaled copy)
    static QHash<QString, QString> found;
    if (program_id == 0) {
        return {};
    }
    const QString name =
        kind + QLatin1Char('-') +
        QStringLiteral("%1").arg(program_id, 16, 16, QLatin1Char('0')).toUpper();
    auto it = found.constFind(name);
    if (it == found.constEnd()) {
        const QString dir = QDir::fromNativeSeparators(
            QString::fromStdString(Common::FS::PathToUTF8String(
                Common::FS::GetEdenPath(Common::FS::EdenPath::EdenDir) / "covers")));
        QString file;
        for (const auto* ext : {"jpg", "png", "jpeg", "webp"}) {
            const QString candidate =
                dir + QLatin1Char('/') + name + QLatin1Char('.') + QLatin1String(ext);
            if (QFileInfo::exists(candidate)) {
                file = candidate;
                break;
            }
        }
        it = found.insert(name, file);
    }
    return it.value().isEmpty() ? QImage{} : QImage{it.value()};
}

QString CleanMenuText(QString text) {
    const auto tab = text.indexOf(QLatin1Char('\t'));
    if (tab >= 0) {
        text.truncate(tab);
    }
    text.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    text.remove(QLatin1Char('&'));
    text.replace(QStringLiteral("\x01"), QStringLiteral("&"));
    if (text.endsWith(QStringLiteral("..."))) {
        text.chop(3);
    }
    return text.trimmed();
}

QVector<MenuEntry> EntriesFromMenu(QMenu* menu) {
    QVector<MenuEntry> entries;
    if (!menu) {
        return entries;
    }
    // Some menus fill themselves when they are about to show
    emit menu->aboutToShow();
    for (QAction* action : menu->actions()) {
        if (action->isSeparator() || !action->isVisible() || action->text().isEmpty()) {
            continue;
        }
        MenuEntry entry;
        entry.label = CleanMenuText(action->text());
        entry.icon = action->icon().pixmap(48, 48);
        QPointer<QAction> ptr{action};
        entry.enabled = [ptr] { return ptr && ptr->isEnabled(); };
        if (QMenu* sub = action->menu()) {
            QPointer<QMenu> sub_ptr{sub};
            entry.submenu = [sub_ptr] { return EntriesFromMenu(sub_ptr.data()); };
        } else {
            entry.activate = [ptr] {
                if (ptr) {
                    ptr->trigger();
                }
            };
            if (action->isCheckable()) {
                entry.checked = [ptr] { return ptr && ptr->isChecked(); };
            }
        }
        entries.push_back(std::move(entry));
    }
    return entries;
}

Home::Home(Service::Account::ProfileManager& profile_manager_, Pad& pad_,
           InputCommon::InputSubsystem& input_subsystem_, QWidget* parent)
    : QWidget{parent}, profile_manager{profile_manager_}, pad{pad_},
      input_subsystem{input_subsystem_} {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);

    clock.start();
    frame_timer.setInterval(16);
    connect(&frame_timer, &QTimer::timeout, this, &Home::Tick);

    reload_timer.setSingleShot(true);
    reload_timer.setInterval(250);
    connect(&reload_timer, &QTimer::timeout, this, &Home::Reload);

    capture_timer.setInterval(25);
    connect(&capture_timer, &QTimer::timeout, this, &Home::PollCapture);
}

bool Home::DevMode() {
    return UISettings::values.douswitch_dev_mode.GetValue();
}

QVector<Home::TopId> Home::TopIds() const {
    if (DevMode()) {
        return {TopId::AddGames, TopId::Controllers, TopId::Settings, TopId::Saves,
                TopId::Multiplayer, TopId::AllMenus, TopId::Power};
    }
    return {TopId::AddGames, TopId::Controllers, TopId::Settings, TopId::Saves, TopId::Power};
}

int Home::MinusTarget() const {
    return 1 + static_cast<int>(TopIds().indexOf(DevMode() ? TopId::AllMenus : TopId::Settings));
}

void Home::SetSettingsBadge(bool on) {
    settings_badge = on;
    update();
}

void Home::SetBusy(const QString& text) {
    busy_text = text;
    update();
}

void Home::Notify(const QString& text, bool error) {
    toast_text = text;
    toast_error = error;
    toast_clock.start();
    Play(error ? Sound::Error : Sound::Toggle);
    update();
}

int Home::TopCount() const {
    return 1 + static_cast<int>(TopIds().size());
}

void Home::RefreshPage() {
    if (pages.isEmpty() || !pages.back().refresh) {
        update();
        return;
    }
    Page& page = pages.back();
    page.entries = page.refresh();
    page.index = std::clamp(page.index, 0, std::max(0, static_cast<int>(page.entries.size()) - 1));
    update();
}

void Home::StartCapture(const QString& prompt, InputCommon::Polling::InputType type,
                        std::function<void(const Common::ParamPackage&)> done) {
    capture_prompt = prompt;
    capture_done = std::move(done);
    capturing = true;
    capture_clock.start();
    input_subsystem.BeginMapping(type);
    capture_timer.start();
    update();
}

void Home::PollCapture() {
    // The button that started the capture may still be held: ignore the first moment
    if (capture_clock.elapsed() < 350) {
        static_cast<void>(input_subsystem.GetNextInput());
        return;
    }
    if (capture_clock.elapsed() > 5350) {
        EndCapture(true);
        return;
    }
    const auto params = input_subsystem.GetNextInput();
    if (!params.Has("engine")) {
        return;
    }
    const auto engine = params.Get("engine", "");
    if (engine == "mouse" || engine == "cemuhookudp" || params.Has("motion")) {
        return;
    }
    capture_timer.stop();
    input_subsystem.StopMapping();
    capturing = false;
    Play(Sound::Select);
    auto done = std::move(capture_done);
    capture_done = nullptr;
    if (done) {
        done(params);
    }
    RefreshPage();
}

void Home::EndCapture(bool cancelled) {
    capture_timer.stop();
    input_subsystem.StopMapping();
    capturing = false;
    capture_done = nullptr;
    if (cancelled) {
        Play(Sound::Error);
    }
    update();
}

void Home::OpenProfiles() {
    OpenProfilesFor(std::nullopt);
}

Home::~Home() = default;

void Home::ScheduleReload() {
    reload_timer.start();
}

void Home::Reload() {
    if (!callbacks.load_games) {
        return;
    }
    games = callbacks.load_games();
    // Keep the same game selected
    int index = 0;
    for (int i = 0; i < games.size(); ++i) {
        if (games[i].path == selected_path) {
            index = i;
            break;
        }
    }
    game_index = std::clamp(index, 0, std::max(0, static_cast<int>(games.size()) - 1));
    selected_path = games.isEmpty() ? QString{} : games[game_index].path;
    tile_grow = QVector<double>(games.size(), 0.0);
    if (game_index < tile_grow.size()) {
        tile_grow[game_index] = 1.0;
    }
    shelf_offset = game_index;
    if (games.isEmpty()) {
        zone = Zone::Top;
    }
    // The pictures may have changed (an update installed, an avatar chosen); the tiles are
    // kept by icon, so those that did not change are not scaled again
    bg_cache = QPixmap{};
    avatar_cache.clear();
    if (tile_cache.size() > games.size() * 2) {
        tile_cache.clear();
    }
    update();
}

void Home::ResetToHome() {
    // Deferred: this can be called from an action of a page menu, which must stay alive
    QTimer::singleShot(0, this, [this] {
        pages.clear();
        selected_path.clear();
        zone = Zone::Games;
        Reload();
    });
}

void Home::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    last_tick = clock.elapsed();
    frame_timer.start();
    Reload();
    setFocus();
}

void Home::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    frame_timer.stop();
}

void Home::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    // Built again at the new size on the next paint
    bg_cache = QPixmap{};
    update();
}

double Home::U() const {
    return height() / 54.0;
}

bool Home::Animating() const {
    if (capturing || !busy_text.isEmpty() || !toast_text.isEmpty()) {
        return true;
    }
    if (shelf_offset != game_index) {
        return true;
    }
    for (int i = 0; i < tile_grow.size(); ++i) {
        if (tile_grow[i] != (i == game_index ? 1.0 : 0.0)) {
            return true;
        }
    }
    return false;
}

void Home::Tick() {
    const qint64 now = clock.elapsed();
    const double dt = std::clamp((now - last_tick) / 1000.0, 0.0, 0.1);
    last_tick = now;
    top_index = std::min(top_index, TopCount() - 1);
    const double k = std::min(1.0, dt * 14.0);
    // Close enough: the value lands, so that the screen stops being painted again
    const auto approach = [k](double& value, double target) {
        value += (target - value) * k;
        if (std::abs(target - value) < 0.002) {
            value = target;
        }
    };
    approach(shelf_offset, game_index);
    for (int i = 0; i < tile_grow.size(); ++i) {
        approach(tile_grow[i], i == game_index ? 1.0 : 0.0);
    }
    for (auto& page : pages) {
        const int visible = PageVisibleRows();
        double target = page.scroll;
        if (page.index < target) {
            target = page.index;
        } else if (page.index >= target + visible) {
            target = page.index - visible + 1;
        }
        page.scroll = std::round(target);
    }

    // Painting the whole screen 60 times a second costs a lot, even more in 4K. Only what
    // moves is painted again: everything while something slides or fades, otherwise the
    // pulsing focus ring alone, and the whole screen once a second (clock, controller,
    // states of the menu entries)
    const QWidget* top = window();
    if (!isVisible() || (top && top->isMinimized())) {
        return;
    }
    if (Animating()) {
        last_full_paint = now;
        update();
        return;
    }
    if (now - last_full_paint >= 1000) {
        last_full_paint = now;
        update();
        return;
    }
    if (isActiveWindow() && !ring_dirty.isEmpty() && (++ring_frame & 1) == 0) {
        update(ring_dirty);
    }
}

// ---------------------------------------------------------------- Navigation

void Home::SelectGame(int index) {
    if (games.isEmpty()) {
        return;
    }
    index = std::clamp(index, 0, static_cast<int>(games.size()) - 1);
    if (index != game_index || zone != Zone::Games) {
        Play(Sound::Move);
    }
    game_index = index;
    selected_path = games[index].path;
    zone = Zone::Games;
}

void Home::SelectTop(int index) {
    index = std::clamp(index, 0, TopCount() - 1);
    if (index != top_index || zone != Zone::Top) {
        Play(Sound::Move);
    }
    top_index = index;
    zone = Zone::Top;
}

void Home::ActivateTop(int index) {
    Play(Sound::Select);
    const auto push_menu = [this](const QString& title, const auto& builder) {
        if (!builder) {
            return;
        }
        Page page;
        page.title = title;
        page.entries = builder();
        page.refresh = builder;
        PushPage(std::move(page));
    };
    if (index == 0) {
        OpenProfilesFor(std::nullopt);
        return;
    }
    const auto ids = TopIds();
    if (index - 1 >= ids.size()) {
        return;
    }
    switch (ids[index - 1]) {
    case TopId::AddGames:
        push_menu(tr("Ajouter des jeux"), callbacks.add_games_menu);
        break;
    case TopId::Controllers:
        push_menu(tr("Manettes"), callbacks.controllers_menu);
        break;
    case TopId::Settings:
        push_menu(tr("Paramètres"), callbacks.settings_menu);
        break;
    case TopId::Multiplayer:
        push_menu(tr("Multijoueur"), callbacks.multiplayer_menu);
        break;
    case TopId::AllMenus:
        push_menu(tr("Tous les menus"), callbacks.all_menus);
        break;
    case TopId::Power:
        push_menu(tr("Quitter"), callbacks.power_menu);
        break;
    case TopId::Saves:
        push_menu(tr("Sauvegardes"), callbacks.saves_menu);
        break;
    }
}

void Home::Launch(const GameEntry& game) {
    Play(Sound::Launch);
    if (callbacks.launch) {
        callbacks.launch(game);
    }
}

void Home::OpenGameMenu(const GameEntry& game) {
    if (!callbacks.game_menu) {
        return;
    }
    Page page;
    page.title = game.title;
    QStringList sub;
    if (!game.version.isEmpty()) {
        sub << game.version;
    }
    sub << (game.play_time > 0 ? FormatPlayTime(game.play_time) : tr("Jamais joué"));
    page.subtitle = sub.join(QStringLiteral("  ·  "));
    page.hero = HeroArt(game);

    MenuEntry start;
    start.label = tr("Démarrer");
    start.activate = [this, game] { Launch(game); };
    MenuEntry profile;
    profile.label = tr("Démarrer avec un autre profil");
    profile.activate = [this, game] { OpenProfilesFor(game); };

    page.entries = {start, profile};
    if (callbacks.game_saves_menu) {
        MenuEntry saves;
        saves.label = tr("Sauvegardes");
        saves.submenu = [this, game] { return callbacks.game_saves_menu(game); };
        page.entries << saves;
    }
    page.entries += callbacks.game_menu(game, page.menu);
    PushPage(std::move(page));
}

void Home::OpenProfilesFor(std::optional<GameEntry> then_launch) {
    Page page;
    page.title = then_launch ? tr("Qui joue ?") : tr("Changer de profil");
    if (then_launch) {
        page.subtitle = then_launch->title;
    }
    const auto count = profile_manager.GetUserCount();
    const int current = Settings::values.current_user.GetValue();
    for (std::size_t i = 0; i < count; ++i) {
        const auto uuid = profile_manager.GetUser(i);
        if (!uuid) {
            continue;
        }
        MenuEntry entry;
        entry.label = UserName(profile_manager, *uuid);
        entry.icon = AvatarFor(*uuid);
        if (static_cast<int>(i) == current) {
            entry.detail = tr("Profil actuel");
        }
        entry.activate = [this, i, then_launch] {
            Settings::values.current_user.SetValue(static_cast<s32>(i));
            if (callbacks.save_config) {
                callbacks.save_config();
            }
            PopPage();
            if (then_launch) {
                // Leave the game menu too, the game starts
                pages.clear();
                Launch(*then_launch);
            }
        };
        page.entries.push_back(std::move(entry));
        if (static_cast<int>(i) == current) {
            page.index = page.entries.size() - 1;
        }
    }
    PushPage(std::move(page));
}

void Home::PushPage(Page page) {
    page.index = std::clamp(page.index, 0, std::max(0, static_cast<int>(page.entries.size()) - 1));
    pages.push_back(std::move(page));
    update();
}

void Home::PopPage() {
    if (pages.isEmpty()) {
        return;
    }
    // A game menu page owns the actions of its entries: its menu is deleted with deleteLater
    pages.pop_back();
    // What was changed in the page left can show in the one below (a device, a type...)
    RefreshPage();
}

void Home::ActivateEntry(int index) {
    if (pages.isEmpty()) {
        return;
    }
    Page& page = pages.back();
    if (index < 0 || index >= page.entries.size()) {
        return;
    }
    const MenuEntry entry = page.entries[index];
    if (entry.enabled && !entry.enabled()) {
        Play(Sound::Error);
        return;
    }
    if (entry.submenu) {
        Play(Sound::Select);
        Page sub;
        sub.title = entry.label;
        sub.entries = entry.submenu();
        sub.refresh = entry.submenu;
        if (sub.entries.isEmpty()) {
            Play(Sound::Error);
            return;
        }
        PushPage(std::move(sub));
        return;
    }
    if (!entry.activate) {
        Play(Sound::Error);
        return;
    }
    Play(entry.checked ? Sound::Toggle : Sound::Select);
    const int depth = pages.size();
    entry.activate();
    if (entry.closes_menus) {
        ResetToHome();
        return;
    }
    if (entry.pops_page && pages.size() == depth) {
        PopPage();
        return;
    }
    // The action may have changed states (checked, enabled, new items)
    if (pages.size() == depth && pages.back().refresh) {
        Page& current = pages.back();
        current.entries = current.refresh();
        current.index = std::clamp(current.index, 0,
                                   std::max(0, static_cast<int>(current.entries.size()) - 1));
    }
    update();
}

void Home::HandlePageButton(Button button) {
    Page& page = pages.back();
    const int count = page.entries.size();
    const auto move_to = [&](int index) {
        index = std::clamp(index, 0, std::max(0, count - 1));
        if (index != page.index) {
            Play(Sound::Move);
        }
        page.index = index;
    };
    switch (button) {
    case Button::Up:
        move_to(page.index - 1);
        break;
    case Button::Down:
        move_to(page.index + 1);
        break;
    case Button::L:
    case Button::Left:
        move_to(page.index - PageVisibleRows());
        break;
    case Button::R:
    case Button::Right:
        move_to(page.index + PageVisibleRows());
        break;
    case Button::A:
        ActivateEntry(page.index);
        break;
    case Button::B:
        Play(Sound::Back);
        PopPage();
        break;
    case Button::Home:
        Play(Sound::Back);
        ResetToHome();
        break;
    default:
        break;
    }
}

void Home::HandleButton(Button button) {
    if (capturing || !busy_text.isEmpty()) {
        return;
    }
    if (!pages.isEmpty()) {
        HandlePageButton(button);
        update();
        return;
    }
    if (zone == Zone::Top) {
        switch (button) {
        case Button::Left:
            SelectTop(top_index - 1);
            break;
        case Button::Right:
            SelectTop(top_index + 1);
            break;
        case Button::Down:
            if (!games.isEmpty()) {
                SelectGame(game_index);
            }
            break;
        case Button::A:
            ActivateTop(top_index);
            break;
        case Button::Minus:
            ActivateTop(MinusTarget());
            break;
        default:
            break;
        }
        update();
        return;
    }
    switch (button) {
    case Button::Left:
        SelectGame(game_index - 1);
        break;
    case Button::Right:
        SelectGame(game_index + 1);
        break;
    case Button::L:
        SelectGame(0);
        break;
    case Button::R:
        SelectGame(static_cast<int>(games.size()) - 1);
        break;
    case Button::Up:
        SelectTop(top_index);
        break;
    case Button::A:
        if (game_index < games.size()) {
            Launch(games[game_index]);
        }
        break;
    case Button::Y:
        if (game_index < games.size()) {
            Play(Sound::Select);
            OpenProfilesFor(games[game_index]);
        }
        break;
    case Button::Plus:
    case Button::X:
        if (game_index < games.size()) {
            Play(Sound::Select);
            OpenGameMenu(games[game_index]);
        }
        break;
    case Button::Minus:
        ActivateTop(MinusTarget());
        break;
    default:
        break;
    }
    update();
}

QVector<Home::Hint> Home::CurrentHints() const {
    if (capturing || !busy_text.isEmpty()) {
        return {};
    }
    if (!pages.isEmpty()) {
        return {{QStringLiteral("B"), tr("Retour"), Button::B},
                {QStringLiteral("A"), tr("OK"), Button::A}};
    }
    if (zone == Zone::Top || games.isEmpty()) {
        return {{QStringLiteral("A"), tr("OK"), Button::A}};
    }
    return {{QStringLiteral("−"), DevMode() ? tr("Menus") : tr("Paramètres"), Button::Minus},
            {QStringLiteral("+"), tr("Options"), Button::Plus},
            {QStringLiteral("Y"), tr("Changer de profil"), Button::Y},
            {QStringLiteral("A"), tr("Démarrer"), Button::A}};
}

// ---------------------------------------------------------------- Keyboard and mouse

bool Home::event(QEvent* event) {
    // The window's shortcuts would take these keys first (Échap is "Quitter le plein écran"):
    // in the console, without a modifier, they are its buttons
    if (event->type() == QEvent::ShortcutOverride) {
        auto* key = static_cast<QKeyEvent*>(event);
        if ((key->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier) {
            switch (key->key()) {
            case Qt::Key_Escape:
            case Qt::Key_Backspace:
            case Qt::Key_Return:
            case Qt::Key_Enter:
            case Qt::Key_Space:
            case Qt::Key_Left:
            case Qt::Key_Right:
            case Qt::Key_Up:
            case Qt::Key_Down:
                event->accept();
                return true;
            default:
                break;
            }
        }
    }
    return QWidget::event(event);
}

void Home::keyPressEvent(QKeyEvent* event) {
    std::optional<Button> button;
    switch (event->key()) {
    case Qt::Key_Left:
        button = Button::Left;
        break;
    case Qt::Key_Right:
        button = Button::Right;
        break;
    case Qt::Key_Up:
        button = Button::Up;
        break;
    case Qt::Key_Down:
        button = Button::Down;
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        button = Button::A;
        break;
    case Qt::Key_Escape:
    case Qt::Key_Backspace:
        button = Button::B;
        break;
    case Qt::Key_X:
        button = Button::X;
        break;
    case Qt::Key_Y:
        button = Button::Y;
        break;
    case Qt::Key_Plus:
    case Qt::Key_Menu:
        button = Button::Plus;
        break;
    case Qt::Key_Minus:
        button = Button::Minus;
        break;
    case Qt::Key_PageUp:
        button = Button::L;
        break;
    case Qt::Key_PageDown:
        button = Button::R;
        break;
    case Qt::Key_Home:
        button = Button::Home;
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    HandleButton(*button);
}

void Home::mouseMoveEvent(QMouseEvent* event) {
    const QPointF pos = event->position();
    if ((pos - last_mouse).manhattanLength() < 2) {
        return;
    }
    last_mouse = pos;
    if (!pages.isEmpty()) {
        Page& page = pages.back();
        for (int i = 0; i < page.entries.size(); ++i) {
            if (PageRowRect(page, i).contains(pos)) {
                if (i != page.index) {
                    Play(Sound::Move);
                    page.index = i;
                    update();
                }
                return;
            }
        }
        return;
    }
    for (int i = 0; i < TopCount(); ++i) {
        if (TopItemRect(i).contains(pos)) {
            if (i != top_index || zone != Zone::Top) {
                SelectTop(i);
                update();
            }
            return;
        }
    }
}

void Home::mousePressEvent(QMouseEvent* event) {
    if (capturing || !busy_text.isEmpty()) {
        return;
    }
    const QPointF pos = event->position();
    if (event->button() == Qt::RightButton) {
        HandleButton(Button::B);
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    for (const auto& [rect, button] : hint_rects) {
        if (rect.contains(pos)) {
            HandleButton(button);
            return;
        }
    }
    if (!pages.isEmpty()) {
        Page& page = pages.back();
        for (int i = 0; i < page.entries.size(); ++i) {
            if (PageRowRect(page, i).contains(pos)) {
                page.index = i;
                ActivateEntry(i);
                return;
            }
        }
        return;
    }
    for (int i = 0; i < TopCount(); ++i) {
        if (TopItemRect(i).contains(pos)) {
            top_index = i;
            zone = Zone::Top;
            ActivateTop(i);
            return;
        }
    }
    // Tiles: same layout as PaintShelf
    const double u = U();
    const double bottom = height() - (FooterH + 1.0 + 0.8) * u;
    double x = Gutter * u - shelf_offset * (TileS + TileGap) * u;
    for (int i = 0; i < games.size(); ++i) {
        const double size = (TileS + (TileL - TileS) * tile_grow.value(i)) * u;
        if (QRectF(x, bottom - size, size, size).contains(pos)) {
            if (i == game_index && zone == Zone::Games) {
                Launch(games[i]);
            } else {
                SelectGame(i);
            }
            return;
        }
        x += size + TileGap * u;
    }
}

void Home::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y() + event->angleDelta().x();
    if (delta == 0) {
        return;
    }
    if (!pages.isEmpty()) {
        HandleButton(delta < 0 ? Button::Down : Button::Up);
    } else {
        SelectGame(game_index + (delta < 0 ? 1 : -1));
    }
    update();
}

// ---------------------------------------------------------------- Profiles

QPixmap Home::CurrentAvatar() const {
    const auto uuid = profile_manager.GetUser(Settings::values.current_user.GetValue());
    if (!uuid) {
        return {};
    }
    // Painted on every frame: read from the disk once, not each time
    const QString key = QString::fromStdString(uuid->FormattedString());
    auto it = avatar_cache.constFind(key);
    if (it == avatar_cache.constEnd()) {
        it = avatar_cache.insert(key, AvatarFor(*uuid));
    }
    return it.value();
}

const QPixmap& Home::TileArt(const GameEntry& game) {
    const qreal dpr = devicePixelRatioF();
    const int side = std::max(1, static_cast<int>(std::lround(TileL * U() * dpr)));
    if (side != tile_cache_side) {
        tile_cache.clear();
        tile_cache_side = side;
    }
    const QString key = game.path + QLatin1Char('|') + QString::number(game.icon.cacheKey());
    auto it = tile_cache.constFind(key);
    if (it != tile_cache.constEnd()) {
        return it.value();
    }
    // The large cover if there is one (sharp in 4K), else the 256 px icon of the game
    QImage source = GameArt(QStringLiteral("cover"), game.program_id);
    if (source.isNull()) {
        source = game.icon.toImage();
    }
    QPixmap art;
    if (!source.isNull()) {
        const QImage scaled = source.scaled(side, side, Qt::KeepAspectRatioByExpanding,
                                            Qt::SmoothTransformation);
        // Rounded once here, antialiased, instead of clipping it on every frame
        QImage canvas(side, side, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QPainter c{&canvas};
        c.setRenderHint(QPainter::Antialiasing);
        c.setPen(Qt::NoPen);
        c.setBrush(Qt::white);
        const double radius = TileRadius * U() * dpr;
        c.drawRoundedRect(QRectF(0, 0, side, side), radius, radius);
        c.setCompositionMode(QPainter::CompositionMode_SourceIn);
        c.drawImage(QPointF((side - scaled.width()) / 2.0, (side - scaled.height()) / 2.0),
                    scaled);
        c.end();
        art = QPixmap::fromImage(canvas);
        art.setDevicePixelRatio(dpr);
    }
    return *tile_cache.insert(key, art);
}

QPixmap Home::HeroArt(const GameEntry& game) const {
    const QImage cover = GameArt(QStringLiteral("cover"), game.program_id);
    if (cover.isNull()) {
        return game.icon;
    }
    const qreal dpr = devicePixelRatioF();
    const int side = std::max(1, static_cast<int>(std::lround(18 * U() * dpr)));
    QPixmap art = QPixmap::fromImage(
        cover.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    art.setDevicePixelRatio(dpr);
    return art;
}

QString Home::CurrentUserName() const {
    const auto uuid = profile_manager.GetUser(Settings::values.current_user.GetValue());
    return uuid ? UserName(profile_manager, *uuid) : QString{};
}

// ---------------------------------------------------------------- Painting

void Home::PaintRing(QPainter& p, const QRectF& rect, double radius) const {
    const double u = U();
    const double t = 0.5 + 0.5 * std::sin(clock.elapsed() / 1300.0 * 2 * 3.14159265);
    const QColor ring{
        static_cast<int>(Accent.red() + (Accent2.red() - Accent.red()) * t),
        static_cast<int>(Accent.green() + (Accent2.green() - Accent.green()) * t),
        static_cast<int>(Accent.blue() + (Accent2.blue() - Accent.blue()) * t)};
    p.save();
    p.setBrush(Qt::NoBrush);
    // Glow
    for (int i = 3; i >= 1; --i) {
        QColor glow = ring;
        glow.setAlpha(static_cast<int>((22 + 18 * t) / i));
        const double grow = (0.5 + 0.35 * i) * u;
        p.setPen(QPen(glow, 0.45 * u));
        p.drawRoundedRect(rect.adjusted(-grow, -grow, grow, grow), radius + grow, radius + grow);
    }
    // Gap, then the ring
    p.setPen(QPen(Bg, 0.22 * u));
    const double gap = 0.11 * u;
    p.drawRoundedRect(rect.adjusted(-gap, -gap, gap, gap), radius + gap, radius + gap);
    p.setPen(QPen(ring, 0.28 * u));
    const double out = 0.36 * u;
    p.drawRoundedRect(rect.adjusted(-out, -out, out, out), radius + out, radius + out);
    p.restore();
    // What to paint again when only the ring pulses (glow and pen width included)
    const double reach = (0.5 + 0.35 * 3) * u + 0.45 * u + 2;
    ring_dirty |= p.transform()
                      .mapRect(rect.adjusted(-reach, -reach, reach, reach))
                      .toAlignedRect();
}

void Home::PaintBackground(QPainter& p) {
    const bool has_game = !games.isEmpty() && game_index < games.size();
    const QString key = has_game ? games[game_index].path : QString{};
    const qreal dpr = devicePixelRatioF();
    // The background (blurred art of the game and the two shades over it) is built once per
    // game and size, in device pixels, then copied: building it on every frame cost a lot
    if (bg_cache.isNull() || bg_cache_key != key || bg_cache_size != size() ||
        bg_cache_dpr != dpr) {
        bg_cache_key = key;
        bg_cache_size = size();
        bg_cache_dpr = dpr;
        bg_cache = QPixmap(std::max(1, static_cast<int>(std::lround(width() * dpr))),
                           std::max(1, static_cast<int>(std::lround(height() * dpr))));
        bg_cache.setDevicePixelRatio(dpr);
        bg_cache.fill(Bg);
        QPainter c{&bg_cache};
        c.setRenderHint(QPainter::SmoothPixmapTransform);
        if (has_game && !games[game_index].icon.isNull()) {
            // Very small, then very large: a cheap and smooth blur
            const QImage tiny = games[game_index].icon.toImage().scaled(
                12, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            const double side = std::max(width(), height()) * 1.2;
            c.setOpacity(0.55);
            c.drawImage(QRectF((width() - side) / 2.0, (height() - side) / 2.0, side, side), tiny);
            c.setOpacity(1.0);
        }
        if (has_game) {
            QLinearGradient horizontal(0, 0, width(), 0);
            QColor shade = Bg;
            shade.setAlphaF(0.95);
            horizontal.setColorAt(0, shade);
            shade.setAlphaF(0.6);
            horizontal.setColorAt(0.45, shade);
            shade.setAlphaF(0.15);
            horizontal.setColorAt(1, shade);
            c.fillRect(rect(), horizontal);
            QLinearGradient vertical(0, height(), 0, height() * 0.55);
            shade.setAlphaF(1);
            vertical.setColorAt(0, shade);
            shade.setAlphaF(0);
            vertical.setColorAt(1, shade);
            c.fillRect(rect(), vertical);
        }
    }
    p.drawPixmap(0, 0, bg_cache);
}

QRectF Home::TopItemRect(int index) const {
    const double u = U();
    const double top = 2.2 * u;
    const double avatar = 4.6 * u;
    const double box = (TopIcon + 1.2) * u;
    if (index == 0) {
        return QRectF(Gutter * u, top, avatar, avatar);
    }
    // avatar, gap, separator, gap, then the icons separated by the gap
    const double gap = 1.6 * u;
    const double first = Gutter * u + avatar + gap + 0.15 * u + gap;
    return QRectF(first + (index - 1) * (box + gap), top + (avatar - box) / 2, box, box);
}

void Home::PaintTopBar(QPainter& p) {
    const double u = U();
    const bool focus_top = zone == Zone::Top && pages.isEmpty();

    // Avatar
    const QRectF avatar_rect = TopItemRect(0);
    p.save();
    QRectF a = avatar_rect;
    if (focus_top && top_index == 0) {
        a = a.adjusted(-0.14 * u, -0.14 * u, 0.14 * u, 0.14 * u);
    }
    QPainterPath circle;
    circle.addEllipse(a);
    p.fillPath(circle, TileBg);
    const QPixmap avatar = CurrentAvatar();
    if (!avatar.isNull()) {
        p.setClipPath(circle);
        p.drawPixmap(a.toRect(), avatar);
        p.setClipping(false);
    }
    p.setPen(QPen(TextColor, 0.2 * u));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(a);
    p.restore();
    if (focus_top && top_index == 0) {
        PaintRing(p, a, a.width() / 2);
        p.setPen(Accent);
        p.setFont(Font(1.2 * u, QFont::DemiBold));
        const QString name = CurrentUserName();
        p.drawText(QRectF(a.left() - 5 * u, a.bottom() + 0.6 * u, a.width() + 10 * u, 2 * u),
                   Qt::AlignHCenter | Qt::AlignTop, name);
    }

    // Separator
    const double sep_x = avatar_rect.right() + 1.6 * u;
    p.fillRect(QRectF(sep_x, avatar_rect.center().y() - 1.6 * u, 0.15 * u, 3.2 * u),
               QColor(244, 244, 245, 204));

    // Icons
    const auto ids = TopIds();
    for (int i = 1; i < TopCount(); ++i) {
        const auto& icon = TopIcons[static_cast<std::size_t>(ids[i - 1])];
        QRectF r = TopItemRect(i);
        const bool focused = focus_top && top_index == i;
        if (focused) {
            r = r.adjusted(-0.14 * u, -0.14 * u, 0.14 * u, 0.14 * u);
        }
        const QRectF inner = r.adjusted(0.6 * u, 0.6 * u, -0.6 * u, -0.6 * u);
        p.save();
        p.translate(inner.topLeft());
        p.scale(inner.width() / 48.0, inner.height() / 48.0);
        icon.draw(p);
        p.restore();
        if (settings_badge && ids[i - 1] == TopId::Settings) {
            p.setPen(QPen(QColor(0x16, 0x16, 0x18), 0.25 * u));
            p.setBrush(QColor(0xff, 0x4d, 0x5a));
            p.drawEllipse(QPointF(inner.right() - 0.2 * u, inner.top() + 0.2 * u), 0.75 * u, 0.75 * u);
        }
        if (focused) {
            PaintRing(p, r, 1.0 * u);
            p.setPen(Accent);
            p.setFont(Font(1.2 * u, QFont::DemiBold));
            p.drawText(QRectF(r.center().x() - 8 * u, r.bottom() + 0.9 * u, 16 * u, 2 * u),
                       Qt::AlignHCenter | Qt::AlignTop,
                       QCoreApplication::translate("Douswitch", icon.label));
        }
    }

    // Status: clock and controller
    const double right = width() - Gutter * u;
    const double cy = avatar_rect.center().y();
    const QRectF pad_rect(right - 2.2 * u, cy - 1.1 * u, 2.2 * u, 2.2 * u);
    IconController(p, pad_rect, pad.IsConnected() ? TextColor : TextDim);
    p.setPen(TextColor);
    p.setFont(Font(2.6 * u, QFont::Bold));
    p.drawText(QRectF(pad_rect.left() - 1.4 * u - 12 * u, cy - 2 * u, 12 * u, 4 * u),
               Qt::AlignRight | Qt::AlignVCenter,
               QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")));
}

void Home::PaintInfoCard(QPainter& p) {
    if (games.isEmpty() || game_index >= games.size()) {
        return;
    }
    const double u = U();
    const auto& game = games[game_index];
    const double w = 27 * u;
    const double pad_x = 1.7 * u;
    const double x = width() - Gutter * u - w;
    const double y = 9.5 * u;

    QStringList lines;
    if (!game.version.isEmpty()) {
        lines << game.version;
    }
    if (!game.add_ons.isEmpty()) {
        lines << game.add_ons;
    }
    const double title_h = 2.3 * u;
    const double line_h = 1.15 * 1.6 * u;
    const double h = 1.5 * u * 2 + title_h + line_h * (lines.size() + 1);

    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    p.drawRoundedRect(QRectF(x, y + 0.6 * u, w, h), u, u);
    p.setBrush(Surface);
    p.drawRoundedRect(QRectF(x, y, w, h), u, u);

    double ty = y + 1.5 * u;
    p.setPen(TextColor);
    QFont title_font = Font(1.5 * u, QFont::Bold);
    p.setFont(title_font);
    p.drawText(QRectF(x + pad_x, ty, w - 2 * pad_x, title_h), Qt::AlignLeft | Qt::AlignTop,
               QFontMetrics(title_font).elidedText(game.title, Qt::ElideRight,
                                                   static_cast<int>(w - 2 * pad_x)));
    ty += title_h;
    const QFont line_font = Font(1.15 * u);
    p.setFont(line_font);
    for (const auto& line : lines) {
        p.drawText(QRectF(x + pad_x, ty, w - 2 * pad_x, line_h), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(line_font).elidedText(line, Qt::ElideRight,
                                                      static_cast<int>(w - 2 * pad_x)));
        ty += line_h;
    }
    if (game.play_time > 0) {
        p.setPen(Accent);
        p.drawText(QRectF(x + pad_x, ty, w - 2 * pad_x, line_h), Qt::AlignLeft | Qt::AlignVCenter,
                   FormatPlayTime(game.play_time));
    } else {
        p.setPen(TextDim);
        p.drawText(QRectF(x + pad_x, ty, w - 2 * pad_x, line_h), Qt::AlignLeft | Qt::AlignVCenter,
                   tr("Jamais joué"));
    }
    p.restore();
}

void Home::PaintShelf(QPainter& p) {
    const double u = U();
    const double bottom = height() - (FooterH + 1.0 + 0.8) * u;

    if (games.isEmpty()) {
        const QRectF box(Gutter * u, bottom - TileL * u, width() - 2 * Gutter * u, TileL * u);
        p.save();
        p.setPen(QPen(QColor(255, 255, 255, 36), 0.15 * u, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, TileRadius * u, TileRadius * u);
        p.setPen(TextDim);
        p.setFont(Font(1.6 * u, QFont::DemiBold));
        p.drawText(box.adjusted(0, 0, 0, -2 * u), Qt::AlignCenter, tr("Aucun jeu pour l'instant"));
        p.setFont(Font(1.2 * u));
        p.drawText(box.adjusted(0, 3 * u, 0, 0), Qt::AlignCenter,
                   tr("Choisis « Ajouter des jeux » (icône verte en haut) pour indiquer ton "
                      "dossier de jeux."));
        p.restore();
        return;
    }

    // Title of the selected game, right of its tile, above the small ones
    p.setPen(TextColor);
    const QFont title_font = Font(2.3 * u, QFont::DemiBold);
    p.setFont(title_font);
    const double title_x = (Gutter + TileL + TileGap + 0.4) * u;
    const QRectF title_rect(title_x, bottom - TileL * u, width() - title_x - Gutter * u,
                            (TileL - TileS) * u);
    p.drawText(title_rect, Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(title_font).elidedText(games[game_index].title, Qt::ElideRight,
                                                   static_cast<int>(title_rect.width())));

    double x = Gutter * u - shelf_offset * (TileS + TileGap) * u;
    for (int i = 0; i < games.size(); ++i) {
        const double size = (TileS + (TileL - TileS) * tile_grow.value(i)) * u;
        const QRectF r(x, bottom - size, size, size);
        x += size + TileGap * u;
        if (r.right() < -u || r.left() > width() + u) {
            continue;
        }
        const double radius = TileRadius * u;
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 90));
        p.drawRoundedRect(r.translated(0, 0.5 * u), radius, radius);
        const auto& game = games[i];
        const QPixmap& art = TileArt(game);
        if (!art.isNull()) {
            // Already rounded, at the size of a large tile in device pixels
            p.drawPixmap(r, art, QRectF(art.rect()));
        } else {
            p.setBrush(TileBg);
            p.drawRoundedRect(r, radius, radius);
            p.setPen(TextColor);
            p.setFont(Font(1.4 * u, QFont::Bold));
            p.drawText(r.adjusted(u, u, -u, -u), Qt::AlignCenter | Qt::TextWordWrap, game.title);
        }
        p.restore();
        if (i == game_index && zone == Zone::Games && pages.isEmpty()) {
            PaintRing(p, r, radius);
        }
    }
}

void Home::PaintFooter(QPainter& p, const QVector<Hint>& hints) {
    const double u = U();
    const double top = height() - FooterH * u;
    const double left = 1.6 * u;
    const double right = width() - 1.6 * u;
    p.fillRect(QRectF(left, top, right - left, 0.14 * u), Line);

    const double cy = top + FooterH * u / 2;
    IconController(p, QRectF(left + 1.6 * u, cy - 1.6 * u, 3.2 * u, 3.2 * u), TextColor);
    if (pages.isEmpty()) {
        p.setPen(TextDim);
        p.setFont(Font(1.1 * u));
        p.drawText(QRectF(left + 5.6 * u, cy - u, 40 * u, 2 * u), Qt::AlignLeft | Qt::AlignVCenter,
                   tr("En jeu : L + Plus + Moins pour revenir ici"));
    }

    hint_rects.clear();
    const QFont label_font = Font(1.4 * u);
    const QFont glyph_font = Font(1.05 * u, QFont::ExtraBold);
    const QFontMetricsF fm{label_font};
    double x = right - 1.6 * u;
    for (int i = hints.size() - 1; i >= 0; --i) {
        const auto& hint = hints[i];
        const double label_w = fm.horizontalAdvance(hint.label);
        const double glyph = 1.9 * u;
        const double total = glyph + 0.6 * u + label_w;
        const double hx = x - total;
        const QRectF glyph_rect(hx, cy - glyph / 2, glyph, glyph);
        p.setPen(Qt::NoPen);
        p.setBrush(TextColor);
        p.drawEllipse(glyph_rect);
        p.setPen(Bg);
        p.setFont(glyph_font);
        p.drawText(glyph_rect, Qt::AlignCenter, hint.glyph);
        p.setPen(TextColor);
        p.setFont(label_font);
        p.drawText(QRectF(hx + glyph + 0.6 * u, cy - u, label_w + u, 2 * u),
                   Qt::AlignLeft | Qt::AlignVCenter, hint.label);
        hint_rects.push_back({QRectF(hx - 0.6 * u, cy - 1.4 * u, total + 1.2 * u, 2.8 * u),
                              hint.button});
        x = hx - 2.6 * u;
    }
}

int Home::PageVisibleRows() const {
    const double u = U();
    const double list_top = 10.5 * u;
    const double list_bottom = height() - (FooterH + 1.5) * u;
    return std::max(1, static_cast<int>((list_bottom - list_top) / (4.6 * u)));
}

QRectF Home::PageRowRect(const Page& page, int row) const {
    const double u = U();
    const double list_top = 10.5 * u;
    const double w = std::min(64 * u, width() - 2 * Gutter * u - (page.hero.isNull() ? 0 : 22 * u));
    const double y = list_top + (row - page.scroll) * 4.6 * u;
    return QRectF(Gutter * u, y, w, 4.2 * u);
}

void Home::PaintPage(QPainter& p, Page& page) {
    const double u = U();
    p.fillRect(rect(), QColor(20, 20, 22, 215));

    // Title and subtitle
    p.setPen(TextColor);
    const QFont title_font = Font(2.6 * u, QFont::Bold);
    p.setFont(title_font);
    const double title_w = width() - 2 * Gutter * u - (page.hero.isNull() ? 0 : 22 * u);
    p.drawText(QRectF(Gutter * u, 2.6 * u, title_w, 3.6 * u), Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(title_font).elidedText(page.title, Qt::ElideRight,
                                                   static_cast<int>(title_w)));
    if (!page.subtitle.isEmpty()) {
        p.setPen(TextDim);
        p.setFont(Font(1.4 * u));
        p.drawText(QRectF(Gutter * u, 6.2 * u, title_w, 2 * u), Qt::AlignLeft | Qt::AlignVCenter,
                   page.subtitle);
    }
    p.fillRect(QRectF(Gutter * u, 9 * u, std::min(64 * u, title_w), 0.1 * u),
               QColor(255, 255, 255, 36));

    // Game art on the right
    if (!page.hero.isNull()) {
        const double side = 18 * u;
        const QRectF hero(width() - Gutter * u - side, 10.5 * u, side, side);
        const QPainterPath path = Rounded(hero, TileRadius * u);
        p.save();
        p.setClipPath(path);
        p.drawPixmap(hero.toRect(), page.hero);
        p.restore();
    }

    // Rows
    const int first = static_cast<int>(page.scroll);
    const int last = std::min(static_cast<int>(page.entries.size()), first + PageVisibleRows());
    for (int i = first; i < last; ++i) {
        const auto& entry = page.entries[i];
        const QRectF r = PageRowRect(page, i);
        const bool focused = i == page.index;
        const bool enabled = !entry.enabled || entry.enabled();
        if (focused) {
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(Surface);
            p.drawRoundedRect(r, 0.6 * u, 0.6 * u);
            p.restore();
            PaintRing(p, r, 0.6 * u);
        }
        double tx = r.left() + 1.4 * u;
        if (!entry.icon.isNull()) {
            const double side = 3 * u;
            const QRectF icon_rect(tx, r.center().y() - side / 2, side, side);
            QPainterPath clip;
            clip.addRoundedRect(icon_rect, 0.5 * u, 0.5 * u);
            p.save();
            p.setClipPath(clip);
            p.drawPixmap(icon_rect.toRect(), entry.icon);
            p.restore();
            tx += side + 1.2 * u;
        }
        // Right part: on/off switch, submenu arrow or detail
        double right_w = 0;
        if (entry.checked) {
            const bool on = entry.checked();
            const QRectF sw(r.right() - 1.4 * u - 3.6 * u, r.center().y() - 0.95 * u, 3.6 * u,
                            1.9 * u);
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(on ? Accent : QColor(255, 255, 255, 50));
            p.drawRoundedRect(sw, sw.height() / 2, sw.height() / 2);
            p.setBrush(Qt::white);
            const double knob = sw.height() - 0.4 * u;
            p.drawEllipse(QRectF(on ? sw.right() - 0.2 * u - knob : sw.left() + 0.2 * u,
                                 sw.top() + 0.2 * u, knob, knob));
            p.restore();
            right_w = 5.4 * u;
        } else if (entry.submenu) {
            p.setPen(TextDim);
            p.setFont(Font(2 * u, QFont::DemiBold));
            p.drawText(QRectF(r.right() - 3.4 * u, r.top(), 2 * u, r.height()), Qt::AlignCenter,
                       QStringLiteral("›"));
            right_w = 3.6 * u;
        }
        if (!entry.detail.isEmpty()) {
            p.setPen(focused ? Accent : TextDim);
            p.setFont(Font(1.25 * u));
            const double detail_w = QFontMetricsF(p.font()).horizontalAdvance(entry.detail);
            const double right = r.right() - std::max(right_w, 1.4 * u);
            p.drawText(QRectF(right - detail_w - 0.4 * u, r.top(), detail_w + 0.4 * u, r.height()),
                       Qt::AlignRight | Qt::AlignVCenter, entry.detail);
            right_w = std::max(right_w, 1.4 * u) + detail_w + 1.4 * u;
        }
        QColor label_color = TextColor;
        if (!enabled) {
            label_color.setAlpha(100);
        }
        p.setPen(label_color);
        const QFont label_font = Font(1.6 * u, focused ? QFont::DemiBold : QFont::Normal);
        p.setFont(label_font);
        const double label_w = r.right() - tx - right_w - u;
        p.drawText(QRectF(tx, r.top(), label_w, r.height()), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(label_font).elidedText(entry.label, Qt::ElideRight,
                                                       static_cast<int>(label_w)));
    }

    // Scroll indicator
    const int visible = PageVisibleRows();
    if (page.entries.size() > visible) {
        const QRectF track(PageRowRect(page, first).right() + 0.8 * u, 10.5 * u, 0.3 * u,
                           visible * 4.6 * u - 0.4 * u);
        p.fillRect(track, QColor(255, 255, 255, 30));
        const double h = track.height() * visible / page.entries.size();
        const double y = track.top() + (track.height() - h) * page.scroll /
                                           std::max(1, static_cast<int>(page.entries.size()) - visible);
        p.fillRect(QRectF(track.left(), y, track.width(), h), QColor(255, 255, 255, 120));
    }
}

void Home::paintEvent(QPaintEvent*) {
    ring_dirty = QRect{};
    QPainter p{this};
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::TextAntialiasing);

    PaintBackground(p);
    if (!pages.isEmpty()) {
        PaintPage(p, pages.back());
    } else {
        PaintTopBar(p);
        PaintInfoCard(p);
        PaintShelf(p);
    }
    PaintFooter(p, CurrentHints());
    if (capturing) {
        PaintCapture(p);
    } else if (!busy_text.isEmpty()) {
        PaintBusy(p);
    }
    PaintToast(p);
}

void Home::PaintBusy(QPainter& p) {
    const double u = U();
    p.fillRect(rect(), QColor(8, 8, 10, 170));
    const QRectF box(width() / 2.0 - 20 * u, height() / 2.0 - 5 * u, 40 * u, 10 * u);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x2c, 0x2c, 0x31));
    p.drawRoundedRect(box, u, u);
    // A turning arc
    const double angle = std::fmod(clock.elapsed() / 2.5, 360.0);
    const QRectF arc(box.left() + 3 * u, box.center().y() - 1.6 * u, 3.2 * u, 3.2 * u);
    p.setPen(QPen(Accent, 0.45 * u, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawArc(arc, static_cast<int>(-angle * 16), 270 * 16);
    p.setPen(TextColor);
    p.setFont(Font(1.6 * u, QFont::DemiBold));
    p.drawText(box.adjusted(8.5 * u, 0, -2 * u, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap,
               busy_text);
}

void Home::PaintToast(QPainter& p) {
    if (toast_text.isEmpty() || !toast_clock.isValid()) {
        return;
    }
    const qint64 age = toast_clock.elapsed();
    constexpr qint64 Duration = 3800;
    if (age > Duration) {
        toast_text.clear();
        return;
    }
    const double u = U();
    const double fade = std::min({1.0, age / 150.0, (Duration - age) / 300.0});
    p.save();
    p.setOpacity(fade);
    p.setFont(Font(1.45 * u, QFont::DemiBold));
    const double text_w = QFontMetricsF(p.font()).horizontalAdvance(toast_text);
    const double w = std::min(width() - 8 * u, text_w + 7 * u);
    const QRectF box(width() / 2.0 - w / 2, height() - 12.5 * u, w, 4.6 * u);
    p.setPen(Qt::NoPen);
    p.setBrush(toast_error ? QColor(0x7f, 0x1d, 0x1d) : QColor(0x1f, 0x3a, 0x3f));
    p.drawRoundedRect(box, box.height() / 2, box.height() / 2);
    p.setBrush(toast_error ? QColor(0xff, 0x6b, 0x6b) : Accent);
    p.drawEllipse(QPointF(box.left() + 2.3 * u, box.center().y()), 0.6 * u, 0.6 * u);
    p.setPen(TextColor);
    p.drawText(box.adjusted(3.8 * u, 0, -1.8 * u, 0), Qt::AlignVCenter | Qt::AlignLeft, toast_text);
    p.restore();
}

void Home::PaintCapture(QPainter& p) {
    const double u = U();
    p.fillRect(rect(), QColor(8, 8, 10, 190));
    const QRectF box(width() / 2.0 - 22 * u, height() / 2.0 - 7 * u, 44 * u, 14 * u);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x2c, 0x2c, 0x31));
    p.drawRoundedRect(box, u, u);
    PaintRing(p, box, u);
    p.setPen(TextColor);
    p.setFont(Font(1.8 * u, QFont::DemiBold));
    p.drawText(box.adjusted(2 * u, 1.5 * u, -2 * u, -7 * u), Qt::AlignCenter | Qt::TextWordWrap,
               capture_prompt);
    const int left = std::max(0, static_cast<int>((5350 - capture_clock.elapsed()) / 1000));
    p.setPen(TextDim);
    p.setFont(Font(1.3 * u));
    p.drawText(box.adjusted(2 * u, 7.5 * u, -2 * u, -1.5 * u), Qt::AlignCenter,
               tr("Annulé automatiquement dans %1 s").arg(left));
}

} // namespace Douswitch
