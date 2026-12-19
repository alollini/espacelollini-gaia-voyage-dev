#!/usr/bin/env python3
# GaiaVoyage r23 — mesure, dans un catalogue ciel.bin (version 5), de la densité des étoiles par magnitude absolue
# et de la part de géantes rouges (B-V > 0,8), dans un cylindre centré sur le Soleil où le catalogue est complet
# pour les étoiles lumineuses. Sert à régler PHI_LUMINEUSES et GEANTES de preparer_donnees.py (table du complément).
# Usage : python3 -I mesurer_luminosite.py ciel.bin [rayon pc = 400] [demi-épaisseur pc = 60]
import sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apercu

c = apercu.lire(sys.argv[1]); et = apercu.decoder_v3(c['v3'])
Rm = float(sys.argv[2]) if len(sys.argv) > 2 else 400.0
zm = float(sys.argv[3]) if len(sys.argv) > 3 else 60.0
p = et['p'].astype(np.float64); k = et['k']
M = (k & 0xFFFF)/1000.0 - 20.0
bv = ((k >> 16) & 0xFF)/255*2.4 - 0.4
s = (np.hypot(p[:, 0], p[:, 1]) < Rm) & (np.abs(p[:, 2]) < zm) & ((k >> 31) == 0)
V = np.pi*Rm*Rm*2*zm
print(f'cylindre : rayon {Rm:.0f} pc, épaisseur {2*zm:.0f} pc, {int(s.sum())} étoiles')
print('   M        nombre   étoiles/pc³/mag   part B-V > 0,8   B-V médian (bleues, rouges)')
for m0 in np.arange(-7, 8, 1.0):
    t = s & (M >= m0) & (M < m0 + 1); n = int(t.sum())
    if not n: continue
    r = bv[t] > 0.8
    mb = np.median(bv[t][~r]) if (~r).any() else float('nan'); mr = np.median(bv[t][r]) if r.any() else float('nan')
    print(f'{m0:4.0f} à {m0 + 1:3.0f} {n:9d}   {n/V:.3e}        {r.mean():.2f}            {mb:5.2f}  {mr:5.2f}')
