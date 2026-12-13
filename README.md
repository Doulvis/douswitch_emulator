<!--
# SPDX-FileCopyrightText: Copyright 2025 Eden Emulator Project
# SPDX-License-Identifier: GPL-3.0-or-later

# SPDX-FileCopyrightText: 2018 yuzu Emulator Project
# SPDX-License-Identifier: GPL-2.0-or-later
-->

<h1 align="center">
  <img src="./dist/qt_themes/default/icons/256x256/eden.png" alt="Douswitch" width="160">
  <br>
  <b>Douswitch</b>
</h1>

<h4 align="center">Douswitch est un émulateur Switch 1 libre et open source, dérivé d'<a href="https://git.eden-emu.dev/eden-emu/eden">Eden</a>.</h4>

## À propos

Douswitch est une version renommée d'Eden (commit `e6bedeeef9`, décembre 2026) :

- nom de l'application, titre de fenêtre et messages : **Douswitch** ;
- exécutables : `douswitch.exe`, `douswitch-cli.exe`, `douswitch-room.exe`, `douswitch-updater.exe` ;
- dossier de données séparé (`%APPDATA%\douswitch` sous Windows), pour ne pas se mélanger avec une installation d'Eden ;
- nouvelle icône.

Tout le travail d'émulation vient du projet Eden et, avant lui, de yuzu. Merci à leurs contributeurs.

## Interface console

Au lancement, Douswitch s'ouvre en plein écran sur un menu de type console, entièrement pilotable à la manette (ou au clavier et à la souris) :

- **Accueil** : les jeux, du plus récemment joué au plus ancien, avec leur temps de jeu ; profil, horloge et manette connectée en haut.
- **Mode joueur** (par défaut) : uniquement ce qui sert à jouer. Le **mode développeur** (*Paramètres → Mode développeur*) débloque les paramètres avancés d'Eden, tous les menus, le multijoueur et l'interface classique.
- **Manettes** : joueurs actifs, manette utilisée, type de manette, vibrations et changement des boutons, sans ouvrir de fenêtre.
- **Sauvegardes** : compatibilité [Ludusavi](https://github.com/mtkennerly/ludusavi). Les jeux Douswitch apparaissent dans Ludusavi ; copie et restauration des sauvegardes depuis la console, et copie automatique en quittant un jeu.
- **Mises à jour** : Douswitch vérifie au démarrage s'il existe une nouvelle version sur GitHub et l'installe en un clic (*Paramètres → À propos et mises à jour*). Deux canaux : **Publique** (les versions) et **Bêta** (les pré-versions aussi).

En jeu : **L + Plus + Moins** revient au menu.

## Téléchargement

Les exécutables Windows x64 sont disponibles dans les [Releases](../../releases).

Douswitch ne fournit ni jeux, ni firmware, ni clés : vous devez les extraire de votre propre console.

## Compiler sous Windows

Prérequis : Visual Studio 2026 Build Tools (charge « Développement Desktop en C++ » + « Outils Clang C++ pour Windows »), CMake ≥ 4.4, Ninja, Python 3 et le Vulkan SDK.

```bat
tools\windows\build-douswitch.cmd
```

Les exécutables sont produits dans `build\bin`. Le build télécharge lui-même Qt et les autres dépendances.

Pour les autres plateformes, voir la [documentation de compilation d'Eden](docs/Build.md).

## Licence

Douswitch, comme Eden, est distribué sous licence [GPLv3 ou ultérieure](LICENSE.txt). Certains fichiers sont sous d'autres licences compatibles : voir leurs en-têtes et le dossier [LICENSES](LICENSES).
