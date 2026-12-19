#!/usr/bin/env python3
# GaiaVoyage — ENORME, étape 2 : fabriquer ENORME.dataset = MEDIUM.dataset + les étoiles réelles de Gaia DR4 les mieux
# mesurées (extraites par enorme_extraire.py), autant qu'il en tient sous la taille demandée (moins de 1 Go).
#
# Usage : python3 -I enorme_fabriquer.py DOSSIER MEDIUM.dataset ENORME.dataset [--octets 980000000] [--poe-min 8]
#
# - Tout MEDIUM est repris tel quel (étoiles, amas, galaxies, tables, cartes, nébuleuses) : mêmes astuces, 8 octets par
#   étoile (ciel-5), même code d'écriture (preparer_donnees.ecrire_ciel).
# - Étoiles ajoutées : erreur de parallaxe <= 1/poe-min, RUWE < 1,4, pas signalées « unreliable_astrometry » par l'ESA,
#   et pas déjà dans MEDIUM (même direction à 1" près et même éclat à 1,5 magnitude près). S'il y en a trop pour la
#   taille demandée, on garde les mieux mesurées (parallaxe/erreur la plus grande) ; le seuil obtenu est affiché et
#   inscrit dans le fichier (le complément des applications ne recrée pas les étoiles déjà là).
# - Mêmes conventions que MEDIUM (catalogue de Gaia Sky), vérifiées sur les étoiles communes : magnitude absolue
#   = G - extinction (ag) - 5 log(d/10) ; couleur B-V depuis la température (teff) ; distance = 1000/(parallaxe + zp),
#   zp (correction du zéro des parallaxes, 0,05 à 0,07 mas selon la zone du ciel) mesuré dans chaque fichier sur les
#   étoiles communes avec MEDIUM.
# Mémoire : environ 9 Go pour 113 millions d'étoiles. Dépendances : numpy, scipy, pillow.
import sys, os, struct, glob, time, argparse, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from scipy.spatial import cKDTree
import apercu, preparer_donnees as pd, faire_dataset as fd, fabriquer_datasets as fab
from importer_gaiasky import bv_de_teff

ZP_DEFAUT = 0.062                      # mas : médiane mesurée sur 12 zones du ciel (19 déc. 2026)
CORDE_1S = 4.848e-6                    # 1 seconde d'arc, en radians
BPRP_BV = ([-0.3, 0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 4.5],          # B-V selon BP-RP quand teff manque
           [-0.25, 0.10, 0.55, 0.79, 1.10, 1.48, 1.75, 1.91, 2.0])         # (médianes mesurées sur les étoiles à teff)
ETOILE = np.dtype([('p', '<f4', 3), ('k', '<u4')])

def convertir(E, zp):                  # extrait de l'ESA -> position (pc, repère galactique), magnitude absolue, B-V
    ra, de = np.radians(E['ad']), np.radians(E['dec'])
    with np.errstate(all='ignore'):      # numpy sur Mac (Accelerate) : faux avertissements du produit de matrices
        u = np.stack([np.cos(de)*np.cos(ra), np.cos(de)*np.sin(ra), np.sin(de)], 1) @ pd.A_G.T
    d = 1000.0/(E['plx'].astype(np.float64) + zp)
    ag = np.where(np.isfinite(E['ag']), E['ag'], 0.0)
    M = E['g'] - ag - 5*np.log10(d/10)
    te = E['teff']; bt = np.isfinite(te) & (te > 1500) & (te < 60000)
    bc = np.isfinite(E['bprp'])
    bv = np.where(bt, bv_de_teff(np.where(bt, te, 5800)),
                  np.where(bc, np.interp(np.where(bc, E['bprp'], 1.0), *BPRP_BV), np.interp(M, pd.MS_MV, pd.MS_BV)))
    return u, d, M, bv

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('dossier'); ap.add_argument('medium'); ap.add_argument('sortie')
    ap.add_argument('--octets', type=int, default=980_000_000); ap.add_argument('--poe-min', type=float, default=8.0)
    a = ap.parse_args(); t0 = time.time()
    tr = os.path.join(a.dossier, 'travail'); os.makedirs(tr, exist_ok=True)
    extraits = sorted(f for f in glob.glob(os.path.join(a.dossier, 'extraits', '*.npy')) if '.tmp' not in f)
    if not extraits: raise SystemExit('aucun extrait : lancer d\'abord enorme_extraire.py')

    # --- MEDIUM : ses entrées, ses étoiles
    nom, rev, taille_m, ents = fd.lire(a.medium)
    if nom != 'MEDIUM': raise SystemExit(f'{a.medium} : jeu {nom}, MEDIUM attendu')
    entrees = []
    with open(a.medium, 'rb') as f:
        for en, fmt, p, t, c in ents:
            if fd.crc32_fichier(f, p, t) != c: raise SystemExit(f'{a.medium} : entrée {en} abîmée (CRC)')
            f.seek(p); open(os.path.join(tr, en), 'wb').write(f.read(t)); entrees.append([en, fmt, os.path.join(tr, en)])
    t_ciel_m = next(t for en, fmt, p, t, c in ents if en == 'ciel')
    cm = os.path.join(tr, 'ciel'); b = open(cm, 'rb').read(128)
    _, ver, ne, ng, o_lut, o_e, o_g, o_fdl, rho, f_nb, lim, pbr, pfa = struct.unpack_from('<4sIIIIIIIfffff', b, 0)
    assert ver == 5, 'MEDIUM : ciel version 5 attendu'
    with open(cm, 'rb') as f:
        f.seek(o_lut); lut = np.frombuffer(f.read(256*16), '<f4').reshape(256, 4)
        f.seek(o_fdl); fdl = np.frombuffer(f.read(64*16), '<f4').reshape(64, 4)
    c = apercu.lire(cm); tout_m = apercu.decoder_v3(c['v3']); gal = c['ga'].copy(); del c
    n_m = len(tout_m)
    k = tout_m['k']; P = tout_m['p'].astype(np.float64); dm = np.sqrt((P**2).sum(1))
    ok = ((k >> 31) == 0) & (dm > 0)
    d_m = dm[ok]; app_m = (k[ok] & 0xFFFF)*0.001 - 20.0 + 5*np.log10(d_m/10)        # éclat vu du Soleil
    arbre = cKDTree(P[ok]/d_m[:, None]); del P, dm, k
    print(f'MEDIUM : {n_m:,} étoiles ; {len(extraits)} extraits de Gaia DR4 à lire', flush=True)

    # --- les extraits : étoiles nouvelles
    morceaux, poes = [], []; lues = communes = 0; zps = []
    for i, chemin in enumerate(extraits):
        E = np.load(chemin); lues += len(E)
        if len(E):
            u, _, _, _ = convertir(E, 0.0)
            dist, j = arbre.query(u, k=1, distance_upper_bound=CORDE_1S, workers=-1)
            vu = np.isfinite(dist); jj = np.where(vu, j, 0)
            ag = np.where(np.isfinite(E['ag']), E['ag'], 0.0)
            vu &= np.abs(app_m[jj] - (E['g'] - ag)) < 1.5
            communes += int(vu.sum())
            zp = ZP_DEFAUT
            if vu.sum() >= 30: zp = float(np.clip(np.median(1000.0/d_m[jj[vu]] - E['plx'][vu]), 0.03, 0.08))
            zps.append(zp)
            with np.errstate(invalid='ignore'):
                q = ~vu & (E['poe'] >= a.poe_min) & (E['ruwe'] < 1.4) & (E['douteux'] == 0)
            E = E[q]; u, d, M, bv = convertir(E, zp)
            q = np.isfinite(M) & (M > -10.0) & (M < 25.0) & (d < 1.0e6)
            r = np.empty(int(q.sum()), ETOILE)
            r['p'] = (u[q]*d[q, None]).astype(np.float32)
            r['k'] = np.clip(np.round((M[q] + 20.0)*1000.0), 0, 65535).astype(np.uint32) \
                     | (pd.indice_couleur(np.clip(bv[q], pd.BV_MIN, pd.BV_MAX)) << 16)
            morceaux.append(r); poes.append(E['poe'][q].astype(np.float32))
        if (i + 1) % 100 == 0 or i + 1 == len(extraits):
            print(f'  {i + 1}/{len(extraits)} extraits ; {lues/1e6:.0f} M lues, {communes/1e6:.1f} M déjà dans MEDIUM, '
                  f'{sum(len(x) for x in poes)/1e6:.1f} M nouvelles ; {(time.time() - t0)/60:.0f} min', flush=True)
    del arbre, d_m, app_m
    poe = np.concatenate(poes); del poes
    n_dispo = len(poe)
    print(f'zéro des parallaxes : médiane {np.median(zps):.4f} mas (de {min(zps):.4f} à {max(zps):.4f} selon la zone)')

    # --- combien en garder : taille visée ; puis écriture, et on recommence avec un peu moins si c'est trop gros
    autres = taille_m - t_ciel_m + 4096
    par_etoile = t_ciel_m/n_m                                  # 8 octets + la part des feuilles de l'octree
    n_new = min(n_dispo, int((a.octets - autres)/par_etoile) - n_m)
    if n_new <= 0: raise SystemExit('taille demandée trop petite : MEDIUM n\'y tient pas')
    ordre = np.argsort(-poe, kind='stable')                    # les mieux mesurées d'abord
    ce = os.path.join(tr, 'ciel_enorme.bin')
    for essai in range(4):
        seuil = float(poe[ordre[n_new - 1]])
        garde = np.zeros(n_dispo, bool); garde[ordre[:n_new]] = True
        tout = np.empty(n_m + n_new, ETOILE); tout[:n_m] = tout_m; pos = n_m; x = 0
        for r in morceaux:
            g = r[garde[x:x + len(r)]]; tout[pos:pos + len(g)] = g; pos += len(g); x += len(r)
        assert pos == len(tout)
        print(f'écriture du ciel : {len(tout):,} étoiles (MEDIUM {n_m:,} + {n_new:,} nouvelles, parallaxe/erreur >= '
              f'{seuil:.1f}) ; {(time.time() - t0)/60:.0f} min', flush=True)
        taille_ciel = pd.ecrire_ciel(ce, tout, gal, lut, fdl, rho, f_nb, (lim, pbr, max(pfa, 1.0/seuil)))
        del tout
        total = autres + taille_ciel
        if total <= a.octets: break
        n_new -= int((total - a.octets)/8) + 100_000
        print(f'  {total:,} octets : trop ; on recommence avec {n_new:,} étoiles nouvelles', flush=True)
    else: raise SystemExit('taille demandée impossible à tenir')

    # --- le jeu : les entrées de MEDIUM, avec les règles d'ENORME et le nouveau ciel
    reg = os.path.join(tr, 'regles_enorme.txt'); fab.ecrire_regles(reg, 'ENORME', [])
    for e in entrees:
        if e[0] == 'regles': e[2] = reg
        if e[0] == 'ciel': e[2] = ce
    taille = fd.faire(a.sortie, 'ENORME', rev, [tuple(e) for e in entrees])
    nom, rev2, t2, ents2 = fd.lire(a.sortie)
    with open(a.sortie, 'rb') as f:
        for en, fmt, p, t, c in ents2:
            if fd.crc32_fichier(f, p, t) != c: raise SystemExit(f'{a.sortie} : entrée {en} mal écrite (CRC)')
    assert taille == os.path.getsize(a.sortie) <= a.octets
    shutil.rmtree(tr)
    print(f'{a.sortie} : {taille:,} octets ({taille/1e6:.0f} Mo), révision {rev}, {n_m + n_new:,} étoiles dont '
          f'{n_new:,} ajoutées (sur {n_dispo:,} possibles au seuil {a.poe_min:g}) ; erreur de parallaxe des ajoutées '
          f'<= {100/seuil:.1f} % ; contrôles CRC ok ; {(time.time() - t0)/60:.0f} min')

if __name__ == '__main__': main()
