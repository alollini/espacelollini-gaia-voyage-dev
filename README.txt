GaiaVoyage — économiseur d'écran aux données Gaia (ESA), par Espace Lollini
==============================================================================
Dépôt de travail (privé), version 0.16. Pour construire et essayer : LISEZMOI.txt.
Plan, choix et raisons : PLAN.txt (§ 20 pour la 0.16).

Données : Donnees/ciel.bin (catalogue de 15,2 millions d'étoiles, 129 Mo,
format 5 depuis la 0.12) dépasse la limite de 100 Mio par fichier de GitHub :
il est joint à la version v0.16 (onglet Releases), et il est dans le zip de
chaque version. Le mettre dans le dossier Donnees avant de lancer build.sh
(build.sh le signale s'il manque). Tout le reste est dans le dépôt.

Portable/ : noyau de rendu en C (sans Metal), banc d'essai pour Windows et
Linux, sonde et banc pour Mac OS 9 (Retro68). Voir Portable/LISEZMOI.txt.
Outils/essais_shaders/ : le vrai code des shaders exécuté sur processeur,
pour vérifier les images sans Mac.
