#!/usr/bin/env python3
# GaiaVoyage — import d'un catalogue « LOD » de Gaia Sky (format binaire version 3) vers le format GaiaVoyage.
#
# Usage : python3 importer_gaiasky.py <dossier contenant metadata.bin et particles/> <hyglike_from_athyg_v32.csv.gz> <sortie.npz>
#
# Format des étoiles (gros-boutiste), déduit des fichiers eux-mêmes et de la documentation de la version 2 :
#   en-tête : int32 -1, int32 version (3), int32 nombre d'étoiles
#   par étoile : 3 × float64 position (unité interne = 1e9 m) ; 3 × float32 vitesse ; 3 × float32 mouvement propre
#                et vitesse radiale ; float32 magnitude apparente, absolue, couleur (RGBA tassée), taille ;
#                float32 température effective (K) ; int64 identifiant ; int32 longueur du nom ; nom en UTF-16.
# Les axes du repère de Gaia Sky ne sont pas documentés ici : on les ÉTALONNE sur les étoiles Hipparcos
# communes (« HIP n » dans les noms), par moindres carrés. Vérification : la matrice obtenue doit être une rotation.

import csv, gzip, math, os, sys, struct, re
import numpy as np

U_PAR_PC = 3.0856775814913673e16 / 1e9        # unités internes par parsec (1 u = 1e9 m)
A_G = np.array([[-0.0548755604162154, -0.8734370902348850, -0.4838350155487132],
                [ 0.4941094278755837, -0.4448296299600112,  0.7469822444972189],
                [-0.8676661490190047, -0.1980763734312015,  0.4559837761750669]])
FIXE = np.dtype([('p', '>f8', 3), ('v', '>f4', 3), ('pm', '>f4', 3), ('mapp', '>f4'), ('mabs', '>f4'),
                 ('coul', '>u4'), ('taille', '>f4'), ('teff', '>f4'), ('id', '>i8'), ('nlen', '>i4')])
assert FIXE.itemsize == 80
MOTIF_HIP = 'HIP '.encode('utf-16-be')

def lire_fichier(chemin):
    b = open(chemin, 'rb').read()
    tok, ver, n = struct.unpack_from('>iii', b, 0)
    if tok != -1 or ver != 3:
        raise SystemExit(f'{chemin} : version {ver} non prévue (token {tok})')
    offs = np.empty(n, np.int64); o = 12
    for i in range(n):                                   # les noms ont une longueur variable : on avance pas à pas
        offs[i] = o
        o += 80 + 2*int.from_bytes(b[o + 76:o + 80], 'big', signed=True)
    if o != len(b):
        raise SystemExit(f'{chemin} : taille incohérente ({o} au lieu de {len(b)})')
    brut = np.frombuffer(b, np.uint8)
    fixe = brut[offs[:, None] + np.arange(80)].copy().view(FIXE).ravel()
    # numéros HIP présents dans les noms (pour l'étalonnage seulement) : recherche directe dans les octets UTF-16
    hip = np.full(n, -1, np.int64)
    nl = fixe['nlen'].astype(np.int64)
    for i in np.nonzero(nl)[0]:
        o = int(offs[i]) + 80
        s = b[o:o + 2*int(nl[i])]
        k = s.find(MOTIF_HIP)
        if k >= 0 and k % 2 == 0:
            j, num = k + len(MOTIF_HIP), 0
            while j + 1 < len(s) and s[j] == 0 and 48 <= s[j + 1] <= 57:
                num = num*10 + s[j + 1] - 48; j += 2
            if num: hip[i] = num
    return fixe, hip

def bv_de_teff(T):
    # inverse de la relation de Ballesteros (2012) T(B-V) : racine positive d'un trinôme
    k = np.asarray(T, float)/4600.0
    a2, a1, a0 = k, 2.32*k - 2.0, 1.054*k - 2.32
    a = (-a1 + np.sqrt(np.maximum(a1*a1 - 4*a2*a0, 0)))/(2*a2)
    return np.clip(a/0.92, -0.4, 2.0)

def main():
    dossier, hyg, sortie = sys.argv[1], sys.argv[2], sys.argv[3]
    noms = sorted(f for f in os.listdir(os.path.join(dossier, 'particles')) if f.endswith('.bin'))
    morceaux, hips = [], []
    for i, f in enumerate(noms):
        fx, hp = lire_fichier(os.path.join(dossier, 'particles', f))
        morceaux.append(fx); hips.append(hp)
        if i % 200 == 0:
            print(f'  {i}/{len(noms)} fichiers', flush=True)
    t = np.concatenate(morceaux); hip = np.concatenate(hips)
    print(f'étoiles lues : {len(t):,}')

    # --- étalonnage des axes sur Hipparcos : unité interne -> ICRS
    ref = {}
    with gzip.open(hyg, 'rt', encoding='utf-8') as fh:
        for r in csv.DictReader(fh):
            if r['hip']:
                ra, de = math.radians(float(r['ra'])*15), math.radians(float(r['dec']))
                ref[int(r['hip'])] = (math.cos(de)*math.cos(ra), math.cos(de)*math.sin(ra), math.sin(de))
    sel = np.array([h in ref for h in hip])
    p = t['p'].astype(np.float64)
    u = p[sel]/np.linalg.norm(p[sel], axis=1, keepdims=True)
    v = np.array([ref[h] for h in hip[sel]])
    M, *_ = np.linalg.lstsq(u, v, rcond=None)           # v ≈ u · M
    R = M.T
    print('matrice d\'étalonnage (Gaia Sky -> ICRS) :\n', np.round(R, 4))
    ecart = np.degrees(np.arccos(np.clip(np.sum((u @ R.T)*v, axis=1), -1, 1)))
    print(f'  {sel.sum():,} étoiles HIP ; écart angulaire médian {np.median(ecart)*3600:.2f}", 99 % sous {np.quantile(ecart, 0.99)*3600:.1f}"')
    if np.abs(R @ R.T - np.eye(3)).max() > 1e-3:
        raise SystemExit('la matrice n\'est pas une rotation : format mal compris')
    R = np.round(R)                                      # une permutation d'axes, à signes près

    # --- conversion
    pos = (p @ R.T)/U_PAR_PC                             # ICRS, parsecs
    gal = pos @ A_G.T                                    # repère galactique du projet
    mabs = t['mabs'].astype(np.float64)
    teff = t['teff'].astype(np.float64)
    ok = np.isfinite(mabs) & np.isfinite(gal).all(axis=1) & (mabs > -10.0) & (mabs < 25.0)
    print(f'rejetées (magnitude absolue invraisemblable ou valeurs absentes) : {(~ok).sum():,}')
    # couleur : température si elle existe, sinon la couleur tassée de Gaia Sky (rapport bleu/rouge)
    bt = np.isfinite(teff) & (teff > 1500) & (teff < 60000)
    c = t['coul'].astype(np.uint32)
    r_, b_ = (c & 0xFF)/255.0, ((c >> 16) & 0xFF)/255.0
    bv_coul = np.clip(0.65 - 1.6*np.log(np.maximum(b_, 0.02)/np.maximum(r_, 0.02)), -0.4, 2.0)
    bv = np.where(bt, bv_de_teff(np.where(bt, teff, 5800)), bv_coul)
    print(f'couleur depuis la température : {bt[ok].mean():.1%} des étoiles')
    np.savez(sortie, gal=gal[ok].astype(np.float32), mabs=mabs[ok].astype(np.float32), bv=bv[ok].astype(np.float32),
             hip=hip[ok])
    d = np.linalg.norm(gal[ok], axis=1)
    print(f'gardées : {ok.sum():,} ; distance médiane {np.median(d):.0f} pc ; 90 % à moins de {np.quantile(d, 0.9):.0f} pc')
    print(f'moins de 100 pc : {(d < 100).sum():,} ; Mv > 9 (naines rouges surtout) : {(mabs[ok] > 9).sum():,}')

if __name__ == '__main__':
    main()
