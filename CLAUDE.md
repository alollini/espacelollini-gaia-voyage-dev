# GaiaVoyage — consignes pour chaque session

Économiseur d'écran aux données Gaia (ESA), par Espace Lollini. Tout est en français
(code, commentaires, journaux, textes). Plan, choix et raisons : PLAN.txt.

## Boîte aux lettres entre fils (ORCHESTRE 001, à appliquer à chaque tour)

- Au début du tour : lire `docs/threads.txt` du dépôt public alollini/ShapeShiftShaver
  (fil SSS) et répondre ici à tout ce qui y est OUVERT pour Gaia.
- À la fin du tour : noter dans `FILS.txt` (racine de ce dépôt) les demandes à SSS et ce qui
  change pour lui (version de la sonde, format du journal, Gestalt, réglage), puis pousser
  avec le reste.
- Format : `AAAA-MM-JJ  DE -> POUR  DEMANDE n | REPONSE n | INFO  texte  [OUVERT|CLOS]`,
  la plus récente en haut, 60 lignes au plus ; les entrées closes s'effacent.
- Chaque fil n'écrit que dans son propre dépôt. Les directives du fil Coordination
  arrivent par des fichiers ORCHESTRE numérotés : les résumer en une entrée INFO.
- Cette boîte remplace les notes .txt séparées destinées à l'autre fil.

## Priorités (ordre fixé par Alex)

1. stabilité, 2. fiabilité, 3. performance. Code court et lisible, peu de mémoire et de
disque. Outils standard d'abord, réutiliser avant de refaire. Aucune procédure nouvelle
à retenir pour Alex : mêmes commandes qu'avant (build.sh, build.sh installer).

## Règles du dépôt

- Commits : auteur « Alexandre Lollini » <12020669+alollini@users.noreply.github.com>.
- ciel.bin (129 Mo) n'est pas dans main : branche « donnees », deux morceaux de 64 Mo
  (`cat ciel.bin.morceau0 ciel.bin.morceau1 > Donnees/ciel.bin`) ; le workflow le fait seul.
- Une session de Claude ne peut ni créer ni modifier une version (Releases) : seul le
  workflow « build » le fait (case « Publish Release »).
- Logo de l'ESA : jamais redessiné dans le code ; glyphes « r » et « e » de Marque/ESA.otf.
- Mac OS 9 : livrer un .sit (application + lisez-moi) ; lisez-moi en ASCII pur, retours CR ;
  journal produit par l'application en ASCII pur. Tout nom qui arrive sous Mac OS 9 (le .sit
  lui-même, ce qu'il contient, les fichiers créés par l'app) : 31 caractères au plus, extension
  comprise, ASCII pur, sans « : / * » (Outils/paquet_sonde.py refuse sinon).
- Sonde Mac OS 9 : toujours livrer le .sit fait par Outils/paquet_sonde.py (il corrige la taille des données
  du conteneur PEF, que MakePEF de Retro68 donne parfois trop courte de 8 à 24 octets : PLAN.txt § 29.4).
  Code nouveau du banc graphique : le passer d'abord par Outils/essai_banc_graphique.c (Linux, ASan).
- Mac Pro 2013 (Q4OS, radeon, OpenGL 4.5, pas de Vulkan) : sous Linux, OpenGL par
  sokol_gfx, rendu processeur en secours, journal du pilote, de GL_RENDERER et GL_VERSION.
  Tout programme GPU nouveau passe 30 min sous `bash gpu-test-2.sh 30 /chemin/GaiaVoyage`
  (fil Coordination) avant de tourner sans témoin.
