#!/bin/bash
# GaiaVoyage — noyau portable : construction sous Linux (0.13).
#   ./construire.sh linux     -> banc_linux (essai sans fenêtre : journal et images PPM)
#   ./construire.sh sonde     -> sonde_linux (la sonde sans fenêtre : ./sonde_linux dossier secondes)
#   ./construire.sh windows   -> GaiaVoyage-banc.exe (Windows 10/11, x86-64), sans bibliothèque C :
#                                clang et lld (paquets clang et lld de Debian/Ubuntu), rien d'autre
# Mac OS 9 : voir mac9/CMakeLists.txt (chaîne Retro68 ; cibles GaiaBanc et GaiaSonde).
set -e
cd "$(dirname "$0")"
NOYAU="maths.c noyau.c banc.c"
case "$1" in
  linux)
    gcc -O2 -std=c99 -Wall -Wextra -Wno-unused-parameter $NOYAU linux/main_linux.c -o banc_linux
    echo "banc_linux construit" ;;
  sonde)
    gcc -O2 -std=gnu99 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter maths.c noyau.c monde.c sonde.c linux/main_sonde_linux.c -o sonde_linux -lm
    echo "sonde_linux construit" ;;
  windows)
    T=$(mktemp -d)
    for d in kernel32 user32 gdi32; do llvm-dlltool -m i386:x86-64 -d windows/$d.def -l $T/$d.lib; done
    for f in $NOYAU windows/main_win32.c; do
      clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -mno-stack-arg-probe \
        -fno-asynchronous-unwind-tables -Wall -Wno-unused-parameter -Wno-incompatible-library-redeclaration \
        -c $f -o $T/$(basename $f .c).obj
    done
    lld-link /nologo /subsystem:windows /entry:Demarrage /nodefaultlib /opt:ref /out:GaiaVoyage-banc.exe \
      $T/*.obj $T/kernel32.lib $T/user32.lib $T/gdi32.lib
    rm -rf $T
    echo "GaiaVoyage-banc.exe construit ($(stat -c %s GaiaVoyage-banc.exe) octets)" ;;
  *) echo "usage : ./construire.sh linux | sonde | windows" ;;
esac
