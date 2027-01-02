# GaiaVoyage — consignes pour chaque session

Économiseur d'écran aux données Gaia (ESA), par Espace Lollini. Tout est en français
(code, commentaires, journaux, textes). Dépôt PUBLIC : avant chaque envoi, aucune donnée
privée, aucun logiciel sous licence, aucun secret (ORCHESTRE 003).

## Pour reprendre le travail si le fil est perdu

- Ce dépôt ne fait que GaiaVoyage, pour Mac, Windows et Linux (économiseur là où il existe). Le programme Mac OS 9 (« Gaia rNN », la
  sonde, le monde calculé) a été retiré à la r39 (28 déc. 2026, demande d'Alex) : il est devenu « GaiaBench » dans
  alollini/classic-mac-tools. Ses sources d'ici restent dans l'histoire : commit f924d43 (`git show f924d43:Portable/...`) ;
  `docs/manual.txt` § 14. Nous répondons au fil classic-mac-tools sur le monde calculé.
- But : voyage parmi 15,2 millions d'étoiles Gaia DR4. Metal (Mac), Direct3D 11 (Windows),
  OpenGL 4.3 (Linux, ou 4.2 sur Intel HD 4000).
- Lire dans l'ordre : ce fichier, `docs/manual.txt` (décisions, portes fermées, état),
  `FILS.txt` (demandes en cours), puis `PLAN.txt` (raisons détaillées, § par version).
- Compiler et essayer : `LISEZMOI.txt` ; d'abord les jeux : `python3 -I Outils/fabriquer_datasets.py Donnees
  destinations.txt Portable/GaiaPetit.bin jeux` ; Mac : `bash build.sh` (ou `build.sh installer`) ;
  Linux/Windows : `bash PC/construire.sh linux|windows construit` (Xvfb, Wine : `docs/manual.txt` § 4).
- Machines de GitHub : workflow « build » (Actions > build > Run workflow), seulement sur
  étiquette ou à la main ; il appelle « datasets » (jeux de données) ; Mac et Windows seulement avec la case « Mac et Windows »
  ou « Publish Release » ; fichiers produits gardés 3 jours au plus. Le Mac est compilé par le Mac mini M4 d'Alex (« Bot M4 », 29 déc. :
  runner « bot-m4 », `Outils/bot_m4/installer.sh`, chercher « Bot M4 » dans `docs/manual.txt`) ; le reste chez GitHub. Les essais courants
  se font sous Linux (Xvfb, rendu processeur).
- Hors dépôt, chez Alex (à lui demander, jamais à inventer) : les licences (Apple Developer prévu en janv. 2027), les journaux
  bruts de ses machines. `ciel.bin` : branche « donnees » de ce dépôt.
- État : AU REPOS depuis le 2 janv. 2027 (décision d'Alex ; rien en cours, le fil peut être fermé). En ligne : r40 (publiée par Alex le
  29 déc. 2026), r28 et donnees-2 ; un numéro publié ne se réemploie pas : la suite sera r41. `docs/manual.txt` § 2, § 13 à § 16. Gaz et poussière des nébuleuses
  (`Donnees/nebules.bin`, `PC/gaz.c`, `Sources/Gaz.swift` : à changer ensemble ; réglé dans `Outils/monde/gaz.py`).
  r39 (§ 15) : rythme de l'écran (`rendu_ecran`, `Rendu.ecranHz`) ; Windows et Linux : cadence exacte par l'échange des images (`Cadence`,
  PC/gv.h et commun.c) ; plus de calcul quand l'écran est éteint ou la fenêtre cachée ; l'app garde l'écran allumé.
  r40 (§ 16, remarques d'Alex sur la r38) : images par seconde selon le niveau lu à l'écran (0 à 10) et l'écran, plus selon le jeu
  (`cadence_classe`, `cadence_ecran`) ; le nombre d'étoiles se règle seul (`regul_seconde` dans PC/commun.c, `Regulateur` dans
  Sources/Materiel.swift : MÊME CALCUL, à changer ensemble ; essai : une machine simulée, § 16) ; virages allégés ; halos en rampe
  (`halo_etoile`) ; globes brûlés (`bruler`) : PC/shaders/commun.inc et Sources/GaiaVoyage.metal, à changer ensemble ; voiles des amas
  ouverts (`python3 Outils/monde/gaz.py amas Donnees/ciel.bin Donnees/nebules.bin`, le reste du fichier n'est pas touché) ; icône
  (`Outils/faire_icone.py`). Halos : puissance 6 (choix d'Alex), et moins nombreux quand la performance manque (crans du régulateur).
  Linux : une application, plus d'économiseur d'écran. Données : jeux TEST, MINIMAL, MEDIUM.dataset (`docs/manual.txt` § 10) ;
  ENORME : `bash Outils/enorme.sh DOSSIER` (fait par Alex le 19 déc., 113,6 M d'étoiles, 975 Mo, pas publié).

## Boîte aux lettres entre fils (ORCHESTRE 001, à appliquer à chaque tour)

- Au début du tour : lire `docs/threads.txt` des dépôts publics alollini/ShapeShiftShaver (SSS)
  et alollini/Ptolemy-Ports (PP), et `FILS.txt` à la racine d'alollini/classic-mac-tools ; répondre ici à tout ce qui y est OUVERT pour Gaia.
- À la fin du tour : noter dans `FILS.txt` (racine de ce dépôt) les demandes à SSS et à PP, et ce qui
  change pour eux (version, format du journal, réglage), puis pousser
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
- Numéro de version rNN : le même dans PC/gv.h, build.yml (VERSION) et build.sh (plist).
  Tout fichier envoyé à Alex porte un numéro jamais employé (deux r36 différentes ont faussé ses essais du 27 déc.).
  Révision des jeux : `revision` dans build.yml et essai-mac.yml, JEU_REVISION_MIN, Jeu.revisionMin.
- r28 et donnees-2 restent en ligne, intactes (Alex, 26 déc.) : la page espacelollini.com/intro/gaiavoyage.php pointe directement sur
  leurs fichiers. Ne jamais les supprimer, renommer ni republier tant qu'Alex n'a pas changé sa page.
- Une session de Claude ne peut ni créer ni modifier une version (Releases) : seul le
  workflow « build » le fait (case « Publish Release »).
- « build » essaie Linux, Windows et le Mac (Orion et la Rosette filmées sans fenêtre) avant de publier : une faute, et rien n'est publié.
- Toute retouche de `Sources/` : `bash Outils/essais_swift/verifier.sh /chemin/du/swift` avant l'envoi (la r34 ne se compilait pas sur Mac).
- Logo de l'ESA : jamais redessiné dans le code ; glyphes « r » et « e » de Marque/ESA.otf.
- Shaders : toute retouche se fait deux fois (PC/shaders/commun.inc et Sources/GaiaVoyage.metal) ; le Metal s'essaie sans Mac :
  `Outils/essais_shaders` (convertir.py, puis clang++ essai.cpp) ; le HLSL : le programme Windows sous Wine avec le vrai d3dcompiler_47.dll.
- Une image du vrai programme sans carte graphique (pour montrer un choix à Alex) : Xvfb avec -fbdir, `docs/manual.txt` § 16.
- `Sources/VueGaia.swift`, `Economiseur.swift`, `main.swift` (AppKit) ne sont pas contrôlés par verifier.sh : n'y écrire que des appels
  sûrs, peu ; c'est le Mac de GitHub qui les compile, à la publication.
- Mac Pro 2013 (Q4OS, radeon, OpenGL 4.5, pas de Vulkan) : sous Linux, OpenGL par
  sokol_gfx, rendu processeur en secours, journal du pilote, de GL_RENDERER et GL_VERSION.
  Tout programme GPU nouveau passe 30 min sous `bash gpu-test-2.sh 30 /chemin/GaiaVoyage`
  (fil Coordination) avant de tourner sans témoin.
