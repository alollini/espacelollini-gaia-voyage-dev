**GaiaVoyage r39** — a journey among the stars of the Gaia DR4 catalogue (ESA), by Espace Lollini.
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
- **Screen off**: while the screen sleeps, or the application's window is hidden, nothing is computed and the graphics card rests.
  / **Écran éteint** : tant que l'écran est en veille, ou la fenêtre de l'application cachée, rien n'est calculé et la carte graphique se repose.
- **The application keeps the screen on**, as a film player does. The screen saver lets the system turn the screen off at the usual time.
  / **L'application garde l'écran allumé**, comme un lecteur de films. L'économiseur laisse le système éteindre l'écran à l'heure prévue.
- **Smoother with 15.2 million stars** (Windows, Linux): at 30 frames per second on a 60 or 120 Hz screen, frames are shown at
  exactly equal intervals.
  / **Plus fluide avec 15,2 millions d'étoiles** (Windows, Linux) : à 30 images par seconde sur un écran à 60 ou 120 Hz, les images
  sont montrées à intervalles exactement égaux.
- **Screens at 24, 30 or 50 Hz** (4K over HDMI, television): automatic quality takes the screen's rate into account, instead of
  taking such a screen for a slow graphics card.
  / **Écrans à 24, 30 ou 50 Hz** (4K par HDMI, téléviseur) : la qualité automatique compte avec le rythme de l'écran, au lieu de
  prendre un tel écran pour une carte graphique trop lente.
- **Mac Pro 2013** under macOS: its FirePro D300, D500 and D700 cards are recognised.
  / **Mac Pro 2013** sous macOS : ses cartes FirePro D300, D500 et D700 sont reconnues.

The earlier version stays available: [r28](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/r28).
/ La version précédente reste disponible : [r28](https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/tag/r28).

## How to install

| Your computer | File |
|---|---|
| Mac, Apple Silicon or Intel, macOS 12 or newer | `GaiaVoyage-r39-Mac-universel.zip` |
| Older Intel Mac, macOS 10.15 Catalina or 11 | `GaiaVoyage-r39-Mac-Catalina.zip` |
| Windows 10 or 11, 64 bits | `GaiaVoyage-r39-Windows.zip` |
| Linux x86-64 (X11, OpenGL 4.3, or Intel HD 4000) | `GaiaVoyage-r39-Linux-x86_64.tar.gz` |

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
Each package holds its LISEZMOI.txt (keys, settings, log; in French). The test program for Mac OS 8 and 9 of earlier versions
is becoming GaiaBench, in the repository alollini/classic-mac-tools. Star data: ESA / Gaia / DPAC.
Crab Nebula after a Hubble image: NASA, ESA and Allison Loll/Jeff Hester (Arizona State University), Davide De Martin (ESA/Hubble), CC BY 4.0.
