GaiaVoyage r23 : voyage parmi les étoiles du catalogue Gaia DR4 (ESA), par Espace Lollini.

| Fichier | Pour |
|---|---|
| `GaiaVoyage-r23-Mac-universel.zip` | Mac Apple Silicon et Intel, macOS 12 et plus récent (Metal) |
| `GaiaVoyage-r23-Mac-Catalina.zip` | Mac Intel sous macOS 10.15 Catalina et plus récent (Metal) |
| `GaiaVoyage-r23-Windows.zip` | Windows 10 et 11, x86-64 (Direct3D 11) |
| `GaiaVoyage-r23-Linux-x86_64.tar.gz` | Linux X11 : Q4OS et TDE, Debian, Ubuntu, Xfce, MATE (OpenGL 4.3) |
| `Gaia-r23.sit` | « Gaia r23 » pour Mac OS 9.0.4 et ShapeShiftShaver (PowerPC), avec `TEST.dataset` |

**Nouveau : les données sont à part.** Chaque paquet contient `MINIMAL.dataset` (16 Mo, 0,86 million d'étoiles,
60 images/s au plus). Le catalogue complet, `MEDIUM.dataset` (143 Mo, 15,2 millions d'étoiles, 30 images/s au plus),
se télécharge une fois dans la version **donnees-2** et se pose dans le dossier GaiaVoyage, à côté de l'application,
AVANT l'installation. Avec plusieurs jeux, l'application demande lequel utiliser ; l'économiseur choisit seul.

**Mac** : décompresser dans Téléchargements, puis `bash ~/Downloads/GaiaVoyage/build.sh installer`.
**Windows** : extraire le zip, double-cliquer sur `Installer.cmd`.
**Linux** : extraire l'archive dans Téléchargements, puis `bash ~/Téléchargements/GaiaVoyage/build.sh installer`.
**Mac OS 9** : StuffIt Expander ; garder ensemble « Gaia r23 », LISEZMOI.txt et TEST.dataset ; lancer et laisser
faire (tout s'enchaîne après 10 secondes ; un seul journal `Gaia-r23-AAMMJJHHMMSS.txt`).

Aussi en r23 : numéro commun à toutes les plateformes (r23, r24…) ; complément d'étoiles de toutes les couleurs là où
le jeu a été réduit ; halos selon le jeu (`halos_jeu = 0` dans reglages.txt : toutes les étoiles, comme avant) ;
`images_par_seconde = 0` : le plafond du jeu.

Chaque paquet contient son LISEZMOI.txt (touches, réglages, journal, codes de sortie).
