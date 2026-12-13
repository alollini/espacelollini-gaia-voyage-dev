#!/usr/bin/env python3
# GaiaVoyage 0.12 — données réduites pour les machines modestes (noyau portable en C : Mac OS 9, Windows, Linux).
#
# Usage : python3 -I preparer_petit.py <ciel.bin> <voie_lactee.png> <GaiaPetit.bin> [--k 16]
#
# À partir du catalogue complet (ciel.bin version 5) : dans chaque feuille de l'octree, ses K étoiles les plus
# brillantes (elles y sont déjà rangées ainsi), et la lumière de toutes les autres réunie en une lueur ; la carte
# de la Voie lactée réduite à 1 024 × 512. Tout en un seul fichier (petit-boutiste, lu octet par octet par le noyau :
# il marche aussi sur les processeurs gros-boutistes, PowerPC).
#
# GaiaPetit.bin, version 1 :
#   en-tête (64 octets) : « GVPT », version, nf, ne, K, position de la table des couleurs, des feuilles, des étoiles,
#     de la carte, largeur et hauteur de la carte (16 bits chacune), puis réservé
#   couleurs : 256 × 3 flottants (lumière linéaire, luminance 1), comme ciel.bin
#   feuilles : 48 octets : centre (3 flottants), demi-côté, centre des étoiles (3 flottants), dispersion, première
#     étoile (32 bits), nombre d'étoiles gardées (16 bits), drapeaux (16 bits : 1 = étoiles diffuses), lumière des
#     étoiles non gardées (10^(-0,4 M), vues à 10 pc), leur couleur (octet), 3 octets libres
#   étoiles : 8 octets : x, y, z (16 bits signés : position relative au centre de la feuille × 32 767 / demi-côté),
#     magnitude absolue (octet : M = -14 + m/8), couleur (octet : indice dans la table)
#   carte : largeur × hauteur × 3 octets, même codage que voie_lactee (racine 4e de la lumière), ligne 0 = pôle nord
#     galactique, colonne 0 = longitude 180°
import sys, os, struct, argparse
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apercu

ap = argparse.ArgumentParser()
ap.add_argument('ciel'); ap.add_argument('carte'); ap.add_argument('sortie')
ap.add_argument('--k', type=int, default=16)
ap.add_argument('--largeur', type=int, default=1024)
a = ap.parse_args()

c = apercu.lire(a.ciel); v = c['v3']
assert v['ver'] == 5, 'ciel.bin version 5 attendu'
et = apercu.decoder_v3(v)
rec, recu = v['rec'], v['recu']
nf = v['nf']; K = a.k
debut = recu[:, 4].astype(np.int64); nb = recu[:, 5].astype(np.int64); dif = (recu[:, 6] & 1).astype(np.uint16)
M = (et['k'] & 0xFFFF).astype(np.float64)*0.001 - 20.0
col = ((et['k'] >> 16) & 0xFF).astype(np.uint8)
L = 10.0**(-0.4*M)
garde = np.minimum(nb, K)
ne = int(garde.sum())
feuilles = np.zeros(nf, dtype=[('c', '<f4', 3), ('h', '<f4'), ('ce', '<f4', 3), ('disp', '<f4'), ('debut', '<u4'),
                               ('n', '<u2'), ('drap', '<u2'), ('lrest', '<f4'), ('crest', 'u1'), ('libre', 'u1', 3)])
etoiles = np.zeros(ne, dtype=[('q', '<i2', 3), ('m', 'u1'), ('c', 'u1')])
o = 0
for f in range(nf):
    a0, n, g = int(debut[f]), int(nb[f]), int(garde[f])
    cf = rec[f, :3].astype(np.float64); h = float(rec[f, 3])
    p = et['p'][a0:a0 + g].astype(np.float64)
    etoiles['q'][o:o + g] = np.clip(np.round((p - cf)/h*32767.0), -32767, 32767)
    etoiles['m'][o:o + g] = np.clip(np.round((M[a0:a0 + g] + 14.0)*8.0), 0, 255)
    etoiles['c'][o:o + g] = col[a0:a0 + g]
    reste = slice(a0 + g, a0 + n)
    lr = float(L[reste].sum())
    feuilles[f]['c'] = cf; feuilles[f]['h'] = h
    feuilles[f]['ce'] = v['Ce'][f, :3]; feuilles[f]['disp'] = v['Ce'][f, 3]
    feuilles[f]['debut'] = o; feuilles[f]['n'] = g; feuilles[f]['drap'] = dif[f]
    feuilles[f]['lrest'] = lr
    feuilles[f]['crest'] = int(np.clip(round(float((L[reste]*col[reste]).sum())/lr), 0, 255)) if lr > 0 else 130
    o += g

# carte : lumière moyenne (racine 4e décodée, moyennée, réencodée), à la largeur voulue (hauteur = moitié)
from PIL import Image
import cv2
t = np.asarray(Image.open(a.carte).convert('RGB')).astype(np.float32)/255.0
lin = t**4
W = a.largeur; H = W//2
petit = cv2.resize(lin, (W, H), interpolation=cv2.INTER_AREA)
carte = np.clip(np.round(petit**0.25*255.0), 0, 255).astype(np.uint8)

lut = c['lut'].astype('<f4')                      # 256 × 3
o_lut = 64; o_f = o_lut + lut.nbytes; o_e = o_f + feuilles.nbytes; o_c = o_e + etoiles.nbytes
entete = bytearray(64)
struct.pack_into('<4sIIIIIIIIHH', entete, 0, b'GVPT', 1, nf, ne, K, o_lut, o_f, o_e, o_c, W, H)
with open(a.sortie, 'wb') as fs:
    for b in (entete, lut.tobytes(), feuilles.tobytes(), etoiles.tobytes(), carte.tobytes()):
        fs.write(b)
print(f'{a.sortie} : {nf} feuilles, {ne} étoiles (K = {K}), carte {W} × {H} ; '
      f'{os.path.getsize(a.sortie)/1e6:.1f} Mo')
