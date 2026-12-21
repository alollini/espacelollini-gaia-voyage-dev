**GaiaVoyage r27** — a journey among the stars of the Gaia DR4 catalogue (ESA), by Espace Lollini.
Un voyage parmi les étoiles du catalogue Gaia DR4 (ESA), par Espace Lollini.

## What's new in r27 / Nouveautés de la r27

- Linux: GaiaVoyage is now an application only (no screen saver). / Linux : une application seulement (plus d'économiseur d'écran).
- From r26: clouds of the nebulae on slower computers, screen saver repaired under macOS Catalina, sharper texts, hidden pointer.
  / Depuis la r26 : nuages des nébuleuses sur les machines lentes, économiseur réparé sous macOS Catalina, textes plus nets, pointeur caché.

## How to install

| Your computer | File |
|---|---|
| Mac, Apple Silicon or Intel, macOS 12 or newer | `GaiaVoyage-r27-Mac-universel.zip` |
| Older Intel Mac, macOS 10.15 Catalina or 11 | `GaiaVoyage-r27-Mac-Catalina.zip` |
| Windows 10 or 11, 64 bits | `GaiaVoyage-r27-Windows.zip` |
| Linux x86-64 (X11, OpenGL 4.3) | `GaiaVoyage-r27-Linux-x86_64.tar.gz` |

**Mac**
1. In Downloads, double-click the zip if needed: a folder `GaiaVoyage` appears.
2. Command + Space, type `Terminal`, Enter. Paste this line, Enter:
   `bash ~/Downloads/GaiaVoyage/build.sh && open ~/Downloads/GaiaVoyage/GaiaVoyage.app`
3. Press H for the keyboard commands, Esc to quit.
4. As a screen saver: `bash ~/Downloads/GaiaVoyage/build.sh installer`, then choose GaiaVoyage in System Settings, Screen Saver.

**Windows**
1. Right-click the zip, Extract All.
2. Open the `GaiaVoyage` folder, double-click `Installer.cmd`. If "Windows protected your PC" appears: More info, Run anyway.
3. The screen saver settings open with GaiaVoyage selected. The application is also in the Start menu: H for the keyboard commands, Esc to quit.

**Linux**
1. Extract the archive in Downloads: a folder `GaiaVoyage` appears.
2. In a terminal: `bash "$(xdg-user-dir DOWNLOAD)/GaiaVoyage/build.sh" installer`
3. Start GaiaVoyage from the applications menu. H for the keyboard commands, Esc to quit.

**More stars**: each package holds 860,000 stars. `MEDIUM.dataset` (15.2 million stars, 143 MB) is in the release
[donnees-2](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/donnees-2): put the file in the
`GaiaVoyage` folder, next to the application, then install again.

## Installation

**Mac**
1. Dans Téléchargements, double-cliquer sur le zip s'il le faut : un dossier `GaiaVoyage` apparaît.
2. Commande + Espace, taper `Terminal`, Entrée. Coller cette ligne, Entrée :
   `bash ~/Downloads/GaiaVoyage/build.sh && open ~/Downloads/GaiaVoyage/GaiaVoyage.app`
3. Touche H : les commandes du clavier ; Échap : quitter.
4. En économiseur d'écran : `bash ~/Downloads/GaiaVoyage/build.sh installer`, puis choisir GaiaVoyage dans Réglages Système, Économiseur d'écran.

**Windows**
1. Clic droit sur le zip, Extraire tout.
2. Ouvrir le dossier `GaiaVoyage`, double-cliquer sur `Installer.cmd`. Si « Windows a protégé votre ordinateur » s'affiche : Informations complémentaires, Exécuter quand même.
3. Les réglages de l'économiseur s'ouvrent, GaiaVoyage choisi. L'application est aussi dans le menu Démarrer : H pour les commandes du clavier, Échap pour quitter.

**Linux**
1. Extraire l'archive dans Téléchargements : un dossier `GaiaVoyage` apparaît.
2. Dans un terminal : `bash "$(xdg-user-dir DOWNLOAD)/GaiaVoyage/build.sh" installer`
3. Lancer GaiaVoyage depuis le menu des applications. H pour les commandes du clavier, Échap pour quitter.

**Plus d'étoiles** : chaque paquet contient 860 000 étoiles. `MEDIUM.dataset` (15,2 millions d'étoiles, 143 Mo) est dans la version
[donnees-2](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/donnees-2) : poser le fichier dans le dossier
`GaiaVoyage`, à côté de l'application, puis refaire l'installation.

---
Each package holds its LISEZMOI.txt (keys, settings, log; in French). `Gaia_r27.bin` is a test program for Mac OS 9 and the
ShapeShiftShaver emulator, not GaiaVoyage itself. Star data: ESA / Gaia / DPAC.
