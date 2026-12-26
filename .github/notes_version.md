**GaiaVoyage r35** — a journey among the stars of the Gaia DR4 catalogue (ESA), by Espace Lollini.
Un voyage parmi les étoiles du catalogue Gaia DR4 (ESA), par Espace Lollini.

## What's new in r35 / Nouveautés de la r35

- **Nebulae**: 640 textured puffs of gas each, placed in space, instead of a blurred volume. Each region has its own texture: smooth,
  curled, silky or fine threads. Soft from afar, crisp up close; more layers with MEDIUM. The photograph gives place, size, colour and
  direction; the fine detail is computed, not observed. The Pleiades have their blue veil, drawn around the true stars.
  `nebuleuses_gaz = 0` in reglages.txt brings the old nebulae back.
  / **Nébuleuses** : 640 taches de gaz texturées chacune, placées dans l'espace, au lieu d'un volume flou. Chaque zone a sa matière :
  floue, bouclée, soyeuse ou en fils fins. Douces de loin, nettes de près ; plus de calques avec MEDIUM. La photo donne la place, la
  taille, la teinte et le sens ; le détail fin est calculé, pas observé. Les Pléiades ont leur voile bleu, dessiné autour des vraies
  étoiles. `nebuleuses_gaz = 0` dans reglages.txt rend les anciennes nébuleuses.
- **Linux**: the application says so when the power profile slows the processor down, and the log gives its real frequency.
  / **Linux** : l'application prévient quand le profil d'énergie ralentit le processeur ; le journal donne sa vraie fréquence.
- **Mac OS 9 test program**: no star catalogue any more (1.2 MB instead of 7.1). The world is computed at launch after Gaia DR4, always
  the same; its creation is timed as the first test. The view uses a 3D card (RAVE) when there is one, and turns around nebulae made of
  184 puffs of gas each. A test that crashes no longer closes it; after a crash, the next launch goes on where it stopped.
  / **Programme d'essai Mac OS 9** : plus de catalogue (1,2 Mo au lieu de 7,1). Le monde est calculé au lancement d'après Gaia DR4,
  toujours le même ; sa création, chronométrée, est le premier essai. Le visuel passe par la carte 3D (RAVE) quand il y en a une, et
  tourne autour de nébuleuses faites de 184 taches de gaz chacune. Un essai qui plante ne le ferme plus ; après un arrêt brutal, il
  reprend où il en était.

The previous version stays available: [r28](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/r28).
/ La version précédente reste disponible : [r28](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/r28).

## How to install

| Your computer | File |
|---|---|
| Mac, Apple Silicon or Intel, macOS 12 or newer | `GaiaVoyage-r35-Mac-universel.zip` |
| Older Intel Mac, macOS 10.15 Catalina or 11 | `GaiaVoyage-r35-Mac-Catalina.zip` |
| Windows 10 or 11, 64 bits | `GaiaVoyage-r35-Windows.zip` |
| Linux x86-64 (X11, OpenGL 4.3, or Intel HD 4000) | `GaiaVoyage-r35-Linux-x86_64.tar.gz` |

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
Each package holds its LISEZMOI.txt (keys, settings, log; in French). `Gaia_r35.bin` is a test program for Mac OS 9 and the
ShapeShiftShaver emulator, not GaiaVoyage itself. Star data: ESA / Gaia / DPAC.
