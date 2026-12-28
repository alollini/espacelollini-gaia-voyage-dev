#!/bin/bash
# GaiaVoyage (Windows, Linux) : construit le programme et son paquet (dossier GaiaVoyage prêt à être zippé).
#   bash PC/construire.sh linux   [dossier] [jeux]  -> [dossier]/GaiaVoyage : programme Linux x86_64 (gcc, X11)
#   bash PC/construire.sh windows [dossier] [jeux]  -> [dossier]/GaiaVoyage : GaiaVoyage.exe (MinGW-w64)
# Dossier par défaut : construit (à la racine du dépôt).
# r23 : les données ne sont plus dans le paquet, sauf MINIMAL.dataset (16 Mo), pris dans le dossier [jeux] (par
# défaut : jeux, à la racine du dépôt ; fichiers de la version « donnees-N », ou faits par Outils/fabriquer_datasets.py).
# Les autres jeux (MEDIUM...) se posent à côté du programme.
set -e
cd "$(dirname "$0")/.."
CIBLE="$1"
SORTIE="${2:-construit}"
P="$SORTIE/GaiaVoyage"
JEUX="${3:-jeux}"
python3 PC/embarquer.py
COMMUNS="PC/rendu.c PC/texte.c PC/commun.c PC/gaz.c PC/ciel.c PC/jeu.c PC/voyage.c PC/images.c"
OPTIONS="-std=gnu11 -O2 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -IPC -IPC/ext"
rm -rf "$P"
mkdir -p "$P/Donnees" "$P/Marque" "$P/polices"
case "$CIBLE" in
  linux)
    gcc $OPTIONS -o "$P/GaiaVoyage" PC/linux.c $COMMUNS -lX11 -ldl -lm
    cp PC/linux/build.sh PC/linux/GaiaVoyage.png "$P/"          # r40 : l'icône du menu (Outils/faire_icone.py)
    cp PC/LISEZMOI_PC.txt "$P/LISEZMOI.txt"
    ;;
  windows)
    x86_64-w64-mingw32-windres -I PC/windows -O coff -o "$SORTIE/icone.res" PC/windows/GaiaVoyage.rc      # r40 : l'icône
    x86_64-w64-mingw32-gcc $OPTIONS -municode -mwindows -D__USE_MINGW_ANSI_STDIO=1 -o "$P/GaiaVoyage.exe" \
      PC/windows.c $COMMUNS "$SORTIE/icone.res" -ld3d11 -ldxgi -ldxguid -lshell32 -lwinmm -lgdi32 -luser32 -static
    rm -f "$SORTIE/icone.res"
    cp PC/windows/Installer.cmd "$P/"
    sed 's/$/\r/' PC/LISEZMOI_PC.txt > "$P/LISEZMOI.txt"          # fins de ligne de Windows
    ;;
  *) echo "usage : bash PC/construire.sh linux|windows [dossier]"; exit 1 ;;
esac
cp Donnees/nebules.bin "$P/Donnees/"                      # r34 : le gaz des nébuleuses (r36 : 343 Ko)
cp Donnees/apercu.jpg "$P/Donnees/"                       # vignette de l'aperçu des réglages (le reste : dans le jeu)
if [ -f "$JEUX/MINIMAL.dataset" ]; then cp "$JEUX/MINIMAL.dataset" "$P/"
else echo "ATTENTION : $JEUX/MINIMAL.dataset absent : paquet sans jeu de données (à poser à côté du programme)"; fi
cp Marque/logo1.png Marque/logo2.png "$P/Marque/"      # r26 : le logo en image, plus la police de l'ESA
cp PC/polices/Inter-Regular.otf PC/polices/OFL.txt "$P/polices/"
cp reglages.txt destinations.txt langues.txt "$P/"
echo "Paquet $CIBLE prêt : $P"
