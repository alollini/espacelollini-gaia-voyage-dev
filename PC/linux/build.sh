#!/bin/bash
# GaiaVoyage — Linux (Q4OS et TDE, Debian, Ubuntu, Xfce, MATE, xscreensaver…) : installation, sans sudo.
# Mêmes commandes que sur le Mac :
#   bash ~/Téléchargements/GaiaVoyage/build.sh            -> vérifie le paquet et dit comment essayer
#   bash ~/Téléchargements/GaiaVoyage/build.sh installer  -> installe GaiaVoyage pour cet utilisateur :
#       ~/.local/share/espacelollini-gaiavoyage (programme, données, réglages, journal) ;
#       une entrée « GaiaVoyage » dans le menu des applications ;
#       l'économiseur auprès de ceux qui sont présents : TDE (kdesktop), MATE, Xfce, xscreensaver ;
#       une seule question : faire de GaiaVoyage l'économiseur actif, et l'essayer.
# GNOME, KDE Plasma, Cinnamon, Wayland : leurs économiseurs n'acceptent pas de programmes extérieurs ; GaiaVoyage y
# reste une application (menu), à lancer quand on veut.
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
  echo "Pour installer l'économiseur : bash $ICI/build.sh installer"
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
  cp LISEZMOI.txt "$DEST"/ 2>/dev/null || true
fi
chmod +x "$DEST/GaiaVoyage"
PROG="$DEST/GaiaVoyage"
echo "Installé dans $DEST"

# ---------- 2. menu des applications
mkdir -p "$HOME/.local/share/applications"
cat > "$HOME/.local/share/applications/$ID.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=GaiaVoyage
Comment=Voyage parmi les étoiles de Gaia (ESA) — Espace Lollini
Comment[en]=Journey among the stars of Gaia (ESA) — Espace Lollini
Exec="$PROG"
Icon=preferences-desktop-screensaver
Terminal=false
Categories=Graphics;Education;Science;Astronomy;
EOF
echo "Menu des applications : GaiaVoyage"

# ---------- 3. économiseurs présents
TROUVES=""
# TDE (Q4OS) : un fichier .desktop dans le dossier des économiseurs de l'utilisateur.
# r25 (Mac Pro 2013 d'Alex : GaiaVoyage absent de la liste, écran figé puis mot de passe) :
#  - le dossier personnel de TDE est demandé à TDE (tde-config --localprefix) : il n'est pas toujours ~/.trinity,
#    et TDEHOME n'est pas toujours dans l'environnement du terminal ;
#  - pas de guillemets dans les lignes Exec (le verrou de TDE coupe la ligne aux espaces, sans lire les guillemets :
#    le programme restait introuvable) ; Encoding=UTF-8 ; texte en ASCII.
if [ -d /opt/trinity ] || command -v kdesktop_lock >/dev/null 2>&1; then
  TDEH=""
  for c in tde-config /opt/trinity/bin/tde-config kde-config; do
    if command -v "$c" >/dev/null 2>&1; then TDEH="$("$c" --localprefix 2>/dev/null)"; [ -n "$TDEH" ] && break; fi
  done
  TDEH="${TDEH%/}"
  [ -z "$TDEH" ] && TDEH="${TDEHOME:-$HOME/.trinity}"
  case "$PROG" in *" "*) echo "Attention : le chemin $PROG contient un espace, TDE ne saura pas le lancer." ;; esac
  for d in "$TDEH" "$HOME/.trinity"; do rm -f "$d/share/applnk/System/ScreenSavers/$ID.desktop"; done
  mkdir -p "$TDEH/share/applnk/System/ScreenSavers"
  cat > "$TDEH/share/applnk/System/ScreenSavers/$ID.desktop" <<EOF
[Desktop Entry]
Encoding=UTF-8
Exec=$PROG
Icon=tdescreensaver
Type=Application
TryExec=$PROG
Actions=InWindow;Root;Setup;
X-TDE-Category=OpenGL Screen Savers
X-KDE-Category=OpenGL Screen Savers
Name=GaiaVoyage
Comment=Voyage parmi les etoiles de Gaia (ESA) - Espace Lollini

[Desktop Action Setup]
Exec=$PROG -setup
Name=Setup...
Icon=tdescreensaver

[Desktop Action InWindow]
Exec=$PROG -window-id %w
Name=Display in Specified Window
NoDisplay=true

[Desktop Action Root]
Exec=$PROG -root
Name=Display in Root Window
NoDisplay=true
EOF
  TROUVES="$TROUVES tde"
  echo "Économiseur ajouté à TDE : $TDEH/share/applnk/System/ScreenSavers/$ID.desktop"
  echo "  (Centre de configuration > Apparence > Économiseur d'écran ; fermer puis rouvrir cette fenêtre)"
fi
# MATE et Xfce : un fichier .desktop de catégorie Screensaver (thème « screensavers-$ID »)
if command -v mate-screensaver >/dev/null 2>&1 || command -v xfce4-screensaver >/dev/null 2>&1; then
  mkdir -p "$HOME/.local/share/applications/screensavers"
  cat > "$HOME/.local/share/applications/screensavers/$ID.desktop" <<EOF
[Desktop Entry]
Name=GaiaVoyage
Comment=Voyage parmi les étoiles de Gaia (ESA) — Espace Lollini
Exec="$PROG" -root
TryExec=$PROG
StartupNotify=false
Terminal=false
Type=Application
Categories=Screensaver;
OnlyShowIn=MATE;XFCE;
EOF
  command -v mate-screensaver >/dev/null 2>&1 && TROUVES="$TROUVES mate"
  command -v xfce4-screensaver >/dev/null 2>&1 && TROUVES="$TROUVES xfce"
  echo "Économiseur ajouté à MATE / Xfce (préférences de l'économiseur d'écran)"
fi
# xscreensaver : une ligne dans la liste « programs » de ~/.xscreensaver (si ce fichier existe déjà)
if command -v xscreensaver >/dev/null 2>&1; then
  TROUVES="$TROUVES xscreensaver"
  if [ -f "$HOME/.xscreensaver" ] && ! grep -q "$PROG" "$HOME/.xscreensaver"; then
    cp "$HOME/.xscreensaver" "$HOME/.xscreensaver.avant-gaiavoyage"
    awk -v l="  \"GaiaVoyage\" $PROG -root \\\\n\\\\" '
      { print } /^programs:/ && !fait { print l; fait = 1 }' "$HOME/.xscreensaver.avant-gaiavoyage" > "$HOME/.xscreensaver"
    echo "Économiseur ajouté à xscreensaver (copie de l'ancien réglage : ~/.xscreensaver.avant-gaiavoyage)"
  elif [ ! -f "$HOME/.xscreensaver" ]; then
    echo "xscreensaver : ~/.xscreensaver n'existe pas encore ; il sera écrit si GaiaVoyage devient l'économiseur actif"
  fi
fi

# ---------- 4. une seule question
actif=""
pgrep -x kdesktop >/dev/null 2>&1 && case "$TROUVES" in *tde*) actif="tde" ;; esac
[ -z "$actif" ] && pgrep -x mate-screensaver >/dev/null 2>&1 && actif="mate"
[ -z "$actif" ] && pgrep -x xfce4-screensaver >/dev/null 2>&1 && actif="xfce"
[ -z "$actif" ] && pgrep -x xscreensaver >/dev/null 2>&1 && actif="xscreensaver"
if [ -z "$actif" ]; then
  [ -z "$TROUVES" ] && echo "Aucun économiseur qui accepte des programmes extérieurs ici (GNOME, Plasma, Wayland…) : GaiaVoyage reste une application."
  echo "Pour essayer : $PROG   (Échap pour quitter)"
  exit 0
fi
printf "Faire de GaiaVoyage l'économiseur actif (%s) et le lancer pour essai ? [O/n] " "$actif"
read -r rep || rep="n"
case "$rep" in n|N|non|Non|NON) echo "Rien de changé. Pour essayer : $PROG"; exit 0 ;; esac
case "$actif" in
  tde)
    W=""
    for c in kwriteconfig tdewriteconfig /opt/trinity/bin/kwriteconfig; do command -v "$c" >/dev/null 2>&1 && W="$c" && break; done
    if [ -n "$W" ]; then
      "$W" --file kdesktoprc --group ScreenSaver --key Saver "$ID.desktop"
      "$W" --file kdesktoprc --group ScreenSaver --key Enabled true
    else
      echo "kwriteconfig introuvable : choisir GaiaVoyage dans le Centre de configuration de TDE"
    fi
    dcop kdesktop KScreensaverIface configure >/dev/null 2>&1 || true ;;
  mate)
    gsettings set org.mate.screensaver mode "'single'" && gsettings set org.mate.screensaver themes "['screensavers-$ID']" \
      && gsettings set org.mate.screensaver idle-activation-enabled true || echo "Réglage refusé : choisir GaiaVoyage dans les préférences de l'économiseur" ;;
  xfce)
    xfconf-query -c xfce4-screensaver -p /saver/mode -n -t int -s 2 && \
      xfconf-query -c xfce4-screensaver -p /saver/themes/list -n -a -t string -s "screensavers-$ID" && \
      xfconf-query -c xfce4-screensaver -p /saver/enabled -n -t bool -s true || echo "Réglage refusé : choisir GaiaVoyage dans les préférences de l'économiseur" ;;
  xscreensaver)
    if [ ! -f "$HOME/.xscreensaver" ]; then
      printf 'mode:\t\tone\nselected:\t0\nprograms:\t\t\t\t\t\t\t\t      \\\n  "GaiaVoyage" %s -root \\n\n' "$PROG" > "$HOME/.xscreensaver"
    else
      sed -i -e 's/^mode:.*/mode:\t\tone/' -e 's/^selected:.*/selected:\t0/' "$HOME/.xscreensaver"
    fi
    xscreensaver-command -restart >/dev/null 2>&1 || true ;;
esac
echo "GaiaVoyage est l'économiseur actif. Essai de 30 secondes (Échap pour arrêter plus tôt)…"
"$PROG" --duree 30 || true
echo "Terminé. Journal : $DEST/journal.txt"
