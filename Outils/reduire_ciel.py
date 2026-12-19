#!/usr/bin/env python3
# GaiaVoyage — catalogue réduit (jeu MINIMAL) à partir de ciel.bin version 5. Même format, mêmes tables : seules des
# étoiles sont retirées, l'octree et les tables de chaque feuille sont refaits par le même code que preparer_donnees.py.
#
# Usage : python3 -I reduire_ciel.py ciel.bin destinations.txt sortie.bin [--mag 9] [--soleil 60] [--bulle 25]
#                                     [--absolue -4]
# Étoiles gardées (une seule suffit) :
#   - plus brillantes que --mag vues du Soleil (type Hipparcos, 9 par défaut) ;
#   - à moins de --soleil pc du Soleil (le départ du voyage) ;
#   - à moins de --bulle pc d'une destination de destinations.txt (étoile, nébuleuse, trou noir, amas) ;
#   - de magnitude absolue plus brillante que --absolue (les repères visibles de très loin) ;
#   - les « diffuses » (amas globulaires, galaxies en points) : elles ne sont pas des étoiles à choisir.
# La lumière des étoiles retirées est gardée dans la lueur de la feuille voisine (Voie lactée non éteinte).
# r23 : la table de luminosité du complément est celle de preparer_donnees.fonction_luminosite_r23 (M -5 à 17,5,
# géantes comprises) ; les règles ci-dessus sont répétées dans l'entrée « regles » du jeu (fabriquer_datasets.py),
# pour que le complément des applications comble ce qui a été retiré.
import sys, os, struct, math, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import apercu, preparer_donnees as pd

PC_PAR_AL = 1/3.26156

def destinations(chemin):
    pts = []
    for l in open(chemin, encoding='utf-8'):
        if l.startswith('#') or l.startswith('+') or ';' not in l: continue
        c = [x.strip() for x in l.split(';')]
        try: ra, dec, al = pd.hms(c[2]), pd.dms(c[3]), float(c[4])
        except Exception: continue
        pts.append((c[0], apercu.gal(ra, dec, al)/1.0))          # gal() rend des parsecs
    return pts

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ciel'); ap.add_argument('destinations'); ap.add_argument('sortie')
    ap.add_argument('--mag', type=float, default=9.0); ap.add_argument('--soleil', type=float, default=60.0)
    ap.add_argument('--bulle', type=float, default=25.0); ap.add_argument('--absolue', type=float, default=-4.0)
    a = ap.parse_args()
    b = open(a.ciel, 'rb').read()
    c = apercu.lire(a.ciel)
    ne, ng, ol, oe, og, of = struct.unpack_from('<IIIIII', b, 8)[0:6]
    _, ver, ne, ng, o_lut, o_e, o_g, o_fdl, rho, f_nb, lim, pbr, pfa = struct.unpack_from('<4sIIIIIIIfffff', b, 0)
    assert ver == 5, 'ciel.bin version 5 attendu'
    lut = np.frombuffer(b, '<f4', 256*4, o_lut).reshape(256, 4)
    fdl = np.frombuffer(b, '<f4', 64*4, o_fdl).reshape(64, 4)
    tout = apercu.decoder_v3(c['v3'])
    p = tout['p'].astype(np.float64); k = tout['k']
    M = (k & 0xFFFF).astype(np.float64)*0.001 - 20.0
    d = np.sqrt((p**2).sum(1))
    m_app = M + 5*np.log10(np.maximum(d, 1e-3)/10)
    dif = (k >> 31) != 0
    garde = (m_app <= a.mag) | (d <= a.soleil) | (M <= a.absolue) | dif
    n_regle = {'mag': int((m_app <= a.mag).sum()), 'soleil': int((d <= a.soleil).sum()),
               'absolue': int((M <= a.absolue).sum()), 'diffuses': int(dif.sum())}
    dest = destinations(a.destinations)
    for nom, q in dest:
        garde |= ((p - q)**2).sum(1) <= a.bulle**2
    n_b = int((garde & ~((m_app <= a.mag) | (d <= a.soleil) | (M <= a.absolue) | dif)).sum())
    print(f'catalogue : {len(p)} étoiles ; règles seules : {n_regle} ; bulles ({len(dest)} destinations, {a.bulle} pc) '
          f'en plus : {n_b} ; gardées : {int(garde.sum())} ({100*garde.mean():.1f} %)')
    fdl, rho, f_nb = pd.fonction_luminosite_r23()
    taille = pd.ecrire_ciel(a.sortie, tout[garde], c['ga'], lut, fdl, rho, f_nb, (lim, pbr, pfa), perdues=tout[~garde])
    print(f'{a.sortie} : {taille} octets')

if __name__ == '__main__': main()
