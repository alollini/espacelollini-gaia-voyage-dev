GaiaVoyage — économiseur d'écran aux données Gaia (ESA), par Espace Lollini
==============================================================================
Dépôt de travail (public) : l'application et l'économiseur d'écran, pour Mac,
Windows et Linux. Le programme d'essai pour Mac OS 9 fait ici jusqu'à la r38
est devenu « GaiaBench », dans le dépôt alollini/classic-mac-tools (ses sources
d'ici : commit f924d43, étiquette r38). Pour reprendre le travail : CLAUDE.md,
puis docs/manual.txt. Pour construire et essayer : LISEZMOI.txt. Plan, choix et
raisons : PLAN.txt. Versions prêtes à télécharger : page Releases, faites par le
workflow « build » (Actions > build > Run workflow > Publish Release). Boîte
aux lettres entre fils : FILS.txt.

Données (r23) : elles ne sont plus dans les applications. Jeux TEST, MINIMAL
et MEDIUM.dataset (conteneur GVDS : Outils/faire_dataset.py), fabriqués par
Outils/fabriquer_datasets.py et publiés dans la version « donnees-2 » ; seul
MINIMAL (16 Mo) est dans chaque paquet. Le catalogue source, Donnees/ciel.bin
(15,2 millions d'étoiles, 129 Mo), dépasse la limite de 100 Mio par fichier de
GitHub : branche « donnees » (deux morceaux de 64 Mo), réassemblée par le
workflow « datasets ».

PC/ : versions Windows et Linux (sokol_gfx ; shaders traduits de
GaiaVoyage.metal) ; PC/construire.sh linux|windows fait le paquet.

Tournage de rushes vidéo (Mac, 0.20) : Sources/Tournage.swift, déclenché par
videos.txt (modèle : videos_modele.txt). Essai sur les Mac de GitHub :
workflow « essai-mac » (shaders, construction, formats ProRes, petit tournage).

Portable/GaiaPetit.bin : le catalogue réduit dont est fait le jeu TEST.
Outils/essais_shaders/ : le vrai code des shaders exécuté sur processeur,
pour vérifier les images sans Mac.
