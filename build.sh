#!/bin/bash
# GaiaVoyage — construction (outils de compilation d'Xcode). 0.8 : binaires universels (Apple Silicon et Intel).
# Apple Silicon : macOS 12 et plus récent. Intel (0.12) : on essaie macOS 10.15 (Catalina : Mac mini 2012) ; si les
# outils le refusent (Xcode 27 n'accepte plus en principe que macOS 12 à 27), macOS 12 et plus récent.
#   ./build.sh            -> GaiaVoyage.app (essai, plein écran) et GaiaVoyage.saver, dans ce dossier ; rien d'installé
#   ./build.sh installer  -> idem, puis installe l'économiseur dans ~/Library/Screen Savers et (r28, version publiée)
#                            l'app dans /Applications/GaiaVoyage
# Pas de projet Xcode : un seul appel au compilateur Swift par produit. Les shaders sont compilés au lancement.
# 0.20 : les versions publiées (GitHub, Releases) contiennent l'app et l'économiseur déjà construits (pas de dossier
# Sources) : ce script ne fait alors que les préparer (quarantaine du téléchargement retirée, signature locale) et,
# avec « installer », installer l'économiseur. Mêmes commandes qu'avant.
# Sur les machines de GitHub (workflow « build ») : GV_MAC=universel (Apple Silicon et Intel, macOS 12 et plus
# récent) ou GV_MAC=catalina (Intel seul, macOS 10.15 et plus récent : Mac mini 2012).
set -e
cd "$(dirname "$0")"

version_de() { defaults read "$1/Contents/Info" CFBundleShortVersionString 2>/dev/null || echo "?"; }

# r28 : l'app et ses fichiers dans /Applications/GaiaVoyage (ou ~/Applications si le compte n'est pas administrateur) ;
# les réglages précédents sont gardés à part. Les gros jeux de données : lien sur le même disque, sans place en plus.
installer_app() {
  D="/Applications/GaiaVoyage"
  if [ ! -w /Applications ]; then D="$HOME/Applications/GaiaVoyage"; fi
  mkdir -p "$D"
  if [ "$(pwd -P)" != "$(cd "$D" && pwd -P)" ]; then
    if [ -f "$D/reglages.txt" ] && ! cmp -s "$D/reglages.txt" reglages.txt; then cp "$D/reglages.txt" "$D/reglages.ancien.txt"; fi
    rm -rf "$D/GaiaVoyage.app"
    cp -R GaiaVoyage.app reglages.txt destinations.txt langues.txt LISEZMOI.txt "$D/"
    for j in ./*.dataset; do
      [ -f "$j" ] || continue
      ln -f "$j" "$D/" 2>/dev/null || cp "$j" "$D/"
    done
  fi
  echo "Application r$(version_de "$D/GaiaVoyage.app") : $D/GaiaVoyage.app"
}

installer_economiseur() {
  mkdir -p "$HOME/Library/Screen Savers"
  rm -rf "$HOME/Library/Screen Savers/GaiaVoyage.saver"
  cp -R GaiaVoyage.saver "$HOME/Library/Screen Savers/"
  # r23 : les jeux de données posés dans ce dossier (MEDIUM.dataset…) suivent l'économiseur : macOS ne le laisse
  # lire que dans son propre paquet. MINIMAL.dataset y est déjà.
  AJOUT=""
  for j in ./*.dataset; do
    [ -f "$j" ] || continue
    cp "$j" "$HOME/Library/Screen Savers/GaiaVoyage.saver/Contents/Resources/" && AJOUT="$AJOUT $(basename "$j")"
  done
  if [ -n "$AJOUT" ]; then
    codesign --force --sign - "$HOME/Library/Screen Savers/GaiaVoyage.saver" 2>/dev/null || true
    echo "Jeux de données copiés dans l'économiseur :$AJOUT"
  fi
  # macOS garde l'ancienne version en mémoire : on arrête les processus qui la retiennent (r28 : et les Préférences)
  killall "System Preferences" 2>/dev/null || true
  killall legacyScreenSaver 2>/dev/null || true
  killall WallpaperAgent 2>/dev/null || true
  echo "Économiseur r$(version_de "$HOME/Library/Screen Savers/GaiaVoyage.saver") : ~/Library/Screen Savers/GaiaVoyage.saver"
  echo "   À choisir dans Réglages Système (ou Préférences Système) > Économiseur d'écran : GaiaVoyage."
  # r28 : une copie installée « pour tous les utilisateurs » (double-clic sur le .saver) peut être prise à la place
  if [ -d "/Library/Screen Savers/GaiaVoyage.saver" ]; then
    echo "ATTENTION : une autre copie, r$(version_de "/Library/Screen Savers/GaiaVoyage.saver"), est installée pour tous les utilisateurs."
    echo "   La mettre à la corbeille (mot de passe demandé) : la fenêtre du Finder s'ouvre dessus."
    open -R "/Library/Screen Savers/GaiaVoyage.saver" 2>/dev/null || true
  fi
}

if [ ! -d Sources ]; then                       # version publiée : déjà construite
  for p in GaiaVoyage.app GaiaVoyage.saver; do
    if [ ! -d "$p" ]; then echo "$p manque dans ce dossier : télécharger à nouveau le zip de la version."; exit 1; fi
    xattr -cr "$p" 2>/dev/null || true         # retire la « quarantaine » héritée du zip téléchargé
    codesign --force --sign - "$p" 2>/dev/null || echo "   (signature locale impossible : sans gravité ici)"
  done
  if [ "$1" = "installer" ]; then
    installer_app
    installer_economiseur
    echo "Installé."
  else
    echo "Prêt (rien n'est installé). Pour essayer : double-cliquer sur GaiaVoyage.app (H ou ? : l'aide ; Q pour quitter)."
    V="$HOME/Library/Screen Savers/GaiaVoyage.saver"
    if [ -d "$V" ] && [ "$(version_de "$V")" != "$(version_de "$PWD/GaiaVoyage.saver")" ]; then
      echo "L'économiseur installé est encore la r$(version_de "$V") ; pour le remplacer : bash \"$PWD/build.sh\" installer"
    fi
  fi
  exit 0
fi
# r23 : les données ne sont plus dans l'app : elles sont dans des jeux à part (TEST, MINIMAL, MEDIUM.dataset : version
# « donnees-N » sur GitHub, ou Outils/fabriquer_datasets.py). MINIMAL.dataset (16 Mo) est mis dans l'app et dans
# l'économiseur s'il est dans le dossier jeux (ou ici) ; les autres se posent à côté de l'app.
MINIMAL=""
for j in jeux/MINIMAL.dataset ./MINIMAL.dataset; do if [ -z "$MINIMAL" ] && [ -f "$j" ]; then MINIMAL="$j"; fi; done
if [ -z "$MINIMAL" ]; then
  echo "ATTENTION : MINIMAL.dataset absent (dossier jeux) : l'app et l'économiseur seront sans jeu de données ;"
  echo "            en poser un à côté de l'app (version « donnees-N » sur GitHub)."
fi

OPTIONS="-O -swift-version 5 -module-name GaiaVoyage"
MIN="12.0"            # Apple Silicon
MIN_INTEL="10.15"     # Intel : 10.15 si les outils l'acceptent, sinon 12.0 (décidé au premier produit)
if [ "$GV_MAC" = "universel" ]; then MIN_INTEL="12.0"; fi

# compile $1 (fichiers) en $2 (sortie), options en plus dans $3 : une fois pour Apple Silicon, une fois pour Intel,
# puis réunit les deux (lipo). Si la partie Intel échoue, on garde la seule partie Apple Silicon (message affiché).
# 0.11 : les outils d'Apple (Xcode 27) n'ont plus, pour Intel, les petites bibliothèques qui corrigent les anciens
# moteurs Swift de macOS 12 (libswiftCompatibility56, …) ; la partie Intel s'en passe (rien de ce programme n'en
# dépend : ni tâches concurrentes, ni paquets de paramètres).
intel() {   # $1 fichiers, $2 sortie, $3 options, $4 version de macOS visée
  xcrun swiftc $OPTIONS $3 -runtime-compatibility-version none -target x86_64-apple-macos$4 $1 \
    -o "$2.x86_64" 2>/tmp/gaiavoyage_intel.txt
}
universel() {
  if [ "$GV_MAC" = "catalina" ]; then          # Intel seul, macOS 10.15
    if ! intel "$1" "$2" "$3" "10.15"; then head -n 40 /tmp/gaiavoyage_intel.txt; exit 1; fi
    mv "$2.x86_64" "$2"
    return
  fi
  xcrun swiftc $OPTIONS $3 -target arm64-apple-macos$MIN $1 -o "$2.arm64"
  ok=0
  if intel "$1" "$2" "$3" "$MIN_INTEL"; then ok=1
  elif [ "$MIN_INTEL" != "12.0" ]; then
    cp /tmp/gaiavoyage_intel.txt /tmp/gaiavoyage_catalina.txt          # pour comprendre le refus, si besoin
    MIN_INTEL="12.0"
    echo "   (Catalina refusé par ces outils : partie Intel pour macOS 12 et plus récent)"
    if intel "$1" "$2" "$3" "$MIN_INTEL"; then ok=1; fi
  fi
  if [ $ok = 1 ]; then
    lipo -create "$2.arm64" "$2.x86_64" -output "$2"
    rm -f "$2.arm64" "$2.x86_64"
  else
    echo "   (partie Intel impossible : Apple Silicon seulement. Raison, d'après le compilateur :)"
    # 0.10 : les lignes utiles de l'éditeur de liens (ld:, symboles manquants), pas seulement son résumé
    grep -E 'ld:|Undefined|undefined|not found|symbol|error:|^ +"' /tmp/gaiavoyage_intel.txt \
      | grep -v -E "link command failed|linker command failed" | head -n 8 | cut -c 1-200 | sed 's/^/      /'
    mv "$2.arm64" "$2"
  fi
}
COMMUNS="Sources/Reglages.swift Sources/Langue.swift Sources/Materiel.swift Sources/Images.swift Sources/Jeu.swift Sources/Ciel.swift Sources/Nebuleuses.swift Sources/Gaz.swift Sources/Voyage.swift Sources/Texte.swift Sources/Rendu.swift Sources/Bandeau.swift Sources/VueGaia.swift"
RESSOURCES="Sources/GaiaVoyage.metal destinations.txt langues.txt reglages.txt Donnees/nebules.bin $MINIMAL"

plist() {   # $1 = type (APPL ou BNDL), $2 = identifiant, $3 = classe principale
cat <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>GaiaVoyage</string>
  <key>CFBundleIconFile</key><string>GaiaVoyage</string>
  <key>CFBundleIdentifier</key><string>$2</string>
  <key>CFBundleName</key><string>GaiaVoyage</string>
  <key>CFBundlePackageType</key><string>$1</string>
  <key>CFBundleShortVersionString</key><string>40</string>
  <key>CFBundleVersion</key><string>40</string>
  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
  <key>LSMinimumSystemVersion</key><string>$MIN_INTEL</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSPrincipalClass</key><string>$3</string>
</dict></plist>
EOF
}

echo "1/2  App de test…"
rm -rf GaiaVoyage.app
mkdir -p GaiaVoyage.app/Contents/MacOS GaiaVoyage.app/Contents/Resources
universel "$COMMUNS Sources/Tournage.swift Sources/main.swift" GaiaVoyage.app/Contents/MacOS/GaiaVoyage ""
cp $RESSOURCES Marque/GaiaVoyage.icns GaiaVoyage.app/Contents/Resources/          # r40 : l'icône (Outils/faire_icone.py)
mkdir -p GaiaVoyage.app/Contents/Resources/Marque && cp Marque/logo1.png Marque/logo2.png GaiaVoyage.app/Contents/Resources/Marque/   # r26 : le logo en image, plus la police
plist APPL com.espacelollini.GaiaVoyage.essai NSApplication > GaiaVoyage.app/Contents/Info.plist
xattr -cr GaiaVoyage.app 2>/dev/null || true          # retire la « quarantaine » héritée d'un zip téléchargé
codesign --force --sign - GaiaVoyage.app 2>/dev/null || echo "   (signature locale impossible : sans gravité ici)"

echo "2/2  Économiseur d'écran…"
rm -rf GaiaVoyage.saver
mkdir -p GaiaVoyage.saver/Contents/MacOS GaiaVoyage.saver/Contents/Resources
universel "$COMMUNS Sources/Economiseur.swift" GaiaVoyage.saver/Contents/MacOS/GaiaVoyage "-emit-library"
cp $RESSOURCES Marque/GaiaVoyage.icns GaiaVoyage.saver/Contents/Resources/
cp Donnees/apercu.jpg GaiaVoyage.saver/Contents/Resources/   # vignette des Réglages Système (image fixe)
mkdir -p GaiaVoyage.saver/Contents/Resources/Marque && cp Marque/logo1.png Marque/logo2.png GaiaVoyage.saver/Contents/Resources/Marque/
plist BNDL com.espacelollini.GaiaVoyage GaiaVoyageView > GaiaVoyage.saver/Contents/Info.plist
xattr -cr GaiaVoyage.saver 2>/dev/null || true
codesign --force --sign - GaiaVoyage.saver 2>/dev/null || echo "   (signature locale impossible)"

if [ "$1" = "installer" ]; then installer_economiseur; fi
echo "Terminé. Pour essayer : double-cliquer sur GaiaVoyage.app (plein écran ; H ou ? : l'aide ; Q pour quitter)."
