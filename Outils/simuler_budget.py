#!/usr/bin/env python3
# GaiaVoyage 0.6 — simulation du choix des feuilles (Rendu.choisirFeuilles) sur ciel.bin, pour quelques caméras :
# feuilles dans le champ, étoiles à lire sans budget, relèvement de la coupure pour tenir 4 millions, lumière des
# étoiles faibles perdue sans les lueurs, et lumière totale avec les lueurs (comparée à la 0.5, qui lisait tout).
# Usage : python3 Outils/simuler_budget.py       (moins d'une minute, environ 3 Go de mémoire)
import sys, struct, math, os
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, ICI)
from apercu import camera, gal, PC

b = open(os.path.join(ICI, '..', 'Donnees', 'ciel.bin'), 'rb').read()
ne = struct.unpack_from('<I', b, 8)[0]; oe = struct.unpack_from('<I', b, 20)[0]
nf, o_f, o_t, o_r = struct.unpack_from('<IIII', b, 52)
rec = np.frombuffer(b, np.float32, nf*8, o_f).reshape(nf, 8); recu = rec.view(np.uint32)
C = rec[:, :3].astype(np.float64); h = rec[:, 3].astype(np.float64); R = h*1.7320508
debut = recu[:, 4].astype(np.int64); nb = recu[:, 5].astype(np.int64); dif = (recu[:, 6] & 1) != 0
o_l, o_c, o_ce = struct.unpack_from('<III', b, 68)
T = np.frombuffer(b, np.uint16, nf*32, o_t).reshape(nf, 32).astype(np.int64)
LT = np.frombuffer(b, np.float32, nf*32, o_l).reshape(nf, 32).astype(np.float64)
CE = np.frombuffer(b, np.float32, nf*4, o_ce).reshape(nf, 4).astype(np.float64)
mots = np.frombuffer(b, np.uint32, ne*2, oe).reshape(ne, 2)
feuille = np.repeat(np.arange(nf), nb); rang = np.arange(ne) - debut[feuille]
q = np.stack([mots[:, 0] & 0xFFFF, mots[:, 0] >> 16, mots[:, 1] & 0xFFFF], 1).astype(np.float32)
P = rec[feuille, :3] + (q/np.float32(32767.5) - np.float32(1))*rec[feuille, 3:4]
del q
M = (-14.0 + 0.0625*((mots[:, 1] >> 16) & 0x1FF)).astype(np.float32)
D = (mots[:, 1] >> 31).astype(bool)

W, H, champ, seuil, gainDiffus, K0 = 1920, 1080, 60.0, 0.001, 100.0, 2e-4
f = W/2/math.tan(math.radians(champ/2)); var0 = 0.605**2 + 1/12

def compte(mlim):
    x = mlim + 10
    out = np.empty(len(x), np.int64)
    tout = ~(x < 31); bas = x <= 0; mil = ~tout & ~bas
    out[tout] = -1; out[bas] = T[idx[bas], 0]
    j = x[mil].astype(int); fr = x[mil] - j
    a = T[idx[mil], j]; c = T[idx[mil], j + 1]
    out[mil] = np.minimum(np.ceil(a + (c - a)*fr).astype(np.int64), nb[idx[mil]])
    out[tout] = nb[idx[tout]]
    return out

def scenario(nom, pos, cible, niveau, budget=4_000_000):
    global idx
    pos, Rc = camera(pos, cible); dr, ha, av = Rc
    g = 0.97**niveau; sl = seuil**(1/g)
    expo = seuil*2*math.pi*var0/10**(-0.4*10)*1.25**niveau
    tx, ty = (W/2 + 400)/f, (H/2 + 400)/f; nx, ny = math.sqrt(1 + tx*tx), math.sqrt(1 + ty*ty)
    v = C - pos; z = v @ av; x = v @ dr; y = v @ ha
    dedans = (z >= -R) & ((np.abs(x) - z*tx)/nx <= R) & ((np.abs(y) - z*ty)/ny <= R)
    idx = np.where(dedans)[0]
    e = np.maximum(np.abs(v[idx]) - h[idx, None], 0); d = np.maximum(np.linalg.norm(e, axis=1), 1e-3)
    mbase = -2.5*math.log10(K0*sl/expo)
    m0 = mbase - 5*np.log10(d/10) + np.where(dif[idx], 2.5*math.log10(gainDiffus), 0)
    tot0 = compte(m0).sum()
    s = 0.0
    if tot0 > budget:
        lo, hi = 0.0, 4.0
        while compte(m0 - hi).sum() > budget and hi < 64: lo, hi = hi, hi*2
        for _ in range(12):
            m = 0.5*(lo + hi)
            if compte(m0 - m).sum() > budget: lo = m
            else: hi = m
        s = hi
    cnt = compte(m0 - s); lues = cnt.sum()
    # lumière : étoile par étoile, comme le shader (dans le champ, au-dessus de la coupure)
    vs = (P - pos.astype(np.float32)); dist = np.maximum(np.linalg.norm(vs, axis=1), 1e-6)
    cz = vs @ av.astype(np.float32); cx = vs @ dr.astype(np.float32); cy = vs @ ha.astype(np.float32)
    ok = cz > 1e-7
    qx = W/2 + f*cx/np.where(ok, cz, 1); qy = H/2 - f*cy/np.where(ok, cz, 1)
    vis = ok & (qx > -400) & (qx < W + 400) & (qy > -400) & (qy < H + 400)
    flux = 10**(-0.4*M.astype(np.float64))*(10/dist)**2*expo*np.where(D, gainDiffus, 1)
    k = K0*10**(0.4*s)
    a05 = vis & (flux >= K0*sl)                                   # 0.5 : toutes les étoiles au-dessus de 2e-4 seuil
    cpt = np.zeros(nf, np.int64); cpt[idx] = cnt
    a06 = vis & (flux >= k*sl) & (rang < cpt[feuille])            # 0.6 : feuilles choisies, coupure relevée
    faible = flux < 0.15*sl*2*math.pi*var0                         # sous le seuil des taches : la lueur
    perte = 1 - flux[a06 & faible].sum()/max(flux[a05 & faible].sum(), 1e-30)
    # lueurs : lumière des étoiles non lues de chaque feuille, au centre de ses étoiles (si devant la caméra)
    x = m0 - s + 10; lum = np.zeros(len(idx)); bas = x <= 0; lum[bas] = LT[idx[bas], 0]
    mil = (x > 0) & (x < 31); j = x[mil].astype(int); fr = x[mil] - j
    lum[mil] = LT[idx[mil], j] + (LT[idx[mil], j + 1] - LT[idx[mil], j])*fr
    lum[cnt >= nb[idx]] = 0; lum *= np.where(dif[idx], gainDiffus, 1)
    g = CE[idx, :3]; dv = g - pos; zz = dv @ av
    fl_l = np.where(zz > 1e-3, lum*100/np.maximum((dv**2).sum(1), 1e-6)*expo, 0)
    tot05 = flux[vis & (flux >= K0*sl)].sum()                    # 0.5 : toute la lumière dessinée
    tot06 = flux[a06].sum() + fl_l.sum()
    toutes = flux[vis].sum()                                       # toute la lumière du catalogue dans le champ
    manque = (a05 & ~faible & ~a06).sum()                          # étoiles assez brillantes pour une tache, oubliées
    print(f"{nom:34s} niv {niveau:2d} : feuilles {len(idx):6d}/{nf}  sans budget {tot0/1e6:5.2f} M  "
          f"coupure +{s:4.2f} mag  lues {lues/1e6:4.2f} M  (0.5 : {ne/1e6:.1f} M lues, {a05.sum()/1e6:5.2f} M utiles)  "
          f"sans lueurs : -{100*perte:4.1f} % de lueur ; avec lueurs : lumière totale {100*tot06/tot05:6.2f} % de la 0.5 "
          f"({100*toutes/tot05:6.2f} % = tout le catalogue)")

bs = gal(271.8, -37.4, 27542); bc = gal(93.16, 38.115, 12672)
for n in (0, 4, 10):
    scenario("Bord Scorpion -> Soleil (V)", bs, np.zeros(3), n)
scenario("Bord Cocher -> Soleil (V)", bc, np.zeros(3), 4)
scenario("Mi-chemin -> Soleil", bs*0.5, np.zeros(3), 4)
scenario("Soleil -> Sagittaire", np.array([0, 0, 0.0005]), gal(266.4, -28.9, 26000), 4)
scenario("Soleil -> Cocher (anticentre)", np.array([0, 0, 0.0005]), gal(93.16, 38.115, 12672), 4)
scenario("Orion, à 40 AL", gal(83.8186, -5.3897, 1344)*(1 - 40/1344), gal(83.8186, -5.3897, 1344), 4)
