#!/usr/bin/env python3
# GaiaVoyage 0.7 — voile H-alpha : image en fausses couleurs -> intensité sur un octet (Donnees/halpha.png ;
# 0.8 : PNG au lieu de WebP, lisible dès macOS 10.15).
#
# Usage : python3 preparer_halpha.py <image AllSky H-alpha (palette « hot »)> <sortie halpha.png>
#
# L'image fournie (composite WHAM-SHASSA-VTSS, Finkbeiner 2003) est en projection plate carrée galactique, l = 0
# au centre, longitudes croissantes vers la gauche : la même que la carte de la Voie lactée de Gaia (vérifié sur le
# Grand Nuage de Magellan). Sa palette « hot » monte d'abord le rouge (0 à 0,365), puis le vert (0,365 à 0,746),
# puis le bleu : on retrouve la valeur d'origine par t = 0,365 R + 0,381 V + 0,254 B. Le fond (t < 0,03) est mis à
# zéro ; un filtre médian 3 × 3 enlève les étoiles et le bruit de compression, un flou léger adoucit les bords.
# Le shader prend ensuite le carré de cette valeur : les régions HII ressortent, le voile diffus reste léger.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

def main():
    rgb = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.float32)/255
    t = 0.365*rgb[..., 0] + 0.381*rgb[..., 1] + 0.254*rgb[..., 2]
    t = ndimage.median_filter(t, size=3)
    t = ndimage.gaussian_filter(t, 0.8)
    v = np.clip((t - 0.03)/0.97, 0, 1)
    g = np.round(v*255).astype(np.uint8)
    Image.fromarray(np.stack([g, g, g], -1)).save(sys.argv[2], 'PNG', optimize=True)
    print(sys.argv[2], g.shape, 'moyenne', round(float(v.mean()), 4))

if __name__ == '__main__':
    main()
