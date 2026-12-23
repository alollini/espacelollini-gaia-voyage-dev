**GaiaVoyage r28** — a journey among the stars of the Gaia DR4 catalogue (ESA), by Espace Lollini.
Un voyage parmi les étoiles du catalogue Gaia DR4 (ESA), par Espace Lollini.

## What's new in r28 / Nouveautés de la r28

- Linux: older Intel graphics (HD 4000: Mac mini and MacBook Air 2012) now draw with the graphics card instead of the processor.
  / Linux : les Intel HD 4000 (Mac mini et MacBook Air 2012) dessinent avec la carte graphique, plus avec le processeur.
- Mac: one command installs the application and the screen saver; the still picture in the settings shows the installed version.
  / Mac : une seule commande installe l'application et l'économiseur ; la vignette des réglages montre la version installée.
- Sharper Milky Way; 1920 x 1200 screens drawn at their own definition.
  / Voie lactée plus fine ; écrans 1920 x 1200 calculés à leur propre définition.
- Black holes: the glow of the companion star follows its image bent by gravity; the glare of the hot spot comes later.
  / Trous noirs : le halo de l'étoile compagnon suit son image déviée ; le reflet du point chaud vient de plus près.

## How to install

| Your computer | File |
|---|---|
| Mac, Apple Silicon or Intel, macOS 12 or newer | `GaiaVoyage-r28-Mac-universel.zip` |
| Older Intel Mac, macOS 10.15 Catalina or 11 | `GaiaVoyage-r28-Mac-Catalina.zip` |
| Windows 10 or 11, 64 bits | `GaiaVoyage-r28-Windows.zip` |
| Linux x86-64 (X11, OpenGL 4.3, or Intel HD 4000) | `GaiaVoyage-r28-Linux-x86_64.tar.gz` |

**Mac**
1. In Downloads, double-click the zip if needed: a folder `GaiaVoyage` appears.
2. Command + Space, type `Terminal`, Enter. Paste this line, Enter:
   `bash ~/Downloads/GaiaVoyage/build.sh installer`
3. The application is in Applications, folder GaiaVoyage: H for the keyboard commands, Esc to quit.
4. The screen saver: choose GaiaVoyage in System Settings (or System Preferences), Screen Saver.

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
   `bash ~/Downloads/GaiaVoyage/build.sh installer`
3. L'application est dans Applications, dossier GaiaVoyage : H pour les commandes du clavier, Échap pour quitter.
4. L'économiseur : choisir GaiaVoyage dans Réglages Système (ou Préférences Système), Économiseur d'écran.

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
Each package holds its LISEZMOI.txt (keys, settings, log; in French). `Gaia_r28.bin` is a test program for Mac OS 9 and the
ShapeShiftShaver emulator, not GaiaVoyage itself. Star data: ESA / Gaia / DPAC.
