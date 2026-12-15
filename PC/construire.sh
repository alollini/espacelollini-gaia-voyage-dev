#!/bin/bash
# GaiaVoyage (Windows, Linux) : construit le programme et son paquet (dossier GaiaVoyage prêt à être zippé).
#   bash PC/construire.sh linux   [dossier]   -> [dossier]/GaiaVoyage : programme Linux x86_64 (gcc, X11)
#   bash PC/construire.sh windows [dossier]   -> [dossier]/GaiaVoyage : GaiaVoyage.exe (MinGW-w64)
# Dossier par défaut : construit (à la racine du dépôt). Donnees/ciel.bin doit être là (branche « donnees »).
set -e
cd "$(dirname "$0")/.."
CIBLE="$1"
SORTIE="${2:-construit}"
P="$SORTIE/GaiaVoyage"
if [ ! -f Donnees/ciel.bin ]; then echo "Donnees/ciel.bin manque (branche « donnees »)"; exit 1; fi
python3 PC/embarquer.py
COMMUNS="PC/rendu.c PC/texte.c PC/commun.c PC/ciel.c PC/voyage.c PC/images.c"
OPTIONS="-std=gnu11 -O2 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -IPC -IPC/ext"
rm -rf "$P"
mkdir -p "$P/Donnees" "$P/Marque" "$P/polices"
case "$CIBLE" in
  linux)
    gcc $OPTIONS -o "$P/GaiaVoyage" PC/linux.c $COMMUNS -lX11 -ldl -lm
    cp PC/linux/build.sh "$P/"
    cp PC/LISEZMOI_PC.txt "$P/LISEZMOI.txt"
    ;;
  windows)
    x86_64-w64-mingw32-gcc $OPTIONS -municode -mwindows -D__USE_MINGW_ANSI_STDIO=1 -o "$P/GaiaVoyage.exe" \
      PC/windows.c $COMMUNS -ld3d11 -ldxgi -ldxguid -lshell32 -lwinmm -lgdi32 -luser32 -static
    cp PC/windows/Installer.cmd "$P/"
    sed 's/$/\r/' PC/LISEZMOI_PC.txt > "$P/LISEZMOI.txt"          # fins de ligne de Windows
    ;;
  *) echo "usage : bash PC/construire.sh linux|windows [dossier]"; exit 1 ;;
esac
cp Donnees/ciel.bin Donnees/nebuleuses.bin Donnees/voie_lactee.png Donnees/halpha.png Donnees/centre_galactique.jpg \
   Donnees/centre_galactique.txt Donnees/apercu.jpg "$P/Donnees/"
cp Marque/ESA.otf "$P/Marque/"
cp PC/polices/Inter-Regular.otf PC/polices/OFL.txt "$P/polices/"
cp reglages.txt destinations.txt langues.txt "$P/"
echo "Paquet $CIBLE prêt : $P"
