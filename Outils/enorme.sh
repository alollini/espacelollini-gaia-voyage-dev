#!/bin/bash
# GaiaVoyage — fabriquer ENORME.dataset (moins de 1 Go, environ 110 millions d'étoiles réelles de Gaia DR4).
#
# Une seule commande, à relancer telle quelle si elle est interrompue (elle reprend où elle en était) :
#     bash Outils/enorme.sh /Volumes/MonDisque/gaia
# Le dossier donné reçoit tout : les extraits du catalogue de l'ESA (13 Go environ), puis ENORME.dataset.
# Rien n'est installé dans le système : les modules Python (numpy, scipy, pyarrow, pillow, certifi) vont dans un
# dossier à part, affiché à la fin, qu'on peut jeter ensuite. Pas de sudo.
# Étapes : 1. modules Python ; 2. MEDIUM.dataset (pris à côté, sinon téléchargé de GitHub, 143 Mo) ;
#          3. Outils/enorme_extraire.py (lecture des colonnes utiles chez l'ESA, 80 Go transférés environ) ;
#          4. Outils/enorme_fabriquer.py (ENORME.dataset). Options de l'étape 4 : à la suite du dossier
#             (exemple : bash Outils/enorme.sh /Volumes/MonDisque/gaia --octets 950000000).
set -e
[ -n "$1" ] || { echo "usage : bash Outils/enorme.sh DOSSIER [options de enorme_fabriquer.py]"; exit 2; }
D="$1"; shift
ICI="$(cd "$(dirname "$0")" && pwd)"; RACINE="$(dirname "$ICI")"
mkdir -p "$D"
libre=$(df -Pk "$D" | awk 'NR==2 {print int($4/1048576)}')
echo "Dossier de travail : $D ($libre Go libres)"
[ "$libre" -ge 20 ] || { echo "Il faut 20 Go libres au moins."; exit 1; }

# 1. modules Python, dans un dossier à part
if [ "$(uname)" = Darwin ]; then V="$HOME/Library/Caches/GaiaVoyage/venv-enorme"; else V="$HOME/.cache/GaiaVoyage/venv-enorme"; fi
if [ ! -x "$V/bin/python3" ] || ! "$V/bin/python3" -c "import numpy, scipy, pyarrow, PIL, certifi" 2>/dev/null; then
    echo "Modules Python (numpy, scipy, pyarrow, pillow, certifi) dans $V ..."
    python3 -m venv "$V"
    "$V/bin/python3" -m pip install --quiet --upgrade pip
    "$V/bin/python3" -m pip install --quiet numpy scipy pyarrow pillow certifi
fi
PY="$V/bin/python3"
VEILLE=""; command -v caffeinate >/dev/null 2>&1 && VEILLE="caffeinate -i"      # Mac : pas de mise en veille

# 2. MEDIUM.dataset
M=""
for c in "$D/MEDIUM.dataset" "$RACINE/jeux/MEDIUM.dataset" "$RACINE/MEDIUM.dataset" "$RACINE/construit/GaiaVoyage/MEDIUM.dataset"; do
    [ -f "$c" ] && { M="$c"; break; }
done
if [ -z "$M" ]; then
    M="$D/MEDIUM.dataset"
    echo "Téléchargement de MEDIUM.dataset (143 Mo) ..."
    curl -L --fail -o "$M.partiel" https://github.com/alollini/espacelollini-gaia-voyage-dev/releases/download/donnees-2/MEDIUM.dataset
    mv "$M.partiel" "$M"
fi
echo "MEDIUM : $M"

# 3. extraits de Gaia DR4 (repris là où ils en étaient)
$VEILLE "$PY" -I "$ICI/enorme_extraire.py" "$D" ${ENORME_ESSAI:+--essai $ENORME_ESSAI}      # ENORME_ESSAI=12 : essai sur 12 fichiers

# 4. ENORME.dataset
$VEILLE "$PY" -I "$ICI/enorme_fabriquer.py" "$D" "$M" "$D/ENORME.dataset" "$@"
echo
echo "Fini : $D/ENORME.dataset"
echo "Pour l'essayer : le copier à côté de MEDIUM.dataset (dossier de l'application), puis choisir ENORME au lancement."
echo "On peut jeter ensuite : $D/extraits (à garder pour refaire le jeu sans rien retélécharger) et $V"
