// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

// The parts of MainWindow that belong to the Douswitch console interface

#include <algorithm>
#include <functional>

#include <QApplication>
#include <QDirIterator>
#include <QFileDialog>
#include <QLocale>
#include <QMenu>
#include <QSet>
#include <QTimer>
#include <QStatusBar>

#include "core/core.h"
#include "core/play_time_manager.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/game_list_p.h"
#include "qt_common/game_list/model.h"
#include "qt_common/qt_common.h"
#include "ui_main.h"
#include "yuzu/douswitch/controllers.h"
#include "yuzu/douswitch/dialog_nav.h"
#include "yuzu/douswitch/home.h"
#include "yuzu/douswitch/ludusavi.h"
#include "yuzu/douswitch/pad.h"
#include "yuzu/douswitch/saves.h"
#include "yuzu/douswitch/updater.h"
#include "yuzu/game/game_list.h"
#include "yuzu/loading_screen.h"
#include "yuzu/main_window.h"

using Douswitch::GameEntry;
using Douswitch::MenuEntry;

namespace {

MenuEntry Action(const QString& label, std::function<void()> activate) {
    MenuEntry entry;
    entry.label = label;
    entry.activate = std::move(activate);
    return entry;
}

MenuEntry FromAction(QAction* action, const QString& label = {}) {
    MenuEntry entry;
    entry.label = label.isEmpty() ? Douswitch::CleanMenuText(action->text()) : label;
    QPointer<QAction> ptr{action};
    entry.activate = [ptr] {
        if (ptr) {
            ptr->trigger();
        }
    };
    entry.enabled = [ptr] { return ptr && ptr->isEnabled(); };
    if (action->isCheckable()) {
        entry.checked = [ptr] { return ptr && ptr->isChecked(); };
    }
    return entry;
}

MenuEntry Submenu(const QString& label, std::function<QVector<MenuEntry>()> builder) {
    MenuEntry entry;
    entry.label = label;
    entry.submenu = std::move(builder);
    return entry;
}

/// The notes of a release (Markdown), as lines of a page
QVector<MenuEntry> NotesEntries(const QString& markdown) {
    QVector<MenuEntry> entries;
    for (QString line : markdown.split(QLatin1Char('\n'))) {
        line = line.trimmed();
        line.remove(QStringLiteral("**"));
        line.remove(QLatin1Char('`'));
        while (line.startsWith(QLatin1Char('#'))) {
            line.remove(0, 1);
        }
        if (line.startsWith(QStringLiteral("- ")) || line.startsWith(QStringLiteral("* "))) {
            line = QStringLiteral("•  ") + line.mid(2);
        }
        line = line.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        // One row per piece of about 90 characters, cut between words
        while (!line.isEmpty()) {
            QString piece = line;
            if (piece.size() > 90) {
                const int cut = piece.lastIndexOf(QLatin1Char(' '), 90);
                piece = piece.left(cut > 30 ? cut : 90);
            }
            line = line.mid(piece.size()).trimmed();
            MenuEntry entry;
            entry.label = piece;
            entries << entry;
            if (!line.isEmpty()) {
                line = QStringLiteral("    ") + line;
            }
        }
    }
    return entries;
}

} // namespace

void MainWindow::SetupDouswitch() {
    douswitch_pad = new Douswitch::Pad(QtCommon::system->HIDCore(), this);
    douswitch_nav = new Douswitch::DialogNav(this);
    douswitch_home = new Douswitch::Home(QtCommon::system->GetProfileManager(), *douswitch_pad,
                                         *input_subsystem, this);
    douswitch_ludusavi = new Douswitch::Ludusavi(this);
    douswitch_updater = new Douswitch::Updater(this);
    douswitch_home->hide();
    ui->horizontalLayout->addWidget(douswitch_home);

    connect(douswitch_pad, &Douswitch::Pad::Pressed, this, &MainWindow::OnDouswitchButton);

    for (QObject* watched : std::initializer_list<QObject*>{
             game_list, game_list_placeholder, ui->menubar, statusBar(), loading_screen}) {
        watched->installEventFilter(this);
    }

    // The games: those of the game list, the most recently played first
    auto* model = game_list->GetModel();
    const auto reload = [this] { douswitch_home->ScheduleReload(); };
    connect(model, &QAbstractItemModel::rowsInserted, this, reload);
    connect(model, &QAbstractItemModel::rowsRemoved, this, reload);
    connect(model, &QAbstractItemModel::modelReset, this, reload);
    connect(model, &QAbstractItemModel::layoutChanged, this, reload);
    connect(game_list, &GameList::PopulatingCompleted, this, reload);

    auto& cb = douswitch_home->callbacks;
    cb.load_games = [this] {
        QVector<GameEntry> games;
        QSet<QString> seen;
        auto* m = game_list->GetModel();
        std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& parent) {
            for (int row = 0; row < m->rowCount(parent); ++row) {
                const QModelIndex index = m->index(row, 0, parent);
                const auto type = index.data(GameListItem::TypeRole).value<GameListItemType>();
                if (type != GameListItemType::Game) {
                    if (m->hasChildren(index)) {
                        walk(index);
                    }
                    continue;
                }
                GameEntry game;
                game.path = index.data(GameListItemPath::FullPathRole).toString();
                if (game.path.isEmpty() || seen.contains(game.path)) {
                    continue;
                }
                seen.insert(game.path);
                game.title = index.data(GameListItemPath::TitleRole).toString();
                if (game.title.isEmpty()) {
                    game.title = QFileInfo(game.path).completeBaseName();
                }
                game.program_id = index.data(GameListItemPath::ProgramIdRole).toULongLong();
                game.file_type = index.data(GameListItemPath::FileTypeRole).toString();
                game.icon = index.data(GameListItemPath::FullIconRole).value<QPixmap>();
                if (game.icon.isNull()) {
                    game.icon = index.data(Qt::DecorationRole).value<QPixmap>();
                }
                const QStringList tooltip =
                    index.data(Qt::ToolTipRole).toString().split(QLatin1Char('\n'));
                if (tooltip.size() > 1) {
                    game.version = tooltip[1];
                }
                game.add_ons = m->index(row, GameListModel::COLUMN_ADD_ONS, parent)
                                   .data(Qt::DisplayRole)
                                   .toString()
                                   .replace(QLatin1Char('\n'), QStringLiteral(", "));
                game.play_time = play_time_manager->GetPlayTime(game.program_id);
                games.push_back(std::move(game));
            }
        };
        walk({});

        const QStringList& recent = UISettings::values.recent_files;
        const auto rank = [&](const GameEntry& g) {
            const auto i = recent.indexOf(g.path);
            return i < 0 ? recent.size() : i;
        };
        std::stable_sort(games.begin(), games.end(), [&](const GameEntry& a, const GameEntry& b) {
            const auto ra = rank(a);
            const auto rb = rank(b);
            if (ra != rb) {
                return ra < rb;
            }
            return a.title.localeAwareCompare(b.title) < 0;
        });
        Douswitch::UpdateLudusaviManifest(*douswitch_ludusavi, games);
        return games;
    };

    cb.launch = [this](const GameEntry& game) {
        douswitch_running_title = game.title;
        douswitch_running_id = game.program_id;
        BootGameFromList(game.path, StartGameType::Normal);
    };

    cb.game_menu = [this](const GameEntry& game,
                          std::shared_ptr<QMenu>& keep) -> QVector<MenuEntry> {
        // Without the developer mode, a game only starts
        if (!Douswitch::Home::DevMode()) {
            return {};
        }
        // The same actions as the right click on a game of the list
        keep = std::shared_ptr<QMenu>(new QMenu, [](QMenu* menu) { menu->deleteLater(); });
        game_list->FillGameMenu(*keep, game.program_id, game.path.toStdString());
        return Douswitch::EntriesFromMenu(keep.get());
    };

    cb.add_games_menu = [this] {
        QVector<MenuEntry> entries;
        entries << Action(tr("Ajouter un dossier de jeux"), [this] { OnGameListAddDirectory(); });
        entries << FromAction(ui->action_Load_File, tr("Ouvrir un fichier de jeu"));
        entries << FromAction(ui->action_Load_Folder, tr("Ouvrir un dossier de jeu extrait"));
        entries << FromAction(ui->action_Install_File_NAND,
                              tr("Installer des fichiers (mises à jour, DLC)"));
        entries << Submenu(Douswitch::CleanMenuText(ui->menuInstall_Firmware->title()),
                           [this] { return Douswitch::EntriesFromMenu(ui->menuInstall_Firmware); });
        entries << FromAction(ui->action_Install_Keys);
        entries << Action(tr("Actualiser la liste des jeux"), [this] { OnGameListRefresh(); });
        return entries;
    };

    cb.multiplayer_menu = [this] { return Douswitch::EntriesFromMenu(ui->menu_Multiplayer); };

    cb.all_menus = [this] {
        QVector<MenuEntry> entries;
        for (QAction* action : ui->menubar->actions()) {
            QMenu* menu = action->menu();
            if (!menu || !action->isVisible()) {
                continue;
            }
            QPointer<QMenu> ptr{menu};
            entries << Submenu(Douswitch::CleanMenuText(action->text()),
                               [ptr] { return Douswitch::EntriesFromMenu(ptr.data()); });
        }
        return entries;
    };

    cb.power_menu = [this] {
        QVector<MenuEntry> entries;
        if (Douswitch::Home::DevMode()) {
            MenuEntry classic = Action(tr("Interface classique (fenêtre avec menus)"),
                                       [this] { SetConsoleMode(false); });
            classic.closes_menus = true;
            entries << classic;
        }
        entries << Action(tr("Quitter Douswitch"), [this] { close(); });
        return entries;
    };

    cb.controllers_menu = [this] {
        return Douswitch::ControllersMenu(*douswitch_home, QtCommon::system->HIDCore(),
                                          *input_subsystem, [this] { OnSaveConfig(); });
    };

    const auto saves_context = [this] {
        Douswitch::SavesContext context;
        context.home = douswitch_home;
        context.ludusavi = douswitch_ludusavi;
        context.save_config = [this] { OnSaveConfig(); };
        context.pick_executable = [this] {
            return QFileDialog::getOpenFileName(this, tr("Emplacement de ludusavi.exe"),
                                                QDir::homePath(),
                                                tr("Ludusavi (ludusavi.exe);;Programmes (*.exe)"));
        };
        return context;
    };
    cb.saves_menu = [saves_context] { return Douswitch::SavesMenu(saves_context()); };
    cb.game_saves_menu = [saves_context](const GameEntry& game) {
        return Douswitch::GameSavesMenu(saves_context(), game);
    };

    const auto about_menu = [this] {
        QVector<MenuEntry> entries;
        MenuEntry version;
        version.label = tr("Douswitch %1").arg(QString::fromLatin1(Douswitch::AppVersion));
        version.detail = Douswitch::Updater::IsBetaBuild() ? tr("Version bêta")
                                                           : tr("Version publique");
        entries << version;

        if (const auto& release = douswitch_updater->Available()) {
            MenuEntry install;
            install.label = tr("Installer Douswitch %1").arg(release->version);
            install.detail = tr("%1 Mo").arg(release->asset_size / (1024.0 * 1024.0), 0, 'f', 0);
            const auto notes = release->notes;
            install.submenu = [this, notes] {
                QVector<MenuEntry> page;
                page << Action(tr("Installer maintenant (Douswitch redémarrera)"),
                               [this] { DouswitchInstallUpdate(); });
                MenuEntry later;
                later.label = tr("Plus tard");
                later.activate = [] {};
                later.pops_page = true;
                page << later;
                page += NotesEntries(notes);
                return page;
            };
            entries << install;
        }

        entries << Action(tr("Rechercher une mise à jour"), [this] { DouswitchCheckUpdate(false); });

        entries << Submenu(tr("Canal de mises à jour"), [this] {
            QVector<MenuEntry> channels;
            const auto add = [&](const QString& label, const QString& detail, bool beta) {
                MenuEntry entry;
                entry.label = label;
                entry.detail = Douswitch::Updater::BetaChannel() == beta ? tr("Actuel") : detail;
                entry.activate = [this, beta] {
                    UISettings::values.douswitch_update_beta = beta;
                    OnSaveConfig();
                    DouswitchCheckUpdate(false);
                };
                entry.pops_page = true;
                channels << entry;
            };
            add(tr("Publique"), tr("Les versions terminées"), false);
            add(tr("Bêta"), tr("Les nouveautés en avance, parfois moins stables"), true);
            return channels;
        });
        entries.back().detail =
            Douswitch::Updater::BetaChannel() ? tr("Bêta") : tr("Publique");

        MenuEntry automatic;
        automatic.label = tr("Rechercher au démarrage");
        automatic.checked = [] { return UISettings::values.douswitch_update_auto.GetValue(); };
        automatic.activate = [this] {
            UISettings::values.douswitch_update_auto =
                !UISettings::values.douswitch_update_auto.GetValue();
            OnSaveConfig();
        };
        entries << automatic;

        MenuEntry about;
        about.label = tr("Basé sur l'émulateur Eden");
        about.detail = tr("Licence GPLv3 · github.com/Doulvis/douswitch_emulator");
        entries << about;
        return entries;
    };

    cb.settings_menu = [this, about_menu] {
        QVector<MenuEntry> entries;
        const auto toggle = [this](const QString& label, Settings::Setting<bool>& setting,
                                   std::function<void()> after = {}) {
            MenuEntry entry;
            entry.label = label;
            entry.checked = [&setting] { return setting.GetValue(); };
            entry.activate = [this, &setting, after] {
                setting = !setting.GetValue();
                if (after) {
                    after();
                }
                OnSaveConfig();
            };
            return entry;
        };

        entries << Submenu(tr("Jeux"), [this] {
            QVector<MenuEntry> games;
            games << Action(tr("Ajouter un dossier de jeux"), [this] { OnGameListAddDirectory(); });
            games << Action(tr("Actualiser la liste des jeux"), [this] { OnGameListRefresh(); });
            games << FromAction(ui->action_Install_File_NAND,
                                tr("Installer des mises à jour ou des DLC"));
            return games;
        });
        MenuEntry profiles = Action(tr("Changer de profil"), [this] {
            douswitch_home->OpenProfiles();
        });
        entries << profiles;

        entries << Submenu(tr("Langue"), [this] {
            QVector<MenuEntry> languages;
            const auto add = [&](const QString& label, const QString& locale) {
                MenuEntry entry;
                entry.label = label;
                if (QString::fromStdString(UISettings::values.language.GetValue()) == locale) {
                    entry.detail = tr("Actuelle");
                }
                entry.activate = [this, locale] {
                    OnLanguageChanged(locale);
                    OnSaveConfig();
                };
                entry.pops_page = true;
                languages << entry;
            };
            add(tr("Langue du système"), QString{});
            add(QStringLiteral("English"), QStringLiteral("en"));
            QDirIterator it(QStringLiteral(":/languages"), QDirIterator::NoIteratorFlags);
            while (it.hasNext()) {
                QString locale = it.next();
                locale.truncate(locale.lastIndexOf(QLatin1Char{'.'}));
                locale.remove(0, locale.lastIndexOf(QLatin1Char{'/'}) + 1);
                const QLocale l(locale);
                QString name = l.nativeLanguageName();
                if (!name.isEmpty()) {
                    name[0] = name[0].toUpper();
                }
                add(QStringLiteral("%1 (%2)").arg(name, l.nativeTerritoryName()), locale);
            }
            return languages;
        });

        MenuEntry about = Submenu(tr("À propos et mises à jour"), about_menu);
        if (const auto& release = douswitch_updater->Available()) {
            about.detail = tr("Douswitch %1 disponible").arg(release->version);
        }
        entries << about;

        entries << toggle(tr("Plein écran"), UISettings::values.douswitch_fullscreen,
                          [this] { ApplyConsoleFullscreen(); });
        entries << toggle(tr("Sons de l'interface"), UISettings::values.douswitch_sounds);

        MenuEntry dev = toggle(tr("Mode développeur"), UISettings::values.douswitch_dev_mode,
                               [this] { douswitch_home->update(); });
        dev.detail = tr("Débloque les paramètres avancés et tous les menus");
        entries << dev;

        if (Douswitch::Home::DevMode()) {
            entries << Action(tr("Paramètres avancés"), [this] { OnConfigure(); });
            entries << Action(tr("Contrôles avancés"), [this] {
                open_player_tab = 0;
                OnConfigure();
            });
        }
        return entries;
    };
    cb.save_config = [this] { OnSaveConfig(); };

    // As JellyMax: a look for a new version shortly after the start
    QTimer::singleShot(5000, this, [this] {
        if (UISettings::values.douswitch_update_auto.GetValue()) {
            DouswitchCheckUpdate(true);
        }
    });

    // Switch from the classic interface
    action_console_mode = new QAction(tr("Interface console Douswitch"), this);
    action_console_mode->setCheckable(true);
    connect(action_console_mode, &QAction::triggered, this,
            [this](bool checked) { SetConsoleMode(checked); });
    ui->menu_View->insertAction(ui->menu_View->actions().value(0), action_console_mode);
    ui->menu_View->insertSeparator(ui->menu_View->actions().value(1));
}

void MainWindow::SetConsoleMode(bool on) {
    if (!douswitch_home) {
        return;
    }
    const bool was_on = douswitch_home->isVisible() || ui->menubar->isHidden();
    UISettings::values.douswitch_console = on;
    action_console_mode->setChecked(on);

    if (on) {
        if (!isFullScreen()) {
            console_was_maximized = isMaximized();
        }
        douswitch_home->ResetToHome();
    } else {
        douswitch_home->hide();
        ui->menubar->show();
        statusBar()->setVisible(ui->action_Show_Status_Bar->isChecked());
        if (!emulation_running) {
            if (game_list->IsEmpty()) {
                game_list_placeholder->show();
            } else {
                game_list->show();
            }
        }
    }
    ApplyConsoleFullscreen();
    ApplyConsoleVisibility();
    if (on != was_on) {
        OnSaveConfig();
    }
}

void MainWindow::ApplyConsoleFullscreen() {
    if (emulation_running) {
        return;
    }
    const bool want = UISettings::values.douswitch_console.GetValue() &&
                      UISettings::values.douswitch_fullscreen.GetValue();
    if (want && !isFullScreen()) {
        if (!isMaximized()) {
            console_was_maximized = false;
        }
        showFullScreen();
    } else if (!want && isFullScreen()) {
        if (console_was_maximized) {
            showMaximized();
        } else {
            showNormal();
        }
    }
}

void MainWindow::ApplyConsoleVisibility() {
    if (!douswitch_home) {
        return;
    }
    const bool console = UISettings::values.douswitch_console.GetValue();
    douswitch_nav->SetEnabled(console);
    // Qt's own file dialogs can be driven with the controller, the native ones cannot
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, console);
    if (!console) {
        douswitch_home->hide();
        return;
    }

    ui->menubar->hide();
    statusBar()->hide();
    const bool in_game = emulation_running || loading_screen->isVisible();
    if (in_game) {
        douswitch_home->hide();
        return;
    }
    game_list->hide();
    game_list_placeholder->hide();
    if (!douswitch_home->isVisible()) {
        douswitch_home->show();
        ApplyConsoleFullscreen();
    }
    if (isActiveWindow() && !QApplication::activeModalWidget()) {
        douswitch_home->setFocus();
    }
}

void MainWindow::OnDouswitchButton(Douswitch::Button button) {
    if (!douswitch_home || !UISettings::values.douswitch_console.GetValue() ||
        emulation_running) {
        return;
    }
    if (douswitch_nav->HandleButton(button)) {
        return;
    }
    if (douswitch_home->isVisible() && isActiveWindow()) {
        douswitch_home->HandleButton(button);
    }
}

void MainWindow::OnDouswitchEmulationStopped() {
    const Douswitch::Ludusavi::Game game{douswitch_running_title, douswitch_running_id};
    douswitch_running_title.clear();
    douswitch_running_id = 0;
    if (!douswitch_ludusavi || game.program_id == 0 ||
        !UISettings::values.douswitch_ludusavi.GetValue() ||
        !UISettings::values.douswitch_ludusavi_auto.GetValue() || !douswitch_ludusavi->Found()) {
        return;
    }
    douswitch_home->Notify(tr("Copie de la sauvegarde de %1 avec Ludusavi…").arg(game.title));
    douswitch_ludusavi->BackUp({douswitch_ludusavi->NameFor(game)},
                               [this, title = game.title](bool ok, const QString& message) {
                                   douswitch_home->Notify(
                                       ok ? tr("%1 : %2").arg(title, message) : message, !ok);
                               });
}

void MainWindow::DouswitchCheckUpdate(bool quiet) {
    if (!quiet) {
        douswitch_home->SetBusy(tr("Recherche d'une mise à jour…"));
    }
    douswitch_updater->Check([this, quiet](bool ok, std::optional<Douswitch::Updater::Release> release,
                                           QString error) {
        douswitch_home->SetBusy({});
        douswitch_home->SetSettingsBadge(release.has_value());
        if (release) {
            douswitch_home->Notify(
                tr("Douswitch %1 est disponible : Paramètres → À propos").arg(release->version));
        } else if (!quiet) {
            douswitch_home->Notify(ok ? tr("Douswitch est à jour") : error, !ok);
        }
        douswitch_home->RefreshPage();
    });
}

void MainWindow::DouswitchInstallUpdate() {
    const auto release = douswitch_updater->Available();
    if (!release) {
        return;
    }
    if (!Douswitch::Updater::CanInstall()) {
        douswitch_home->Notify(tr("Le dossier de Douswitch est protégé : télécharge la nouvelle "
                                  "version depuis GitHub"),
                               true);
        return;
    }
    const QString title = tr("Téléchargement de Douswitch %1…").arg(release->version);
    douswitch_home->SetBusy(title);
    douswitch_updater->Download(
        *release,
        [this, title](double progress) {
            douswitch_home->SetBusy(
                QStringLiteral("%1 %2 %").arg(title).arg(static_cast<int>(progress * 100)));
        },
        [this](bool ok, QString error) {
            if (!ok) {
                douswitch_home->SetBusy({});
                douswitch_home->Notify(error, true);
                return;
            }
            douswitch_home->SetBusy(tr("Installation… Douswitch va redémarrer"));
            if (!douswitch_updater->StartInstall(error)) {
                douswitch_home->SetBusy({});
                douswitch_home->Notify(error, true);
                return;
            }
            QTimer::singleShot(800, this, [this] { close(); });
        });
}
