# GaiaVoyage — consignes pour chaque session

Économiseur d'écran aux données Gaia (ESA), par Espace Lollini. Tout est en français
(code, commentaires, journaux, textes). Dépôt PUBLIC : avant chaque envoi, aucune donnée
privée, aucun logiciel sous licence, aucun secret (ORCHESTRE 003).

## Pour reprendre le travail si le fil est perdu

- But : voyage parmi 15,2 millions d'étoiles Gaia DR4. Metal (Mac), Direct3D 11 (Windows),
  OpenGL 4.3 (Linux), noyau portable en C ; plus la « sonde » Mac OS 9 (PowerPC), outil de
  mesure du processeur et du dessin pour l'émulateur ShapeShiftShaver (SSS) et pour le vrai
  Power Mac G4 MDD d'Alex (l'étalon natif depuis le 17 déc.).
- Lire dans l'ordre : ce fichier, `docs/manual.txt` (décisions, portes fermées, état),
  `FILS.txt` (demandes en cours), puis `PLAN.txt` (raisons détaillées, § par version).
- Compiler et essayer : `LISEZMOI.txt` ; Mac : `bash build.sh` (ou `build.sh installer`) ;
  Linux/Windows : `bash PC/construire.sh linux|windows construit` ; sonde Mac OS 9 :
  `Portable/mac9/` avec Retro68 (commande exacte dans `docs/manual.txt` § 4).
- Machines de GitHub : workflow « build » (Actions > build > Run workflow), seulement sur
  étiquette `v*` ou à la main ; Mac et Windows seulement avec la case « Mac et Windows »
  ou « Publish Release » ; fichiers produits gardés 3 jours au plus. Les essais courants
  se font sous Linux (Xvfb, rendu processeur).
- Hors dépôt, chez Alex (à lui demander, jamais à inventer) : les ROM de Mac, les disques
  Mac OS 9, les licences (Apple Developer prévu en janv. 2027), les journaux bruts de ses
  machines. `ciel.bin` : branche « donnees » de ce dépôt.
- État : sonde 0.22 livrée le 16 déc. (Mac OS 9) ; application 0.20 publiée (v0.20, 15 déc.) ;
  attente des journaux du G4 MDD (touches 3, 0, 1) ; voir `docs/manual.txt` § 2.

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
- Chaque tour : mettre à jour `docs/manual.txt` (section touchée + une ligne au journal § 9).
- Interface : lire « doc/UX guidelines.txt » du dépôt public alollini/classic-mac-tools avant
  de toucher à une fenêtre ; ne pas la recopier ; noter les écarts dans le manuel (§ 6).
- Jetons : réponses courtes, pas de rapport quand une ligne suffit, lire un fichier une fois.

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
