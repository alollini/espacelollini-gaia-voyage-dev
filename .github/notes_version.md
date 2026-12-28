**GaiaVoyage r38** — a journey among the stars of the Gaia DR4 catalogue (ESA), by Espace Lollini.
Un voyage parmi les étoiles du catalogue Gaia DR4 (ESA), par Espace Lollini.

## What's new since r28 / Nouveautés depuis la r28

- **Nebulae**: made of textured puffs of gas placed in space, soft from afar, crisp up close. Dark dust clouds cross them and dim
  what lies behind, stars included. The Horsehead stands out against its red curtain, the Veil is one flowing loop, the Crab has its
  blue heart and its green and orange threads. They are seen from the Earth's side, where their famous shapes appear; the Horsehead
  is shown upright, as in the photographs. Place, size and colour come from photographs; the finest detail is computed, not observed.
  / **Nébuleuses** : faites de taches de gaz texturées, placées dans l'espace, douces de loin, nettes de près. Des nuages de poussière
  les traversent et assombrissent ce qui est derrière, étoiles comprises. La Tête de Cheval se détache sur son rideau rouge, les
  Dentelles forment une boucle fluide, le Crabe a son cœur bleu et ses fils verts et orange. On les voit du côté de la Terre, d'où
  leur forme est célèbre ; la Tête de Cheval est montrée debout, comme sur les photos. La place, la taille et la teinte viennent de
  photographies ; le détail le plus fin est calculé, pas observé.
- **Lens flares**: they no longer flicker, and are 30 % more discreet.
  / **Reflets d'objectif** : ils ne clignotent plus, et sont 30 % plus discrets.
- **Linux**: the application says so when the power profile slows the processor down.
  / **Linux** : l'application prévient quand le profil d'énergie ralentit le processeur.
- **Mac OS 9 test program**: no star catalogue any more (1.2 MB instead of 7.1): the world is computed at launch, always the same.
  The view uses a 3D card (RAVE) when there is one. The window lists what the System Folder lacks and unticks the tests that cannot
  run. The animation aims at 15 frames per second at least, and measures it. A test that crashes no longer closes the program.
  / **Programme d'essai Mac OS 9** : plus de catalogue (1,2 Mo au lieu de 7,1) : le monde est calculé au lancement, toujours le même.
  L'image passe par la carte 3D (RAVE) quand il y en a une. La fenêtre dit ce qui manque au Dossier Système et décoche les essais
  impossibles. L'animation vise 15 images par seconde au moins, et le mesure. Un essai qui plante ne ferme plus le programme.

The earlier version stays available: [r28](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/r28).
/ La version précédente reste disponible : [r28](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/r28).

## How to install

| Your computer | File |
|---|---|
| Mac, Apple Silicon or Intel, macOS 12 or newer | `GaiaVoyage-r38-Mac-universel.zip` |
| Older Intel Mac, macOS 10.15 Catalina or 11 | `GaiaVoyage-r38-Mac-Catalina.zip` |
| Windows 10 or 11, 64 bits | `GaiaVoyage-r38-Windows.zip` |
| Linux x86-64 (X11, OpenGL 4.3, or Intel HD 4000) | `GaiaVoyage-r38-Linux-x86_64.tar.gz` |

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
Each package holds its LISEZMOI.txt (keys, settings, log; in French). `Gaia_r38.bin` is a test program for Mac OS 9 and the
ShapeShiftShaver emulator, not GaiaVoyage itself. Star data: ESA / Gaia / DPAC.
Crab Nebula after a Hubble image: NASA, ESA and Allison Loll/Jeff Hester (Arizona State University), Davide De Martin (ESA/Hubble), CC BY 4.0.
