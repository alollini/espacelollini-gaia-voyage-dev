GaiaVoyage r27 : voyage parmi les étoiles du catalogue Gaia DR4 (ESA), par Espace Lollini.

| Fichier | Pour |
|---|---|
| `GaiaVoyage-r27-Mac-universel.zip` | Mac Apple Silicon et Intel, macOS 12 et plus récent (Metal) |
| `GaiaVoyage-r27-Mac-Catalina.zip` | Mac Intel sous macOS 10.15 Catalina et plus récent (Metal) |
| `GaiaVoyage-r27-Windows.zip` | Windows 10 et 11, x86-64 (Direct3D 11) |
| `GaiaVoyage-r27-Linux-x86_64.tar.gz` | Linux X11 : Q4OS et TDE, Debian, Ubuntu, Xfce, MATE (OpenGL 4.3) |
| `Gaia_r27.bin` | « Gaia r27 », programme d'essai unique pour Mac OS 9.0.4 et ShapeShiftShaver (PowerPC) : un seul fichier MacBinary |

**Nouveau : les données sont à part.** Chaque paquet contient `MINIMAL.dataset` (16 Mo, 0,86 million d'étoiles,
60 images/s au plus). Le catalogue complet, `MEDIUM.dataset` (143 Mo, 15,2 millions d'étoiles, 30 images/s au plus),
se télécharge une fois dans la version **donnees-2** et se pose dans le dossier GaiaVoyage, à côté de l'application,
AVANT l'installation. Avec plusieurs jeux, l'application demande lequel utiliser ; l'économiseur choisit seul.

**Mac** : décompresser dans Téléchargements, puis `bash ~/Downloads/GaiaVoyage/build.sh installer`.
**Windows** : extraire le zip, double-cliquer sur `Installer.cmd`.
**Linux** : extraire l'archive dans Téléchargements, puis `bash ~/Téléchargements/GaiaVoyage/build.sh installer`.
**Mac OS 9** : décoder `Gaia_r27.bin` (MacBinary : StuffIt Expander), lancer « Gaia r27 », cocher les essais, Lancer.
Un seul journal, `S<révision><machine><mmjjhhmm>.txt`, dans le dossier `debug` du volume Unix de l'émulateur, ou à côté
du programme sur un vrai Mac.

Depuis r23 : numéro commun à toutes les plateformes (r23, r24…) ; complément d'étoiles de toutes les couleurs là où
le jeu a été réduit ; halos selon le jeu (`halos_jeu = 0` dans reglages.txt : toutes les étoiles, comme avant) ;
`images_par_seconde = 0` : le plafond du jeu.

r27 : Linux : une application, plus d'économiseur d'écran ; Mac OS 9 : un seul programme d'essai, un seul journal.

r26 : machines faibles (Mac mini 2012) : nuages des nébuleuses dès 540 lignes, moins de taches et de halos ;
économiseur réparé sous Catalina ; annonces nettes à la définition de l'écran (Mac) ; pointeur caché ; logo de l'ESA en
image (la police n'est plus livrée) ; Mac OS 9 : calcul sans fmadds.

r25 : étoiles plus légères à dessiner (tache seulement si l'étoile se voit, halo seulement s'il se voit, la croix
remplace le grand halo) ; Mac OS 9 : 16 tailles de tache au lieu de 3, étoiles faibles sur un seul point.

Chaque paquet contient son LISEZMOI.txt (touches, réglages, journal, codes de sortie).
