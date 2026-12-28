# GaiaVoyage — consignes pour chaque session

Économiseur d'écran aux données Gaia (ESA), par Espace Lollini. Tout est en français
(code, commentaires, journaux, textes). Dépôt PUBLIC : avant chaque envoi, aucune donnée
privée, aucun logiciel sous licence, aucun secret (ORCHESTRE 003).

## Pour reprendre le travail si le fil est perdu

- DEPUIS LE 28 DEC. 2026 (Coordination, par Alex) : ce dépôt ne garde que GaiaVoyage, pour Mac, Windows et Linux (économiseur là où il existe). Le
  programme Mac OS 9 devient « GaiaBench » dans alollini/classic-mac-tools, avec la Sonde 68k. NE PLUS TOUCHER à Portable/, à ses essais d'Outils/,
  à Bancs/, ni aux § 11 et 12 du manuel (gelés à f924d43) ; les retirer quand GaiaBench sera publié et essayé par Alex : liste au § 14 du manuel.
  Ce qui suit sur Mac OS 9 ne sert plus que d'ici là. Nous répondons au nouveau fil sur le monde calculé.
- But : voyage parmi 15,2 millions d'étoiles Gaia DR4. Metal (Mac), Direct3D 11 (Windows),
  OpenGL 4.3 (Linux), noyau portable en C ; plus la « sonde » Mac OS 9 (PowerPC), outil de
  mesure du processeur et du dessin pour l'émulateur ShapeShiftShaver (SSS) et pour le vrai
  Power Mac G4 MDD d'Alex (l'étalon natif depuis le 17 déc.).
- Lire dans l'ordre : ce fichier, `docs/manual.txt` (décisions, portes fermées, état),
  `FILS.txt` (demandes en cours), puis `PLAN.txt` (raisons détaillées, § par version).
- Compiler et essayer : `LISEZMOI.txt` ; d'abord les jeux : `python3 -I Outils/fabriquer_datasets.py Donnees
  destinations.txt Portable/GaiaPetit.bin jeux` ; Mac : `bash build.sh` (ou `build.sh installer`) ;
  Linux/Windows : `bash PC/construire.sh linux|windows construit` ; Gaia pour Mac OS 9 (l'ancienne sonde) :
  `Portable/mac9/` avec Retro68 (commande exacte dans `docs/manual.txt` § 4).
- Machines de GitHub : workflow « build » (Actions > build > Run workflow), seulement sur
  étiquette ou à la main ; il appelle « datasets » (jeux de données) ; Mac et Windows seulement avec la case « Mac et Windows »
  ou « Publish Release » ; fichiers produits gardés 3 jours au plus. Les essais courants
  se font sous Linux (Xvfb, rendu processeur).
- Monde calculé (r32, Mac OS 9) : plus de catalogue ; `Portable/monde.c` + `Portable/Monde.bin` (fait par `Outils/monde/`) ; toute retouche change
  les empreintes : `docs/manual.txt` § 12. À faire : le même code pour combler MINIMAL et MEDIUM.
- Hors dépôt, chez Alex (à lui demander, jamais à inventer) : les ROM de Mac, les disques
  Mac OS 9, les licences (Apple Developer prévu en janv. 2027), les journaux bruts de ses
  machines. `ciel.bin` : branche « donnees » de ce dépôt.
- État : en ligne : r38 (publiée par Alex le 28 déc.), r28 et donnees-2 (r27 et r35 retirées) ; `docs/manual.txt` § 2, § 11 à § 14 : gaz et poussière des nébuleuses dans GaiaVoyage
  (`Donnees/nebules.bin`, `PC/gaz.c`, `Sources/Gaz.swift` : à changer ensemble ; réglé dans `Outils/monde/gaz.py`) ; Mac OS 9 : monde calculé, nébuleuses en volume, visuel par RAVE
  (sinon le processeur, sans nébuleuses), essai MONDE et son orbite des Pléiades ; depuis la r29 : essai
  NIVEAU (SSS et PP comparés, `Outils/niveau.py`), Sonde 68k 5 (`Portable/sonde68k/`, application 68k à part, livrée en .sit),
  fréquence du processeur au journal de Linux ; r36 : bilan du Dossier Système (`Portable/mac9/composants.c`), 15 images/s au moins à toute étape,
  façon de dessiner mesurée (`v3_mesurer`) ; r37 : DrawSprocket mesuré ; r38 : choix des étoiles allégé (`choisir`) ; après toute retouche de Mac OS 9 : `Outils/essai_enchainement.py` et `Outils/essai_reprise.py`. Sous Mac OS 9 : UN programme d'essai en un
  seul fichier, `Gaia_rNN.bin` (fenêtre à cases, un journal S<rév><machine><mmjjhhmm>.txt dans Unix:debug, rien d'autre
  à la fin). r30 : un essai qui plante est rattrapé (`essayer.c`) ; après un arrêt brutal, le lancement suivant coche seulement ce
  qui reste et continue le même journal (essayer après tout changement : `Outils/essai_reprise.py`, `Outils/essai_essayer.py`) ;
  le moteur RAVEOGL de Classic, qui ferme l'application, est essayé à part, en dernier. Neuf essais, dont la Sonde 1.4 et
  RaveCheck 3 de SSS (copies intactes dans `Portable/mac9/sss/`, voir PROVENANCE.txt) ; reste : les essais du réseau
  (`docs/manual.txt` § 9, FILS.txt). Linux : une application,
  plus d'économiseur d'écran. La Théière 4 reste un outil à part (essais à la main avec UX fixer). Le noyau Mac OS 9
  reste sans fmadds (priorité à l'émulation). Données : jeux TEST, MINIMAL, MEDIUM.dataset (`docs/manual.txt` § 10) ;
  ENORME : `bash Outils/enorme.sh DOSSIER` (fait par Alex le 19 déc., 113,6 M d'étoiles, 975 Mo, pas publié).

## Boîte aux lettres entre fils (ORCHESTRE 001, à appliquer à chaque tour)

- Au début du tour : lire `docs/threads.txt` des dépôts publics alollini/ShapeShiftShaver (SSS)
  et alollini/Ptolemy-Ports (PP), et `FILS.txt` à la racine d'alollini/classic-mac-tools ; répondre ici à tout ce qui y est OUVERT pour Gaia.
- À la fin du tour : noter dans `FILS.txt` (racine de ce dépôt) les demandes à SSS et à PP, et ce qui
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
  (`cat ciel.bin.morceau0 ciel.bin.morceau1 > Donnees/ciel.bin`) ; le workflow « datasets » le fait seul.
- Numéro de version rNN : le même dans PC/gv.h, Portable/noyau.h, build.yml (VERSION) et build.sh (plist).
  Tout fichier envoyé à Alex porte un numéro jamais employé (deux r36 différentes ont faussé ses essais du 27 déc.) ; Gaia Mac OS 9 écrit sa date de construction.
  Révision des jeux : `revision` dans build.yml et essai-mac.yml, JEU_REVISION_MIN, Jeu.revisionMin.
- r28 et donnees-2 restent en ligne, intactes (Alex, 26 déc.) : la page espacelollini.com/intro/gaiavoyage.php pointe directement sur
  leurs fichiers. Ne jamais les supprimer, renommer ni republier tant qu'Alex n'a pas changé sa page.
- Une session de Claude ne peut ni créer ni modifier une version (Releases) : seul le
  workflow « build » le fait (case « Publish Release »).
- « build » essaie Linux, Windows et le Mac (Orion et la Rosette filmées sans fenêtre) avant de publier : une faute, et rien n'est publié.
- Toute retouche de `Sources/` : `bash Outils/essais_swift/verifier.sh /chemin/du/swift` avant l'envoi (la r34 ne se compilait pas sur Mac).
- Logo de l'ESA : jamais redessiné dans le code ; glyphes « r » et « e » de Marque/ESA.otf.
- Mac OS 9 : Gaia se livre en un seul fichier MacBinary, `Gaia_rNN.bin`, sans lisez-moi (r27) ; la Théière en .sit
  (application + lisez-moi en ASCII pur, retours CR). Journal produit par l'application en ASCII pur. Tout nom qui arrive sous Mac OS 9 (le .sit
  lui-même, ce qu'il contient, les fichiers créés par l'app) : 31 caractères au plus, extension
  comprise, ASCII pur, sans « : / * » (Outils/paquet_sonde.py refuse sinon).
- Un essai simulé ne doit rien offrir de plus que la vraie machine (leçon de la Sonde 68k 1, 25 déc.) : un Power Mac n'émule
  pas de coprocesseur 68881 ; tout code 68k se compile avec -msoft-float (seule exception : `sonde68k/fpu68k.c`, appelé si la puce est là).
- Gaia Mac OS 9 : toujours livrer le fichier fait par Outils/paquet_sonde.py (il corrige la taille des données
  du conteneur PEF, que MakePEF de Retro68 donne parfois trop courte de 8 à 24 octets : PLAN.txt § 29.4).
  Code nouveau du banc graphique : le passer d'abord par Outils/essai_banc_graphique.c (Linux, ASan) ; du visuel RAVE : Outils/essai_visuel_rave.c.
- Mac Pro 2013 (Q4OS, radeon, OpenGL 4.5, pas de Vulkan) : sous Linux, OpenGL par
  sokol_gfx, rendu processeur en secours, journal du pilote, de GL_RENDERER et GL_VERSION.
  Tout programme GPU nouveau passe 30 min sous `bash gpu-test-2.sh 30 /chemin/GaiaVoyage`
  (fil Coordination) avant de tourner sans témoin.
