#!/bin/bash
# Contrôle des types de Sources/*.swift sous Linux, sans Mac (r35 : la r34 ne se compilait pas sur Mac, personne ne l'avait vu).
#   bash Outils/essais_swift/verifier.sh /chemin/du/swift      (dossier décompressé de download.swift.org, 5.10.1 : usr/bin/swiftc)
# Rien d'affiché : tout est bon. Metal, MetalKit et simd sont imités ici (types seulement) : un oubli d'imitation se voit comme une
# erreur « cannot find... » ; l'ajouter. Pas contrôlés : ce qui touche à AppKit (Texte, Bandeau, VueGaia, main, Economiseur, Tournage, Images).
set -e
ICI="$(cd "$(dirname "$0")" && pwd)"; S="$1/usr/bin/swiftc"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; cd "$T"
echo 'import Foundation' > IOKit.swift; printf '@_exported import Foundation\n@_exported import Metal\n' > QuartzCore.swift; cp "$ICI"/{Metal,simd,MetalKit}.swift .
for m in simd Metal MetalKit QuartzCore IOKit; do "$S" -I. -emit-module -parse-as-library -module-name $m -o $m.swiftmodule $m.swift; done
mkdir v; for f in Rendu Ciel Voyage Jeu Reglages Langue Nebuleuses Gaz Materiel; do cp "$ICI/../../Sources/$f.swift" v/; done
python3 - <<'P'
s = open('v/Materiel.swift').read(); i = s.index('    private static func coeursRegistre'); j = s.index('\n    }\n', i)      # IOKit : pas imité
open('v/Materiel.swift', 'w').write(s[:i] + '    private static func coeursRegistre() -> Int { 0' + s[j:])
P
"$S" -typecheck -I. "$ICI/ombres.swift" v/*.swift 2>&1 | grep "error:" | sort -u || true
# r40 : en plus, les contrôles que -typecheck ne fait pas (un objet lu dans son init avant d'être prêt : le Mac de GitHub le refuse)
"$S" -emit-sil -wmo -module-name GaiaVoyage -I. "$ICI/ombres.swift" v/*.swift -o /dev/null 2>&1 | grep "error:" | sort -u || true
