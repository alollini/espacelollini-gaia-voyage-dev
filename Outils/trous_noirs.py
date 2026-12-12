#!/usr/bin/env python3
# GaiaVoyage 0.7 — trous noirs dormants de Gaia (DR4, Gaia Collaboration, Mazeh et al. 2026, table 1)
# -> Outils/destinations_trous_noirs.txt (lu par preparer_donnees.py, option --destinations-trous-noirs).
# Position : centre du pixel HEALPix de niveau 12 contenu dans l'identifiant Gaia (source_id // 2^35), à 0,9' près.
# Usage : python3 Outils/trous_noirs.py     (pip install astropy-healpix)
import math
from astropy_healpix import HEALPix
import astropy.units as u
hp = HEALPix(nside=4096, order='nested')
# nom, source_id, parallaxe (mas), période (j), masse du trou (M☉), masse du compagnon, BP-RP, M_G, nature
T = [
 ('Gaia BH1', 4373465352415301632, 2.114, 185.425, 8.69, 0.93, None, None, 'étoile semblable au Soleil'),
 ('Gaia BH2', 5870569352746779008, 0.848, 1276.85, 8.89, 0.97, None, None, 'géante rouge'),
 ('Gaia BH3', 4318465066420528000, 1.715, 4399.63, 31.11, 0.81, None, None, 'géante très pauvre en métaux'),
 ('Gaia BH4', 6081751760764752640, 1.327, 1.877802, 8.9, 1.12, None, None, 'étoile semblable au Soleil'),
 ('Gaia BH5', 269409795101728128, 0.704, 1174, 12.84, 0.71, 1.66, 6.31, None),
 ('Gaia BH6', 482419939396318208, 1.251, 2951, 9.80, 0.45, -0.08, 5.30, 'sous-naine chaude'),
 ('Gaia BH7', 1107730481491145216, 0.472, 1821, 14.30, 1.11, 0.84, 3.73, None),
 ('Gaia BH8', 1857856724589659776, 0.656, 1828, 11.01, 1.31, 0.70, 3.34, None),
 ('Gaia BH9', 1967933059893033472, 0.380, 1333.3, 10.23, 0.92, 1.31, 4.66, None),
 ('Gaia BH10', 2047645660063606144, 0.439, 1820, 8.88, 0.45, 0.17, 4.65, 'sous-naine chaude'),
 ('Gaia BH11', 2078568806098099840, 0.876, 164.13, 7.87, 0.94, 1.06, 5.42, None),
 ('Gaia BH12', 2898663433685425024, 1.818, 1790.3, 9.40, 1.15, 0.67, 3.42, None),
 ('Gaia BH13', 3454703849879783936, 0.464, 1147, 6.03, 1.42, 1.36, 4.65, None),
 ('Gaia BH14', 4103755493819511168, 0.555, 1237.0, 9.74, 2.03, 0.92, 3.01, None),
 ('Gaia BH15', 4144158418573343744, 0.369, 2620.7, 37.4, 0.80, 2.86, 0.72, 'géante rouge pauvre en métaux'),
 ('Gaia BH16', 4235627310590648832, 1.235, 925.48, 7.59, 0.91, 1.12, 4.80, None),
 ('Gaia BH17', 4306674419080509312, 1.281, 21.6491217, 7.82, 2.18, 0.94, 3.10, None),
 ('Gaia BH18', 4631221011454900864, 0.901, 1902, 17.23, 1.01, 0.88, 4.32, None),
 ('Gaia BH19', 4649839827835173120, 0.821, 621.99, 7.05, 0.86, 1.16, 5.76, None),
 ('Gaia BH20', 4794771545020267136, 0.832, 585.95, 7.82, 0.71, 0.96, 5.98, None),
 ('Gaia BH21', 4967649197068254080, 5.019, 172.78, 10.24, 0.37, 0.32, 11.80, 'naine blanche'),
 ('Gaia BH22', 5318768172295153664, 1.044, 104.20, 12.14, 0.93, 1.01, 4.77, None),
 ('Gaia BH23', 5370984769776187008, 0.730, 2144, 7.49, 0.83, 1.14, 6.06, None),
 ('Gaia BH24', 5599968713481553664, 0.664, 2117, 9.16, 0.86, 0.91, 5.12, None),
 ('Gaia BH25', 5842914917272391424, 0.689, 1397, 7.37, 0.92, 1.18, 4.77, None),
 ('Gaia BH26', 6905816175086865792, 3.387, 1984.4, 8.13, 0.83, 1.16, 6.01, None),
]
def hms(d):
    t = int(round((d % 360)/15*36000)); return f"{t//36000:02d}:{(t//600) % 60:02d}:{(t % 600)/10:04.1f}"
def dms(d):
    s = '-' if d < 0 else '+'; t = int(round(abs(d)*3600)); return f"{s}{t//3600:02d}:{(t//60) % 60:02d}:{t % 60:02d}"
lignes = []
for nom, sid, plx, P, M, M1, bprp, MG, nature in T:
    c = hp.healpix_to_lonlat(sid // 34359738368)
    ra, de = c[0].to(u.deg).value, c[1].to(u.deg).value
    al = 1000.0/plx*3.26156
    if nature is None:            # d'après la magnitude absolue (G) : naine, sous-géante, géante
        nature = 'naine' if MG > 4.5 else ('étoile' if MG > 2.5 else 'géante')
    if bprp is None:
        bv = {'Gaia BH1': 0.62, 'Gaia BH2': 1.05, 'Gaia BH3': 0.85, 'Gaia BH4': 0.60}[nom]
    else:
        bv = min(max(0.799*bprp - 0.02, -0.3), 1.8)      # BP-RP -> B-V (approché)
    lignes.append(f"{nom} ; trou_noir ; {hms(ra)} ; {dms(de)} ; {al:.0f} ; auto ; {M:g} ; {nature} ; {bv:.2f} ; {P:g}")
    print(f"{nom:10s} RA {ra:8.3f} Dec {de:+7.3f}  {al:6.0f} AL  {M:5.2f} M☉  P {P:9.2f} j  B-V {bv:5.2f}  {nature}")
open(__import__('os').path.join(__import__('os').path.dirname(__file__), 'destinations_trous_noirs.txt'), 'w', encoding='utf-8').write('\n'.join(lignes) + '\n')
