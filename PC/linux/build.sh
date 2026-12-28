#!/bin/bash
# GaiaVoyage — Linux (Q4OS et TDE, Debian, Ubuntu, Xfce, MATE…) : installation de l'application, sans sudo.
# Mêmes commandes que sur le Mac :
#   bash ~/Téléchargements/GaiaVoyage/build.sh            -> vérifie le paquet et dit comment essayer
#   bash ~/Téléchargements/GaiaVoyage/build.sh installer  -> installe GaiaVoyage pour cet utilisateur :
#       ~/.local/share/espacelollini-gaiavoyage (programme, données, réglages, journal) ;
#       une entrée « GaiaVoyage » dans le menu des applications.
# r27 : sous Linux, GaiaVoyage est une application (menu), à lancer quand on veut ; plus d'économiseur d'écran.
set -e
cd "$(dirname "$0")"
ICI="$(pwd)"
DEST="$HOME/.local/share/espacelollini-gaiavoyage"
ID="espacelollini-gaiavoyage"

# r23 : les données sont dans des jeux à part (MINIMAL.dataset est dans le paquet ; MEDIUM.dataset, 143 Mo, se
# télécharge à part et se pose dans ce dossier : il est alors installé lui aussi)
if [ ! -x ./GaiaVoyage ] || ! ls ./*.dataset > /dev/null 2>&1; then
  echo "Paquet incomplet (GaiaVoyage ou MINIMAL.dataset manque) : télécharger à nouveau la version Linux."
  exit 1
fi
if [ "$1" != "installer" ]; then
  echo "GaiaVoyage $(./GaiaVoyage --version 2>/dev/null | cut -d' ' -f2) pour Linux, prêt."
  echo "Pour essayer : $ICI/GaiaVoyage   (plein écran ; H ou ? : l'aide ; Échap pour quitter)"
  echo "Pour installer l'application (menu) : bash $ICI/build.sh installer"
  exit 0
fi

# ---------- 1. copie (les réglages précédents sont gardés à part : reglages.ancien.txt)
mkdir -p "$DEST"
if [ "$ICI" != "$DEST" ]; then
  if [ -f "$DEST/reglages.txt" ] && ! cmp -s "$DEST/reglages.txt" reglages.txt; then
    cp "$DEST/reglages.txt" "$DEST/reglages.ancien.txt"
  fi
  rm -f "$DEST/Donnees/ciel.bin" "$DEST/Donnees/nebuleuses.bin" "$DEST/Donnees/voie_lactee.png" "$DEST/Donnees/halpha.png" \
        "$DEST/Donnees/centre_galactique.jpg" "$DEST/Donnees/centre_galactique.txt"      # données d'avant r23 (140 Mo)
  cp -R GaiaVoyage Donnees Marque polices reglages.txt destinations.txt langues.txt build.sh ./*.dataset "$DEST"/
  cp GaiaVoyage.png "$DEST"/ 2>/dev/null || true          # r40 : l'icône
  cp LISEZMOI.txt "$DEST"/ 2>/dev/null || true
fi
chmod +x "$DEST/GaiaVoyage"
PROG="$DEST/GaiaVoyage"
echo "Installé dans $DEST"

# ---------- 2. menu des applications
mkdir -p "$HOME/.local/share/applications"
ICONE="applications-science"; [ -f "$DEST/GaiaVoyage.png" ] && ICONE="$DEST/GaiaVoyage.png"
cat > "$HOME/.local/share/applications/$ID.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=GaiaVoyage
Comment=Voyage parmi les étoiles de Gaia (ESA) — Espace Lollini
Comment[en]=Journey among the stars of Gaia (ESA) — Espace Lollini
Exec="$PROG"
Icon=$ICONE
Terminal=false
Categories=Graphics;Education;Science;Astronomy;
EOF
echo "Menu des applications : GaiaVoyage"

# ---------- 3. r27 : sous Linux, GaiaVoyage est une application, pas un économiseur d'écran (décision d'Alex,
# 21 déc. 2026). Ce que les versions d'avant avaient inscrit auprès des économiseurs de TDE, MATE et Xfce est ôté.
TDEH="$(tde-config --localprefix 2>/dev/null || true)"
for d in "$TDEH" "$HOME/.trinity"; do
  [ -n "$d" ] && rm -f "$d/share/applnk/System/ScreenSavers/$ID.desktop"
done
rm -f "$HOME/.local/share/applications/screensavers/$ID.desktop"
if [ -f "$HOME/.xscreensaver" ] && grep -q "$PROG" "$HOME/.xscreensaver"; then
  echo "xscreensaver : une ligne GaiaVoyage reste dans ~/.xscreensaver (l'ancien réglage : ~/.xscreensaver.avant-gaiavoyage)."
fi
echo "Pour lancer : menu des applications, ou $PROG   (plein écran ; H ou ? : l'aide ; Échap pour quitter)"
