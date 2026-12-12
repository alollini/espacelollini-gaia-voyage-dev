#!/bin/bash
# GaiaVoyage — construction (outils de compilation d'Xcode). 0.8 : binaires universels (Apple Silicon et Intel),
# pour macOS 12 (Monterey) et plus récent : c'est le plus ancien que vise encore Xcode 27.
#   ./build.sh            -> GaiaVoyage.app (essai, plein écran) et GaiaVoyage.saver, dans ce dossier
#   ./build.sh installer  -> idem, puis installe l'économiseur dans ~/Library/Screen Savers
# Pas de projet Xcode : un seul appel au compilateur Swift par produit. Les shaders sont compilés au lancement.
set -e
cd "$(dirname "$0")"

OPTIONS="-O -swift-version 5 -module-name GaiaVoyage"
MIN="12.0"

# compile $1 (fichiers) en $2 (sortie), options en plus dans $3 : une fois pour Apple Silicon, une fois pour Intel,
# puis réunit les deux (lipo). Si la partie Intel échoue, on garde la seule partie Apple Silicon (message affiché).
# 0.11 : les outils d'Apple (Xcode 27) n'ont plus, pour Intel, les petites bibliothèques qui corrigent les anciens
# moteurs Swift de macOS 12 (libswiftCompatibility56, …) ; la partie Intel s'en passe (rien de ce programme n'en
# dépend : ni tâches concurrentes, ni paquets de paramètres).
universel() {
  xcrun swiftc $OPTIONS $3 -target arm64-apple-macos$MIN $1 -o "$2.arm64"
  if xcrun swiftc $OPTIONS $3 -runtime-compatibility-version none -target x86_64-apple-macos$MIN $1 \
       -o "$2.x86_64" 2>/tmp/gaiavoyage_intel.txt; then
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
COMMUNS="Sources/Reglages.swift Sources/Langue.swift Sources/Materiel.swift Sources/Images.swift Sources/Ciel.swift Sources/Nebuleuses.swift Sources/Voyage.swift Sources/Texte.swift Sources/Rendu.swift Sources/Bandeau.swift Sources/VueGaia.swift"
RESSOURCES="Sources/GaiaVoyage.metal Donnees/ciel.bin Donnees/nebuleuses.bin Donnees/voie_lactee.webp Donnees/halpha.png Donnees/centre_galactique.jpg Donnees/centre_galactique.txt destinations.txt langues.txt reglages.txt"

plist() {   # $1 = type (APPL ou BNDL), $2 = identifiant, $3 = classe principale
cat <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>GaiaVoyage</string>
  <key>CFBundleIdentifier</key><string>$2</string>
  <key>CFBundleName</key><string>GaiaVoyage</string>
  <key>CFBundlePackageType</key><string>$1</string>
  <key>CFBundleShortVersionString</key><string>0.11</string>
  <key>CFBundleVersion</key><string>11</string>
  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
  <key>LSMinimumSystemVersion</key><string>$MIN</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSPrincipalClass</key><string>$3</string>
</dict></plist>
EOF
}

echo "1/2  App de test…"
rm -rf GaiaVoyage.app
mkdir -p GaiaVoyage.app/Contents/MacOS GaiaVoyage.app/Contents/Resources
universel "$COMMUNS Sources/main.swift" GaiaVoyage.app/Contents/MacOS/GaiaVoyage ""
cp $RESSOURCES GaiaVoyage.app/Contents/Resources/
if [ -d Marque ]; then cp -R Marque GaiaVoyage.app/Contents/Resources/; fi   # logo et police de l'ESA
plist APPL com.espacelollini.GaiaVoyage.essai NSApplication > GaiaVoyage.app/Contents/Info.plist
xattr -cr GaiaVoyage.app 2>/dev/null || true          # retire la « quarantaine » héritée d'un zip téléchargé
codesign --force --sign - GaiaVoyage.app 2>/dev/null || echo "   (signature locale impossible : sans gravité ici)"

echo "2/2  Économiseur d'écran…"
rm -rf GaiaVoyage.saver
mkdir -p GaiaVoyage.saver/Contents/MacOS GaiaVoyage.saver/Contents/Resources
universel "$COMMUNS Sources/Economiseur.swift" GaiaVoyage.saver/Contents/MacOS/GaiaVoyage "-emit-library"
cp $RESSOURCES GaiaVoyage.saver/Contents/Resources/
cp Donnees/apercu.jpg GaiaVoyage.saver/Contents/Resources/   # vignette des Réglages Système (image fixe)
if [ -d Marque ]; then cp -R Marque GaiaVoyage.saver/Contents/Resources/; fi
plist BNDL com.espacelollini.GaiaVoyage GaiaVoyageView > GaiaVoyage.saver/Contents/Info.plist
xattr -cr GaiaVoyage.saver 2>/dev/null || true
codesign --force --sign - GaiaVoyage.saver 2>/dev/null || echo "   (signature locale impossible)"

if [ "$1" = "installer" ]; then
  mkdir -p "$HOME/Library/Screen Savers"
  rm -rf "$HOME/Library/Screen Savers/GaiaVoyage.saver"
  cp -R GaiaVoyage.saver "$HOME/Library/Screen Savers/"
  # macOS garde l'ancienne version en mémoire : on arrête les deux processus qui la retiennent
  killall legacyScreenSaver 2>/dev/null || true
  killall WallpaperAgent 2>/dev/null || true
  echo "Installé. Réglages Système > Économiseur d'écran : GaiaVoyage (rubrique « Autres »)."
fi
echo "Terminé. Pour essayer : double-cliquer sur GaiaVoyage.app (plein écran ; H ou ? : l'aide ; Q pour quitter)."
