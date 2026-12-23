# GaiaVoyage — essais des shaders sur processeur (sans Mac) : Sources/GaiaVoyage.metal -> gv_exec.cpp, du C++ qui
# s'exécute avec metal_exec.h (bibliothèque Metal imitée, vecteurs de clang). Ensuite :
#   python3 convertir.py && clang++ -O2 -std=c++17 -w -I. essai.cpp -o essai && ./essai
# essai.cpp dessine un disque éclipsé, le compagnon d'un trou noir et des reflets d'objectif (images .ppm).
# 0.16 : apercu.cpp (approche d'une étoile, toutes les passes, paramètres comme Rendu.swift) et apercu_tn.cpp
# (trou noir actif, traînée cuivrée, compagnon) : même commande, avec leur nom.
import re, os
ici = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(ici, '..', '..', 'Sources', 'GaiaVoyage.metal'), encoding='utf-8').read()
src = src[:src.index('struct SortieHors')]        # le tournage (sorties 8 et 16 bits) n'est pas essayé ici
src = src.replace('#include <metal_stdlib>', '#include "metal_exec.h"').replace('using namespace metal;', '')
src = re.sub(r'\b(constant|device|kernel|vertex|fragment|threadgroup|thread)\b(?=\s)', lambda m: ' ' * len(m.group(0)), src)
src = re.sub(r'\b(float|int|uint|half|packed_float)([234])\(', r'mk_\1\2(', src)
src = re.sub(r'(\d)h\b', r'\1f', src)
open(os.path.join(ici, 'gv_exec.cpp'), 'w', encoding='utf-8').write(src)
