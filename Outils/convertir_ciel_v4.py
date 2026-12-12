#!/usr/bin/env python3
# GaiaVoyage 0.11 — ciel.bin version 3 (8 octets par étoile, 129 Mo) -> version 4 (6 octets, 98 Mo), sans repasser
# par les catalogues d'origine : mêmes feuilles, mêmes tables, mêmes galaxies ; seules les étoiles sont recodées
# (positions sur 12 bits au lieu de 16, magnitude retrouvée d'après le rang dans la feuille ; voir
# preparer_donnees.py, « ciel.bin version 4 »). Vérifie ensuite que tout se relit comme avant.
#
# Usage : python3 convertir_ciel_v4.py <ciel.bin version 3> <ciel.bin version 4>
import sys, os, struct
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from preparer_donnees import emballer_v4, ecrire_blocs_v4

def main():
    b = open(sys.argv[1], 'rb').read()
    magie, ver, ne, ng, o_lut, o_e, o_g, o_fdl, rho, f_nb, lim, pbr, pfa, nf, o_f, o_t, o_ray, o_l, o_c, o_ce = \
        struct.unpack_from('<4sIIIIIIIfffffIIIIIII', b, 0)
    assert magie == b'GVOY' and ver == 3, 'il faut un ciel.bin de version 3'
    lut = np.frombuffer(b, np.float32, 256*4, o_lut)
    fdl = np.frombuffer(b, np.float32, 64*4, o_fdl)
    rayons = np.frombuffer(b, np.uint8, 512*64, o_ray)
    recs = np.frombuffer(b, np.float32, nf*8, o_f).reshape(nf, 8)
    tables = np.frombuffer(b, np.uint16, nf*32, o_t).reshape(nf, 32)
    lumieres = np.frombuffer(b, np.float32, nf*32, o_l).reshape(nf, 32)
    couleurs = np.frombuffer(b, np.uint8, nf*32, o_c).reshape(nf, 32)
    centres = np.frombuffer(b, np.float32, nf*4, o_ce).reshape(nf, 4)
    gal = np.frombuffer(b, np.dtype('V48'), ng, o_g)            # 48 octets par galaxie (len = nombre)
    m3 = np.frombuffer(b, np.uint32, ne*2, o_e).reshape(ne, 2)
    # recodage des étoiles : 16 bits -> 12 bits par axe (même repère de feuille)
    q16 = np.stack([m3[:, 0] & 0xFFFF, m3[:, 0] >> 16, m3[:, 1] & 0xFFFF], 1).astype(np.float64)
    q12 = np.clip(np.round(q16*(4095.0/65535.0)), 0, 4095).astype(np.uint32)
    m9 = (m3[:, 1] >> 16) & 0x1FF; c6 = (m3[:, 1] >> 25) & 0x3F; dif = m3[:, 1] >> 31
    mots = emballer_v4(q12, m9, c6, dif)
    taille = ecrire_blocs_v4(sys.argv[2], lut, fdl, rayons, recs, tables, lumieres, couleurs, centres, mots, gal,
                             rho, f_nb, (lim, pbr, pfa))
    print(f'{sys.argv[2]} : {taille:,} octets ({taille/2**20:.1f} Mio ; avant : {len(b):,})')
    # contrôle : magnitude retrouvée d'après le rang (comme le shader), couleur, drapeau, écart de position
    recu = recs.view(np.uint32)
    debut = recu[:, 4].astype(np.int64); n = recu[:, 5].astype(np.int64)
    feuille = np.repeat(np.arange(nf), n); rang = np.arange(ne) - np.repeat(debut, n)
    assert (np.repeat(debut, n) + rang == np.arange(ne)).all()
    j = np.empty(ne, np.int64)
    for a in range(0, ne, 2_000_000):                    # plus petit j tel que T[j] > rang (par paquets)
        z = slice(a, a + 2_000_000)
        j[z] = (tables[feuille[z]] <= rang[z, None]).sum(1)
    frac = mots[:, 0] >> 12
    m9b = np.where(j >= 1, 16*(3 + j) + frac, (frac << 2) + 2)
    c6b = ((mots[:, 1] >> 12) << 2) | ((mots[:, 2] >> 12) & 3)
    difb = (mots[:, 2] >> 14) & 1
    h = recs[feuille, 3].astype(np.float64)
    err = np.abs((q12/2047.5 - 1.0) - (q16/32767.5 - 1.0)).max(1)*h
    print('magnitudes identiques :', bool((m9b == m9).all()), ' couleurs :', bool((c6b == c6).all()),
          ' drapeaux :', bool((difb == dif).all()))
    print(f'écart de position : médiane {np.median(err)*1000:.2f} millièmes de pc, max {err.max():.3f} pc')

if __name__ == '__main__':
    main()
