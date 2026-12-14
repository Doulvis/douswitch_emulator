// SPDX-FileCopyrightText: Copyright 2026 Douswitch
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QObject>

#include "qt_common/config/uisettings.h"
#include "yuzu/douswitch/ludusavi.h"
#include "yuzu/douswitch/saves.h"

namespace Douswitch {

namespace {

QVector<Ludusavi::Game> ToLudusavi(const QVector<GameEntry>& games) {
    QVector<Ludusavi::Game> result;
    for (const GameEntry& game : games) {
        result.push_back({game.title, game.program_id});
    }
    return result;
}

bool LinkOn() {
    return UISettings::values.douswitch_ludusavi.GetValue();
}

QString DateText(const QDateTime& when) {
    return when.toLocalTime().toString(QObject::tr("dd/MM/yyyy 'à' HH:mm"));
}

void SetLink(const SavesContext& c, bool on) {
    if (on) {
        c.ludusavi->WriteManifest(ToLudusavi(c.home->Games()));
    }
    QString error;
    if (!c.ludusavi->SetRegistered(on, error)) {
        c.home->Notify(error, true);
        return;
    }
    UISettings::values.douswitch_ludusavi = on;
    if (c.save_config) {
        c.save_config();
    }
    c.home->Notify(on ? QObject::tr("Les jeux Douswitch apparaissent maintenant dans Ludusavi")
                      : QObject::tr("Douswitch est retiré de Ludusavi"));
}

void RunBackUp(const SavesContext& c, const QStringList& names) {
    c.ludusavi->WriteManifest(ToLudusavi(c.home->Games()));
    c.home->SetBusy(QObject::tr("Copie des sauvegardes avec Ludusavi…"));
    Home* home = c.home;
    c.ludusavi->BackUp(names, [home](bool ok, const QString& message) {
        home->SetBusy({});
        home->Notify(message, !ok);
        home->RefreshPage();
    });
}

void RunRestore(const SavesContext& c, const QString& name, const QString& id) {
    c.home->SetBusy(QObject::tr("Restauration avec Ludusavi…"));
    Home* home = c.home;
    c.ludusavi->Restore(name, id, [home](bool ok, const QString& message) {
        home->SetBusy({});
        home->Notify(message, !ok);
        home->RefreshPage();
    });
}

MenuEntry Info(const QString& label, const QString& detail = {}) {
    MenuEntry entry;
    entry.label = label;
    entry.detail = detail;
    return entry;
}

/// What to show while Ludusavi is missing or the link is off; empty when all is ready
QVector<MenuEntry> NotReady(const SavesContext& c) {
    QVector<MenuEntry> entries;
    if (!c.ludusavi->Found()) {
        entries << Info(QObject::tr("Ludusavi est introuvable"),
                        QObject::tr("Installe-le, puis recherche-le à nouveau"));
        MenuEntry search;
        search.label = QObject::tr("Rechercher Ludusavi à nouveau");
        search.activate = [c] {
            c.ludusavi->Locate();
            c.home->Notify(c.ludusavi->Found()
                               ? QObject::tr("Ludusavi %1 trouvé").arg(c.ludusavi->Version())
                               : QObject::tr("Ludusavi est toujours introuvable"),
                           !c.ludusavi->Found());
        };
        entries << search;
        MenuEntry pick;
        pick.label = QObject::tr("Indiquer l'emplacement de ludusavi.exe");
        pick.activate = [c] {
            const QString path = c.pick_executable ? c.pick_executable() : QString{};
            if (path.isEmpty()) {
                return;
            }
            UISettings::values.douswitch_ludusavi_path = path.toStdString();
            c.ludusavi->Locate();
            if (c.save_config) {
                c.save_config();
            }
            c.home->Notify(c.ludusavi->Found()
                               ? QObject::tr("Ludusavi %1 trouvé").arg(c.ludusavi->Version())
                               : QObject::tr("Ce fichier n'est pas Ludusavi"),
                           !c.ludusavi->Found());
        };
        entries << pick;
        return entries;
    }
    if (!LinkOn()) {
        MenuEntry link;
        link.label = QObject::tr("Activer la compatibilité Ludusavi");
        link.detail = QObject::tr("Ludusavi %1").arg(c.ludusavi->Version());
        link.activate = [c] { SetLink(c, true); };
        entries << link;
    }
    return entries;
}

/// Asks Ludusavi for the backups in the background if they may have changed: the page shows
/// what is known and fills itself in when the answer comes (it took a second, the interface
/// stayed frozen meanwhile)
void RefreshBackups(const SavesContext& c) {
    Home* home = c.home;
    c.ludusavi->RefreshBackups([home] { home->RefreshPage(); });
}

QString CountText(const QVector<Ludusavi::Backup>& backups) {
    if (backups.isEmpty()) {
        return QObject::tr("Aucune copie");
    }
    const QString when = DateText(backups.front().when);
    return backups.size() == 1 ? QObject::tr("1 copie · %1").arg(when)
                               : QObject::tr("%1 copies · dernière le %2").arg(backups.size()).arg(when);
}

} // namespace

void UpdateLudusaviManifest(Ludusavi& ludusavi, const QVector<GameEntry>& games) {
    if (LinkOn() && ludusavi.Found()) {
        ludusavi.WriteManifest(ToLudusavi(games));
    }
}

QVector<MenuEntry> GameSavesMenu(const SavesContext& c, const GameEntry& game) {
    QVector<MenuEntry> entries = NotReady(c);
    if (!entries.isEmpty()) {
        return entries;
    }
    c.ludusavi->WriteManifest(ToLudusavi(c.home->Games()));
    const QString name = c.ludusavi->NameFor({game.title, game.program_id});

    MenuEntry now;
    now.label = QObject::tr("Copier la sauvegarde maintenant");
    now.detail = QObject::tr("Avec Ludusavi");
    now.activate = [c, name] { RunBackUp(c, {name}); };
    entries << now;

    RefreshBackups(c);
    if (!c.ludusavi->BackupsKnown()) {
        entries << Info(QObject::tr("Recherche des copies…"));
        return entries;
    }
    const auto backups = c.ludusavi->KnownBackups().value(name);
    if (backups.isEmpty()) {
        entries << Info(QObject::tr("Aucune copie pour l'instant"));
        return entries;
    }
    for (int i = 0; i < backups.size(); ++i) {
        const auto& backup = backups[i];
        MenuEntry entry;
        entry.label = QObject::tr("Restaurer la copie du %1").arg(DateText(backup.when));
        QStringList detail;
        if (i == 0) {
            detail << QObject::tr("La plus récente");
        }
        if (!backup.comment.isEmpty()) {
            detail << backup.comment;
        }
        entry.detail = detail.join(QStringLiteral(" · "));
        const QString id = backup.id;
        entry.submenu = [c, name, id] {
            MenuEntry yes;
            yes.label = QObject::tr("Oui, remplacer la sauvegarde actuelle");
            yes.detail = QObject::tr("La partie actuelle sera perdue si elle n'a pas été copiée");
            yes.activate = [c, name, id] { RunRestore(c, name, id); };
            yes.pops_page = true;
            MenuEntry no;
            no.label = QObject::tr("Non, annuler");
            no.activate = [] {};
            no.pops_page = true;
            return QVector<MenuEntry>{no, yes};
        };
        entries << entry;
    }
    return entries;
}

QVector<MenuEntry> SavesMenu(const SavesContext& c) {
    // Ludusavi's config may have changed outside of Douswitch
    if (c.ludusavi->Found()) {
        const bool registered = c.ludusavi->IsRegistered();
        if (registered != LinkOn()) {
            UISettings::values.douswitch_ludusavi = registered;
        }
    }
    QVector<MenuEntry> entries = NotReady(c);
    if (!entries.isEmpty()) {
        return entries;
    }

    MenuEntry link;
    link.label = QObject::tr("Compatibilité Ludusavi");
    link.detail = QObject::tr("Ludusavi %1").arg(c.ludusavi->Version());
    link.checked = [] { return LinkOn(); };
    link.activate = [c] { SetLink(c, !LinkOn()); };
    entries << link;

    MenuEntry automatic;
    automatic.label = QObject::tr("Copie automatique en quittant un jeu");
    automatic.checked = [] { return UISettings::values.douswitch_ludusavi_auto.GetValue(); };
    automatic.activate = [c] {
        UISettings::values.douswitch_ludusavi_auto =
            !UISettings::values.douswitch_ludusavi_auto.GetValue();
        if (c.save_config) {
            c.save_config();
        }
    };
    entries << automatic;

    const QVector<GameEntry>& games = c.home->Games();
    c.ludusavi->WriteManifest(ToLudusavi(games));
    MenuEntry all;
    all.label = QObject::tr("Copier les sauvegardes de tous les jeux");
    all.detail = c.ludusavi->BackupFolder();
    all.activate = [c] {
        QStringList names;
        for (const GameEntry& game : c.home->Games()) {
            names << c.ludusavi->NameFor({game.title, game.program_id});
        }
        if (names.isEmpty()) {
            c.home->Notify(QObject::tr("Aucun jeu dans la liste"), true);
            return;
        }
        RunBackUp(c, names);
    };
    entries << all;

    RefreshBackups(c);
    const bool known = c.ludusavi->BackupsKnown();
    const auto& backups = c.ludusavi->KnownBackups();
    for (const GameEntry& game : games) {
        if (game.program_id == 0) {
            continue;
        }
        MenuEntry entry;
        entry.label = game.title;
        entry.icon = game.icon;
        entry.detail = known ? CountText(backups.value(c.ludusavi->NameFor({game.title, game.program_id})))
                             : QObject::tr("Recherche…");
        entry.submenu = [c, game] { return GameSavesMenu(c, game); };
        entries << entry;
    }
    return entries;
}

} // namespace Douswitch
