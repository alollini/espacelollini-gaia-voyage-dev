GaiaVoyage — économiseur d'écran aux données Gaia (ESA), par Espace Lollini
==============================================================================
Dépôt de travail (public) : application 0.20 (Mac, Windows, Linux), sonde Mac OS 9
0.19. Pour construire et essayer : LISEZMOI.txt. Plan, choix et raisons : PLAN.txt
(§ 22 pour la sonde 0.18 et 0.19, § 23 et 24 pour la 0.20). Versions prêtes à
télécharger : page Releases, faites par le workflow « build » (Actions > build >
Run workflow > Publish Release). Boîte aux lettres entre fils : FILS.txt.

Données : Donnees/ciel.bin (catalogue de 15,2 millions d'étoiles, 129 Mo,
format 5 depuis la 0.12) dépasse la limite de 100 Mio par fichier de GitHub :
il est rangé dans la branche « donnees » (deux morceaux de 64 Mo) ; le
workflow le réassemble seul ; il est aussi dans chaque version publiée.
Tout le reste est dans le dépôt.

PC/ : versions Windows et Linux (sokol_gfx ; shaders traduits de
GaiaVoyage.metal) ; PC/construire.sh linux|windows fait le paquet.

Tournage de rushes vidéo (Mac, 0.20) : Sources/Tournage.swift, déclenché par
videos.txt (modèle : videos_modele.txt). Essai sur les Mac de GitHub :
workflow « essai-mac » (shaders, construction, formats ProRes, petit tournage).

Portable/ : noyau de rendu en C (sans Metal), banc d'essai pour Windows et
Linux, sonde et banc pour Mac OS 9 (Retro68). Voir Portable/LISEZMOI.txt.
Outils/essais_shaders/ : le vrai code des shaders exécuté sur processeur,
pour vérifier les images sans Mac.
