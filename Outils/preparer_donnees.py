#!/usr/bin/env python3
# GaiaVoyage — préparation des données compactes (0.2 : AT-HYG, 2,5 millions ; 0.3 : Gaia DR4, 14,7 millions)
#
# Usage : python3 preparer_donnees.py --etoiles athyg_v32-1.csv.gz athyg_v32-2.csv.gz \
#                                     --ngc OpenNGC/database_files --sortie Donnees [--destinations destinations.txt]
# Produit : ciel.bin (couleurs, fonction de luminosité, étoiles, galaxies) ; destinations.txt si demandé.
# Accepte aussi HYGLike (un seul fichier) : les colonnes x,y,z ou x0,y0,z0 sont reconnues.
#
# Repère commun à tout le projet : coordonnées GALACTIQUES héliocentriques, en parsecs.
#   X vers le centre galactique, Y vers le sens de rotation (l = 90°), Z vers le pôle nord galactique.
#   Le plan de la Voie lactée est donc « horizontal » : pratique pour la caméra.

import argparse, csv, gzip, math, struct, sys, os
import numpy as np

AL_PAR_PC = 3.26156
RNG = np.random.default_rng(20261210)          # graine fixe : mêmes données à chaque préparation

# Rotation ICRS -> galactique (documentation Gaia DR3, §4.1.7 ; vérifiée : centre galactique -> (1,0,0))
A_G = np.array([[-0.0548755604162154, -0.8734370902348850, -0.4838350155487132],
                [ 0.4941094278755837, -0.4448296299600112,  0.7469822444972189],
                [-0.8676661490190047, -0.1980763734312015,  0.4559837761750669]])

def unit_icrs(ra_deg, dec_deg):
    a, d = np.radians(ra_deg), np.radians(dec_deg)
    return np.stack([np.cos(d)*np.cos(a), np.cos(d)*np.sin(a), np.sin(d)], axis=-1)

def hms(s):  # "05:35:17.3" -> degrés
    h, m, x = (float(v) for v in s.split(':')); return 15.0*(h + m/60 + x/3600)
def dms(s):  # "-05:23:28" -> degrés
    sg = -1.0 if s.strip().startswith('-') else 1.0
    d, m, x = (abs(float(v)) for v in s.split(':')); return sg*(d + m/60 + x/3600)

# ---------------------------------------------------------------- couleurs
# B-V -> température (Ballesteros 2012) -> corps noir -> CIE XYZ (ajustement Wyman 2013) -> sRGB LINÉAIRE.
# Chaque couleur est normalisée à luminance Y = 1 : la couleur ne change pas l'éclat, seulement la teinte.
def bv_vers_T(bv):
    return 4600.0*(1.0/(0.92*bv + 1.7) + 1.0/(0.92*bv + 0.62))

def g(l, mu, s1, s2):
    s = np.where(l < mu, s1, s2); return np.exp(-0.5*((l-mu)/s)**2)

def couleur_T(T):
    l = np.arange(380.0, 781.0, 2.0)
    B = l**-5 / (np.exp(1.4388e7/(l*T)) - 1.0)
    xb = 1.056*g(l,599.8,37.9,31.0) + 0.362*g(l,442.0,16.0,26.7) - 0.065*g(l,501.1,20.4,26.2)
    yb = 0.821*g(l,568.8,46.9,40.5) + 0.286*g(l,530.9,16.3,31.1)
    zb = 1.217*g(l,437.0,11.8,36.0) + 0.681*g(l,459.0,26.0,13.8)
    X, Y, Z = (B*xb).sum(), (B*yb).sum(), (B*zb).sum()
    M = np.array([[3.2404542,-1.5371385,-0.4985314],[-0.9692660,1.8760108,0.0415560],[0.0556434,-0.2040259,1.0572252]])
    rgb = np.maximum(M @ np.array([X, Y, Z])/Y, 0.0)
    return rgb / (0.2126*rgb[0] + 0.7152*rgb[1] + 0.0722*rgb[2])   # luminance remise à 1 après écrêtage

BV_MIN, BV_MAX = -0.4, 2.0
def indice_couleur(bv):
    return np.clip(np.round((np.asarray(bv) - BV_MIN)/(BV_MAX - BV_MIN)*255), 0, 255).astype(np.uint32)

# ---------------------------------------------------------------- empaquetage d'un point (16 octets)
# float x, y, z (pc galactiques) + uint32 : bits 0-15 = (Mv+20)*1000 ; 16-23 = couleur ; 24-30 = rayon ; 31 = diffus
def emballe(pos, absmag, bv, rayon, diffus):
    q_m = np.clip(np.round((np.asarray(absmag) + 20.0)*1000.0), 0, 65535).astype(np.uint32)
    q_c = indice_couleur(bv)
    q_r = np.clip(np.round((np.log2(np.maximum(rayon, 1e-3)) + 4.0)*8.0), 0, 127).astype(np.uint32)
    q_d = np.uint32(1 << 31) if diffus else np.uint32(0)
    rec = np.zeros(len(pos), dtype=[('p', '<f4', 3), ('k', '<u4')])
    rec['p'] = pos; rec['k'] = q_m | (q_c << 16) | (q_r << 24) | q_d
    return rec

def bc_reed(T):  # correction bolométrique (Reed 1998), suffisante pour un rayon « artistique »
    x = np.log10(T) - 4.0
    return -8.499*x**4 + 13.421*x**3 - 8.131*x**2 - 3.901*x - 0.438

def rayon(absmag, bv):
    T = bv_vers_T(np.clip(bv, BV_MIN, BV_MAX))
    L = 10.0**(-0.4*(absmag + bc_reed(T) - 4.74))
    return np.sqrt(L)*(5772.0/T)**2

# ---------------------------------------------------------------- ciel.bin version 5 (0.12) : 8 octets par étoile
# (version 3, 0.6 à 0.10 : 8 octets, positions sur 16 bits ; version 4, 0.11 : 6 octets, positions sur 12 bits ;
# même organisation, seul le codage des étoiles change)
# L'espace est découpé en « feuilles » (octree) de 2 048 étoiles au plus : petites là où les étoiles sont serrées
# (près du Soleil, dans les amas), grandes ailleurs. Dans chaque feuille, positions sur 3 × 16 bits relatives à la
# feuille (précision = taille de la feuille / 65 535), et étoiles rangées de la plus brillante à la plus faible.
# Le rendu peut ainsi ne lire, pour chaque feuille, que les étoiles assez brillantes pour être vues depuis la
# caméra (tables de comptage par magnitude), et sauter les feuilles hors du champ.
# Étoile, version 4 (6 octets = 3 entiers de 16 bits) :
#   a = x (12 bits) | fraction de magnitude (4 bits) << 12
#   b = y (12 bits) | couleur, 4 bits forts << 12
#   c = z (12 bits) | couleur, 2 bits faibles << 12 | diffus << 14   (bit 15 libre)
# Positions : 12 bits par axe relatifs à la feuille (précision = demi-côté / 4 095 ; médiane 0,008 pc ; vu du
# Soleil, moins d'un demi-pixel pour toutes les étoiles). Magnitude absolue SANS PERTE (-14 à +17,9, pas de 1/16) :
# les étoiles d'une feuille sont rangées de la plus brillante à la plus faible, et la table de comptage de la
# feuille (nombre d'étoiles plus brillantes que -10, -9, …, +21) donne, d'après le rang, la magnitude entière ;
# on ne garde que les 16es (4 bits). Couleur : 6 bits (64 teintes), comme avant. Le rayon (taille des étoiles toutes
# proches) se lit dans une table selon la magnitude et la couleur : 0 bit par étoile.
# Étoile, version 5 (0.12 : 8 octets = 2 entiers de 32 bits, lo puis hi) : même magnitude et même couleur que la
# version 4, positions sur 17 bits par axe (2 fois plus précises que la 0.10, 32 fois plus que la 0.11) :
#   lo = x (17 bits) | y, 15 bits faibles << 17
#   hi = y, 2 bits forts | z (17 bits) << 2 | fraction de magnitude (4 bits) << 19 | couleur (6 bits) << 23
#        | diffus << 29   (bits 30 et 31 libres)
FEUILLE_MAX = 2048

def _etale21(x):                       # 21 bits -> 63 bits, un bit sur trois (codes de Morton)
    x = x & np.uint64(0x1fffff)
    for d, m in ((32, 0x1f00000000ffff), (16, 0x1f0000ff0000ff), (8, 0x100f00f00f00f00f),
                 (4, 0x10c30c30c30c30c3), (2, 0x1249249249249249)):
        x = (x | (x << np.uint64(d))) & np.uint64(m)
    return x

def code_morton(pos):
    code = np.empty(len(pos), np.uint64)
    for a in range(0, len(pos), 4_000_000):            # par tranches : peu de mémoire même pour 100 millions d'étoiles
        q = np.clip(np.floor(pos[a:a + 4_000_000].astype(np.float64) + 2.0**20), 0, 2**21 - 1).astype(np.uint64)
        code[a:a + 4_000_000] = _etale21(q[:, 0]) | (_etale21(q[:, 1]) << np.uint64(1)) | (_etale21(q[:, 2]) << np.uint64(2))
    return code

def feuilles_octree(pos, avec_code=False):
    # cube de ± 2^20 pc (1 Mpc : M31 et M33 compris), cases de 1 pc ; on coupe en 8 tant qu'il y a trop d'étoiles
    code = code_morton(pos)
    ordre = np.argsort(code, kind='stable'); code = code[ordre]
    feuilles, pile = [], [(0, len(code), 63)]
    while pile:
        a, b, bits = pile.pop()
        if b - a <= FEUILLE_MAX or bits == 0:
            feuilles.append((a, b)); continue
        bits -= 3
        sous = (code[a:b] >> np.uint64(bits)) & np.uint64(7)
        bornes = np.searchsorted(sous, np.arange(9, dtype=np.uint64))
        for c in range(8):
            if bornes[c + 1] > bornes[c]: pile.append((a + int(bornes[c]), a + int(bornes[c + 1]), bits))
    feuilles.sort()
    return (ordre, feuilles, code) if avec_code else (ordre, feuilles)

def table_rayons():                    # code de rayon (7 bits) selon magnitude (9 bits) et couleur (6 bits)
    m9, c6 = np.meshgrid(np.arange(512), np.arange(64), indexing='ij')
    M = -14.0 + 0.0625*m9; bv = BV_MIN + (BV_MAX - BV_MIN)*(c6*4 + 2)/255.0
    R = rayon(M, bv)
    return np.clip(np.round((np.log2(np.maximum(R, 1e-3)) + 4.0)*8.0), 0, 127).astype(np.uint8)

def emballer_v4(q12, m9, c6, dif):
    # q12 : (n, 3) entiers de 0 à 4 095 ; m9 : magnitude sur 9 bits ; c6 : couleur sur 6 bits ; dif : 0 ou 1.
    # Pour m9 >= 64 (M >= -10 : toutes les étoiles du catalogue), la magnitude entière vient du rang ; sinon (jamais à
    # ce jour) on garde m9 / 4, à 1/4 de magnitude près.
    m9 = m9.astype(np.uint32); c6 = c6.astype(np.uint32); dif = dif.astype(np.uint32)
    frac = np.where(m9 >= 64, m9 & 15, m9 >> 2)
    out = np.empty((len(m9), 3), np.uint16)
    out[:, 0] = q12[:, 0] | (frac << 12)
    out[:, 1] = q12[:, 1] | ((c6 >> 2) << 12)
    out[:, 2] = q12[:, 2] | ((c6 & 3) << 12) | (dif << 14)
    return out

def emballer_v5(q17, m9, c6, dif):
    # q17 : (n, 3) entiers de 0 à 131 071 ; le reste comme emballer_v4
    m9 = m9.astype(np.uint32); c6 = c6.astype(np.uint32); dif = dif.astype(np.uint32)
    frac = np.where(m9 >= 64, m9 & 15, m9 >> 2)
    x, y, z = (q17[:, i].astype(np.uint32) for i in range(3))
    out = np.empty((len(m9), 2), np.uint32)
    out[:, 0] = x | ((y & 0x7FFF) << 17)
    out[:, 1] = (y >> 15) | (z << 2) | (frac << 19) | (c6 << 23) | (dif << 29)
    return out

def ecrire_ciel_v4(chemin, tout, gal, lut, fdl, rho, f_nb, selection):
    return ecrire_ciel(chemin, tout, gal, lut, fdl, rho, f_nb, selection, version=4)

def ecrire_ciel(chemin, tout, gal, lut, fdl, rho, f_nb, selection, version=5, perdues=None):
    # perdues (Outils/reduire_ciel.py, jeu MINIMAL) : étoiles retirées du catalogue ; leur lumière reste dans la lueur
    # de la feuille voisine (dans l'ordre de Morton), pour que la Voie lactée ne s'éteigne pas.
    # version 5 (0.12) : positions sur 17 bits, 8 octets par étoile ; version 4 (0.11) : 12 bits, 6 octets
    bits = 17 if version == 5 else 12
    qmax = 2**bits - 1; demi = qmax/2.0                # 65 535,5 ou 2 047,5
    # ENORME (déc. 2026) : rien n'est recopié en entier (positions en double précision, magnitudes...) ; chaque
    # feuille lit ses étoiles dans « tout ». Mêmes calculs, mêmes octets qu'avant ; 40 octets de mémoire par étoile.
    def champs(kk):
        M = (kk & 0xFFFF).astype(np.float64)*0.001 - 20.0
        return np.clip(np.round((M + 14.0)/0.0625), 0, 511).astype(np.uint32), ((kk >> 16) & 0xFF) >> 2, kk >> 31
    ordre, feuilles, code = feuilles_octree(tout['p'], avec_code=True)
    n = len(tout); mots = np.zeros((n, 2), np.uint32) if version == 5 else np.zeros((n, 3), np.uint16)
    nf = len(feuilles)
    recs = np.zeros((nf, 8), np.float32); recs_u = recs.view(np.uint32)
    tables = np.zeros((nf, 32), np.uint16)            # au plus FEUILLE_MAX (2 048) étoiles par feuille : 16 bits
    lumieres = np.zeros((nf, 32), np.float32)         # lumière des étoiles NON comptées dans tables (M >= seuil)
    couleurs = np.zeros((nf, 32), np.uint8)           # leur couleur moyenne (indice de la table des couleurs)
    centres = np.zeros((nf, 4), np.float32)           # centre des étoiles de la feuille et dispersion (pc)
    seuils = np.ceil((np.arange(-10, 22) + 14.0)/0.0625).astype(np.int64)    # m9 < seuil <=> M < -10, -9, ..., +21
    err_max = 0.0
    Ld = Cd = np.zeros(nf)
    if perdues is not None:
        premier = code[[a for a, _ in feuilles]]
        pf = np.clip(np.searchsorted(premier, code_morton(perdues['p']), side='right') - 1, 0, nf - 1)
        Mp = (perdues['k'] & 0xFFFF).astype(np.float64)*0.001 - 20.0
        Lp = 10.0**(-0.4*(np.round((Mp + 14.0)/0.0625)*0.0625 - 14.0))
        c6p = ((perdues['k'] >> 16) & 0xFF) >> 2
        Ld = np.bincount(pf, Lp, nf); Cd = np.bincount(pf, Lp*c6p, nf)
    del code
    for i, (a, b) in enumerate(feuilles):
        idx = ordre[a:b]
        m9, c6, dif = champs(tout['k'][idx])
        tri = np.argsort(m9, kind='stable')                                   # la plus brillante d'abord
        idx = idx[tri]; m9 = m9[tri]; c6 = c6[tri]; dif = dif[tri]
        p = tout['p'][idx].astype(np.float64)
        lo, hi = p.min(0), p.max(0)
        c = 0.5*(lo + hi); h = max(0.5*float((hi - lo).max()), 1e-3)
        qq = np.clip(np.round((p - c)/h*demi + demi), 0, qmax).astype(np.uint32)
        err_max = max(err_max, float(np.abs(c + (qq/demi - 1.0)*h - p).max()))
        mots[a:b] = (emballer_v5 if version == 5 else emballer_v4)(qq, m9, c6, dif)
        recs[i, :3] = c; recs[i, 3] = h
        recs_u[i, 4] = a; recs_u[i, 5] = b - a; recs_u[i, 6] = 1 if dif.any() else 0
        t = np.searchsorted(m9, seuils, side='left')
        tables[i] = t
        # 0.6 : lueur des étoiles qu'on ne lit pas (budget) : leur lumière totale (10^(-0,4 M), vue à 10 pc) et leur
        # couleur moyenne, pour chaque seuil ; la feuille les dessine alors en une seule tache floue
        L = 10.0**(-0.4*(-14.0 + 0.0625*m9.astype(np.float64)))
        sL = np.concatenate([np.cumsum(L[::-1])[::-1], [0.0]])                  # lumière des rangs >= r
        sC = np.concatenate([np.cumsum((L*c6)[::-1])[::-1], [0.0]])
        Lt = sL[t] + Ld[i]
        lumieres[i] = Lt
        couleurs[i] = np.clip(np.round(np.where(Lt > 0, (sC[t] + Cd[i])/np.maximum(Lt, 1e-300), 63.0)*4 + 2), 0, 255)
        g = p.mean(0); centres[i, :3] = g
        centres[i, 3] = max(math.sqrt(float(((p - g)**2).sum(1).mean())/3.0), 1e-3)
    rayons = table_rayons()
    return ecrire_blocs(chemin, lut, fdl, rayons, recs, tables, lumieres, couleurs, centres, mots, gal, rho, f_nb,
                        selection, feuilles, err_max, version=version)

def ecrire_blocs_v4(chemin, lut, fdl, rayons, recs, tables, lumieres, couleurs, centres, mots, gal, rho, f_nb,
                    selection, feuilles=None, err_max=None):
    return ecrire_blocs(chemin, lut, fdl, rayons, recs, tables, lumieres, couleurs, centres, mots, gal, rho, f_nb,
                        selection, feuilles, err_max, version=4)

def ecrire_blocs(chemin, lut, fdl, rayons, recs, tables, lumieres, couleurs, centres, mots, gal, rho, f_nb,
                 selection, feuilles=None, err_max=None, version=5):
    # En-tête (128 octets) : « GVOY », version, nombres, positions des blocs, densité locale, règle de sélection ;
    # à 52 : nombre de feuilles, positions des feuilles, des tables, des rayons, des lumières, des couleurs, des centres.
    # Étoiles : 8 octets (version 5) ou 6 (version 4) ; bloc complété jusqu'à un multiple de 16 octets.
    n = len(mots); nf = len(recs)
    bourre = (-mots.nbytes) % 16
    o_lut = 128; o_fdl = o_lut + lut.nbytes; o_ray = o_fdl + fdl.nbytes; o_f = o_ray + rayons.nbytes
    o_t = o_f + recs.nbytes; o_l = o_t + tables.nbytes; o_c = o_l + lumieres.nbytes; o_ce = o_c + couleurs.nbytes
    o_e = o_ce + centres.nbytes; o_g = o_e + mots.nbytes + bourre
    entete = bytearray(128)
    struct.pack_into('<4sIIIIIIIfffffIIIIIII', entete, 0, b'GVOY', version, n, len(gal), o_lut, o_e, o_g, o_fdl,
                     rho, f_nb, *selection, nf, o_f, o_t, o_ray, o_l, o_c, o_ce)
    with open(chemin, 'wb') as f:
        for bloc in (entete, lut.tobytes(), fdl.tobytes(), rayons.tobytes(), recs.tobytes(), tables.tobytes(),
                     lumieres.tobytes(), couleurs.tobytes(), centres.tobytes(), np.ascontiguousarray(mots), bytes(bourre),
                     gal.tobytes()):
            f.write(bloc)
    if feuilles is None: return o_g + gal.nbytes
    tailles = np.array([b - a for a, b in feuilles])
    print(f"feuilles : {len(feuilles)} (étoiles par feuille : médiane {int(np.median(tailles))}, max {tailles.max()}) ;"
          f" écart de position max {err_max*1000:.2f} millièmes de pc")
    return o_g + gal.nbytes

# ---------------------------------------------------------------- 1. étoiles réelles (AT-HYG ou HYGLike)
BV_TYPE = {'O': -0.30, 'B': -0.15, 'A': 0.10, 'F': 0.45, 'G': 0.70, 'K': 1.10, 'M': 1.60}
# Séquence principale : B-V en fonction de Mv (approximation, sert quand la couleur manque)
MS_MV = [-5, -1, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17]
MS_BV = [-0.30, -0.15, 0.05, 0.40, 0.55, 0.68, 0.88, 1.05, 1.25, 1.40, 1.48, 1.52, 1.58, 1.65, 1.75, 1.85, 1.95, 2.00]

def lire_etoiles(chemins, brut=False):
    pos, am, bv, hip, noms = [], [], [], [], {}
    global REPERES                                # étoiles brillantes (AD, Déc, constellation) : noms des directions
    REPERES = []
    entete = None
    for chemin in chemins:
        with gzip.open(chemin, 'rt', encoding='utf-8') as f:
            lec = csv.reader(f)
            if entete is None:
                entete = next(lec); I = {k: i for i, k in enumerate(entete)}
                cx, cy, cz = ('x0', 'y0', 'z0') if 'x0' in I else ('x', 'y', 'z')
            for r in lec:
                d, m = r[I['dist']], r[I['absmag']]
                if not d or not m or float(d) >= 1e5:
                    continue
                m = float(m)
                c = r[I['ci']]
                if c == '':
                    t = r[I['spect']][:1]
                    c = BV_TYPE[t] if t in BV_TYPE else float(np.interp(m, MS_MV, MS_BV))
                p = A_G @ np.array([float(r[I[cx]]), float(r[I[cy]]), float(r[I[cz]])])
                if r[I['proper']]:
                    noms[r[I['proper']]] = (p, float(r[I['ra']])*15.0, float(r[I['dec']]), float(d))
                pos.append(p); am.append(m); bv.append(float(c))
                if r[I['mag']] and float(r[I['mag']]) < 7 and r[I['con']]:
                    REPERES.append((float(r[I['ra']])*15.0, float(r[I['dec']]), r[I['con']]))
                h = r[I['hip']] if 'hip' in I else ''
                hip.append(int(float(h)) if h else 0)
    pos, am, bv = np.array(pos), np.array(am), np.clip(np.array(bv), BV_MIN, BV_MAX)
    if brut:
        return pos, am, bv, np.array(hip), noms
    return emballe(pos, am, bv, rayon(am, bv), False), noms

# ---------------------------------------------------------------- 1 bis. étoiles centrales des nébuleuses
# Trop faibles ou trop mal mesurées pour la sélection Gaia DR4 14M ; ajoutées si aucune étoile du catalogue n'est
# déjà à leur place (moins de 5" et distance à 30 % près). AD, Déc (degrés), distance (pc), Mv, B-V.
ETOILES_CENTRALES = [
    ("étoile centrale de l'Anneau (M57)", 283.3962, 33.0292, 788.0, 6.3, -0.35),
    ("étoile centrale de l'Haltère (M27)", 299.9014, 22.7211, 417.0, 5.8, -0.35),
    ("étoile centrale de l'Hélice", 337.4106, -20.8371, 199.3, 7.0, -0.35),
    ("étoile centrale du Hibou (M97)", 168.6989, 55.0190, 622.4, 7.0, -0.35),
    ("pulsar du Crabe", 83.6331, 22.0145, 1993.0, 4.5, 0.0),
]

def etoiles_centrales(pos):
    from scipy.spatial import cKDTree
    d = np.linalg.norm(pos, axis=1)
    u = pos/np.maximum(d, 1e-9)[:, None]
    arbre = cKDTree(u)
    ajout_p, ajout_m, ajout_c = [], [], []
    for nom, ra, de, dist, mv, c in ETOILES_CENTRALES:
        v = A_G @ unit_icrs(ra, de)
        proches = arbre.query_ball_point(v, 5/206265.0)
        if any(abs(d[i] - dist) < 0.3*dist for i in proches):
            print(f'  {nom} : déjà dans le catalogue')
            continue
        ajout_p.append(v*dist); ajout_m.append(mv); ajout_c.append(c)
        print(f'  {nom} : ajoutée')
    return np.array(ajout_p).reshape(-1, 3), np.array(ajout_m), np.array(ajout_c)

# ---------------------------------------------------------------- 1 quater. les deux bords du catalogue (touche V)
# Direction où le catalogue s'étend le plus loin, de part et d'autre du Soleil : pour 2 000 directions, on prend la
# distance sous laquelle se trouvent 98 % des étoiles du cône ; on garde la paire de directions opposées dont la
# somme est la plus grande. Le nom vient de la constellation où pointe chaque bord.
CONSTELLATIONS = {
    'And': "Andromède", 'Ant': "la Machine pneumatique", 'Aps': "l'Oiseau de paradis", 'Aqr': "le Verseau",
    'Aql': "l'Aigle", 'Ara': "l'Autel", 'Ari': "le Bélier", 'Aur': "le Cocher", 'Boo': "le Bouvier",
    'Cae': "le Burin", 'Cam': "la Girafe", 'Cnc': "le Cancer", 'CVn': "les Chiens de chasse",
    'CMa': "le Grand Chien", 'CMi': "le Petit Chien", 'Cap': "le Capricorne", 'Car': "la Carène",
    'Cas': "Cassiopée", 'Cen': "le Centaure", 'Cep': "Céphée", 'Cet': "la Baleine", 'Cha': "le Caméléon",
    'Cir': "le Compas", 'Col': "la Colombe", 'Com': "la Chevelure de Bérénice", 'CrA': "la Couronne australe",
    'CrB': "la Couronne boréale", 'Crv': "le Corbeau", 'Crt': "la Coupe", 'Cru': "la Croix du Sud",
    'Cyg': "le Cygne", 'Del': "le Dauphin", 'Dor': "la Dorade", 'Dra': "le Dragon", 'Equ': "le Petit Cheval",
    'Eri': "l'Éridan", 'For': "le Fourneau", 'Gem': "les Gémeaux", 'Gru': "la Grue", 'Her': "Hercule",
    'Hor': "l'Horloge", 'Hya': "l'Hydre", 'Hyi': "l'Hydre mâle", 'Ind': "l'Indien", 'Lac': "le Lézard",
    'Leo': "le Lion", 'LMi': "le Petit Lion", 'Lep': "le Lièvre", 'Lib': "la Balance", 'Lup': "le Loup",
    'Lyn': "le Lynx", 'Lyr': "la Lyre", 'Men': "la Table", 'Mic': "le Microscope", 'Mon': "la Licorne",
    'Mus': "la Mouche", 'Nor': "la Règle", 'Oct': "l'Octant", 'Oph': "Ophiuchus", 'Ori': "Orion",
    'Pav': "le Paon", 'Peg': "Pégase", 'Per': "Persée", 'Phe': "le Phénix", 'Pic': "le Peintre",
    'Psc': "les Poissons", 'PsA': "le Poisson austral", 'Pup': "la Poupe", 'Pyx': "la Boussole",
    'Ret': "le Réticule", 'Sge': "la Flèche", 'Sgr': "le Sagittaire", 'Sco': "le Scorpion",
    'Scl': "le Sculpteur", 'Sct': "l'Écu de Sobieski", 'Ser': "le Serpent", 'Sex': "le Sextant",
    'Tau': "le Taureau", 'Tel': "le Télescope", 'Tri': "le Triangle", 'TrA': "le Triangle austral",
    'Tuc': "le Toucan", 'UMa': "la Grande Ourse", 'UMi': "la Petite Ourse", 'Vel': "les Voiles",
    'Vir': "la Vierge", 'Vol': "le Poisson volant", 'Vul': "le Petit Renard"}

def vers(con):
    n = CONSTELLATIONS.get(con, con)
    for art, cont in (('le ', 'vers le '), ('les ', 'vers les ')):
        if n.startswith(art): return cont + n[len(art):]
    return 'vers ' + n

def bords_du_catalogue(pos):
    from scipy.spatial import cKDTree
    d = np.linalg.norm(pos, axis=1)
    ok = d > 1.0
    u = pos[ok]/d[ok, None]; d = d[ok]
    n = 2000
    i = np.arange(n) + 0.5
    phi = np.arccos(1 - 2*i/n); th = math.pi*(1 + 5**0.5)*i
    dirs = np.stack([np.cos(th)*np.sin(phi), np.sin(th)*np.sin(phi), np.cos(phi)], 1)
    arbre = cKDTree(dirs)
    _, idx = arbre.query(u)
    ordre = np.lexsort((d, idx))
    idx_t, d_t = idx[ordre], d[ordre]
    debut = np.searchsorted(idx_t, np.arange(n)); fin = np.searchsorted(idx_t, np.arange(n), side='right')
    e = np.zeros(n)
    for k in range(n):
        if fin[k] - debut[k] >= 200:
            e[k] = d_t[debut[k] + int(0.98*(fin[k] - debut[k] - 1))]
    # pas vers les Nuages de Magellan : leurs étoiles ont des parallaxes trop petites pour être fiables (fausses
    # distances, « doigt » pointé vers eux)
    for ra_, de_, r_ in ((80.89, -69.76, 12.0), (13.19, -72.83, 8.0)):
        e[dirs @ (A_G @ unit_icrs(ra_, de_)) > math.cos(math.radians(r_))] = 0
    _, opp = arbre.query(-dirs)
    total = np.where((e > 0) & (e[opp] > 0), e + e[opp], 0)
    a = int(np.argmax(total)); b = int(opp[a])
    reperes = np.array([(ra, de) for ra, de, _ in REPERES]); cons = [c for _, _, c in REPERES]
    ur = np.stack([unit_icrs(ra, de) for ra, de in reperes]) @ A_G.T
    sortie = []
    for k in (a, b):
        p = dirs[k]*e[k]*0.97
        icrs = A_G.T @ dirs[k]
        ra = math.degrees(math.atan2(icrs[1], icrs[0])) % 360; de = math.degrees(math.asin(icrs[2]))
        proches = [cons[j] for j in np.where(ur @ dirs[k] > math.cos(math.radians(6)))[0]]
        con = max(set(proches), key=proches.count) if proches else ''
        sortie.append((f'Bord du catalogue, {vers(con)}', ra, de, e[k]*0.97))
        print(f'  bord {vers(con)} : {e[k]*0.97*AL_PAR_PC:,.0f} AL (AD {ra:.1f}°, Déc {de:.1f}°)')
    print(f'  plus grande largeur du catalogue : {total[a]*0.97*AL_PAR_PC:,.0f} AL')
    return sortie

# ---------------------------------------------------------------- 1 ter. amas : profondeur resserrée
# Vu de près, un amas lointain s'étire en « cigare » le long de la ligne de visée : l'erreur de parallaxe disperse
# ses étoiles en distance bien plus que leur vraie profondeur (surtout les plus brillantes, mal mesurées par Gaia).
# Dans un petit cône autour de l'amas, les étoiles proches de sa distance sont ramenées vers celle-ci :
# écart × compression. La magnitude absolue est corrigée pour que le ciel vu de la Terre reste identique.
# (nom, AD°, Déc°, distance pc (= destinations.txt), rayon du cône °, fenêtre ±relative, compression)
AMAS_REGROUPES = [
    ('Trapèze (au coeur de M42)', 83.8186, -5.3897, 412.07, 0.05, 0.3, 0.02),
    ("Amas de la nébuleuse d'Orion", 83.8186, -5.3897, 412.07, 0.6, 0.25, 0.15),
    ('h Persei', 34.74, 57.13, 2299.5, 0.25, 0.35, 0.08),
    ('chi Persei', 35.58, 57.14, 2299.5, 0.25, 0.35, 0.08),
    ('NGC 2244 (Rosette)', 97.98, 4.94, 1594.3, 0.4, 0.3, 0.12),
    ('NGC 6530 (Lagune)', 271.10, -24.36, 1257.1, 0.3, 0.3, 0.12),
    ('NGC 6611 (Aigle)', 274.67, -13.79, 1747.6, 0.2, 0.3, 0.12),
    ('Trumpler 14 (Carène)', 160.98, -59.55, 2299.5, 0.15, 0.35, 0.08),
    ('Trumpler 16 (Carène)', 161.18, -59.72, 2299.5, 0.25, 0.35, 0.08),
    ('M7', 268.46, -34.79, 300.5, 0.6, 0.2, 0.3)]

def regrouper_amas(pos, absmag):
    pos = pos.copy(); absmag = absmag.copy()
    d = np.linalg.norm(pos, axis=1)
    u = pos/np.maximum(d, 1e-9)[:, None]
    for nom, ra, de, dc, ray, fen, k in AMAS_REGROUPES:
        c = A_G @ unit_icrs(ra, de)
        sel = (u @ c > math.cos(math.radians(ray))) & (np.abs(d - dc) < fen*dc)
        dn = dc + (d[sel] - dc)*k
        absmag[sel] += 5*np.log10(d[sel]/dn)              # même éclat apparent vu de la Terre
        pos[sel] = u[sel]*dn[:, None]
        d[sel] = dn                                       # les amas suivants partent des distances corrigées
        print(f'  {nom} : {sel.sum()} étoiles ramenées vers {dc:.0f} pc')
    return pos, absmag

# ---------------------------------------------------------------- 1 bis. fonction de luminosité locale
# Pour le complément procédural calculé par le GPU autour de la caméra (surtout des naines rouges).
# Densité par magnitude (étoiles / pc³ / mag) dans le voisinage solaire, séquence principale de Mv 3 à 17.
# Ordre de grandeur d'après la littérature (Reid & Hawley, Bochanski 2010) : à ±30 % près.
PHI = [(3, 0.0010), (4, 0.0025), (5, 0.0035), (6, 0.0040), (7, 0.0045), (8, 0.0050), (9, 0.0060),
       (10, 0.0080), (11, 0.0100), (12, 0.0130), (13, 0.0140), (14, 0.0130), (15, 0.0100), (16, 0.0060), (17, 0.0030)]
DENSITE_NAINES_BLANCHES = 0.0045
def fonction_luminosite():
    M = np.linspace(2.5, 17.5, 3001)
    phi = np.interp(M, [a for a, _ in PHI], [b for _, b in PHI])
    cdf = np.concatenate([[0], np.cumsum((phi[1:] + phi[:-1])/2*np.diff(M))]); total = cdf[-1]; cdf /= total
    u = np.linspace(0, 1, 64)
    mq = np.interp(u, cdf, M)
    t = np.zeros((64, 4), dtype='<f4')
    t[:, 0] = mq
    t[:, 1] = np.interp(mq, MS_MV, MS_BV)
    t[:, 2] = np.log2(10**(-0.075*(mq - 4.8)))          # rayon (R soleil) : relation masse-rayon simplifiée
    t[:, 3] = 0
    return t, total + DENSITE_NAINES_BLANCHES, DENSITE_NAINES_BLANCHES/(total + DENSITE_NAINES_BLANCHES)

# r23 : la même table étendue aux étoiles lumineuses (M -5 à 3), pour que le complément ne soit plus fait que de
# naines. Densités (étoiles/pc³ par magnitude) et part de géantes rouges (B-V > 0,8) MESUREES dans le catalogue
# DR4 « 14M » lui-même, là où il est complet pour ces étoiles (Outils/mesurer_luminosite.py, 19 déc. 2026 : cylindre
# de 400 pc de rayon et 120 pc d'épaisseur centré sur le Soleil). Au-delà de M = 3 : PHI, inchangé (la mesure
# le confirme : 0,0018 par magnitude de 3 à 4, 0,0031 de 4 à 5).
# Quantiles resserrés du côté lumineux : ligne i = quantile (i/63)³ (le shader tire x = 63 × racine cubique).
# Colonne 3 : part de géantes rouges à cette magnitude (0 au-delà de M = 4,5).
PHI_LUMINEUSES = [(-4.5, 5.6e-7), (-3.5, 1.7e-6), (-2.5, 5.6e-6), (-1.5, 2.0e-5), (-0.5, 6.0e-5), (0.5, 2.1e-4),
                  (1.5, 3.2e-4), (2.5, 7.8e-4)]
GEANTES = [(-4.5, 0.45), (-2.5, 0.50), (-1.5, 0.57), (-0.5, 0.50), (0.5, 0.57), (1.5, 0.19), (2.5, 0.09), (3.5, 0.03),
           (4.5, 0.0)]
def fonction_luminosite_r23():
    pts = PHI_LUMINEUSES + PHI
    M = np.linspace(-5.0, 17.5, 4501)
    phi = np.interp(M, [a for a, _ in pts], [b for _, b in pts])
    cdf = np.concatenate([[0], np.cumsum((phi[1:] + phi[:-1])/2*np.diff(M))]); total = cdf[-1]; cdf /= total
    mq = np.interp((np.arange(64)/63.0)**3, cdf, M)
    t = np.zeros((64, 4), dtype='<f4')
    t[:, 0] = mq
    t[:, 1] = np.interp(mq, MS_MV, MS_BV)
    t[:, 2] = np.log2(10**(-0.075*(mq - 4.8)))
    t[:, 3] = np.interp(mq, [a for a, _ in GEANTES], [b for _, b in GEANTES])
    return t, total + DENSITE_NAINES_BLANCHES, DENSITE_NAINES_BLANCHES/(total + DENSITE_NAINES_BLANCHES)

# ---------------------------------------------------------------- 2. amas globulaires (procéduraux)
# Positions : sphère de Plummer tronquée au rayon de marée. Luminosités : mélange simple de populations
# (géantes, branche horizontale, turnoff, séquence principale) calé sur la magnitude totale de l'amas.
POPS = [  # fraction des étoiles, Mv min, Mv max, B-V min, B-V max, rayon (R soleil)
    (0.001, -3.0, -1.0, 1.20, 1.60, 60.0),
    (0.005, -1.0,  1.5, 0.00, 1.00, 10.0),
    (0.040,  2.5,  4.0, 0.50, 0.65, 1.5),
    (0.954,  4.0, 10.0, 0.60, 1.40, 0.6)]

def amas_globulaire(centre, r_h, r_t, mv_tot, n_max=60000):
    L_tot = 10**(-0.4*(mv_tot - 4.83))
    L_moy = sum(f*np.mean(10**(-0.4*(np.linspace(a, b, 64) - 4.83))) for f, a, b, *_ in POPS)
    n_etoiles = L_tot/L_moy
    parts = []
    n_brillantes = int(n_etoiles*(POPS[0][0] + POPS[1][0]))
    for i, (f, a, b, c0, c1, R) in enumerate(POPS):
        if i < 2:   # géantes : une particule par étoile (elles font le scintillement)
            n, poids = int(n_etoiles*f), 1.0
        else:       # le reste : moins de particules, chacune porte la lumière de plusieurs étoiles
            n = max(1, int((n_max - n_brillantes)*f/(POPS[2][0] + POPS[3][0])))
            poids = n_etoiles*f/n
        mv = RNG.uniform(a, b, n) - 2.5*math.log10(poids)
        bv = RNG.uniform(c0, c1, n)
        parts.append((mv, bv, np.full(n, R)))
    mv = np.concatenate([p[0] for p in parts]); bv = np.concatenate([p[1] for p in parts])
    R = np.concatenate([p[2] for p in parts])
    a = r_h/1.305
    r = np.empty(0)
    while len(r) < len(mv):
        u = RNG.uniform(1e-6, 1.0, len(mv))
        rr = a/np.sqrt(u**(-2.0/3.0) - 1.0)
        r = np.concatenate([r, rr[rr < r_t]])
    r = r[:len(mv)]
    d = RNG.normal(size=(len(mv), 3)); d /= np.linalg.norm(d, axis=1, keepdims=True)
    return emballe(centre + d*r[:, None], mv, bv, R, False)

# ---------------------------------------------------------------- 2 bis. amas jeunes : les étoiles faibles que Gaia ne voit pas
# L'amas de la nébuleuse d'Orion compte environ 2 800 étoiles (Hillenbrand 1997) ; à 412 pc, Gaia DR4 14M n'en garde
# que les plus brillantes. On ajoute les naines K et M (pré-séquence principale), en sphère de Plummer étirée selon
# l'axe nord-sud (comme le filament d'Orion A), devant le front d'ionisation (celles de derrière sont cachées par le
# nuage moléculaire, que l'on ne dessine pas).
POPS_JEUNES = [  # fraction, Mv min, Mv max, B-V min, B-V max, rayon (R soleil)
    (0.15, 5.0, 7.0, 0.80, 1.30, 2.0),
    (0.45, 7.0, 10.0, 1.30, 1.70, 1.5),
    (0.40, 10.0, 14.0, 1.60, 2.00, 0.6)]

def amas_jeune(ra, de, d_pc, a_pc, r_t, n, etirement=1.5):
    a, d = math.radians(ra), math.radians(de)
    visee = np.array([math.cos(d)*math.cos(a), math.cos(d)*math.sin(a), math.sin(d)])
    est = np.array([-math.sin(a), math.cos(a), 0.0]); nord = np.cross(visee, est)
    mv, bv, R = [], [], []
    for f, m0, m1, c0, c1, rr in POPS_JEUNES:
        k = int(n*f)
        mv.append(RNG.uniform(m0, m1, k)); bv.append(RNG.uniform(c0, c1, k)); R.append(np.full(k, rr))
    mv, bv, R = np.concatenate(mv), np.concatenate(bv), np.concatenate(R)
    r = np.empty(0)
    while len(r) < len(mv):
        u = RNG.uniform(1e-6, 1.0, len(mv))
        rr_ = a_pc/np.sqrt(u**(-2.0/3.0) - 1.0)
        r = np.concatenate([r, rr_[rr_ < r_t]])
    r = r[:len(mv)]
    v = RNG.normal(size=(len(mv), 3)); v /= np.linalg.norm(v, axis=1, keepdims=True); v *= r[:, None]
    loc = np.stack([v[:, 0], v[:, 1]*etirement, -np.abs(v[:, 2])*0.8], 1)     # est, nord, visée (devant)
    pos = A_G @ (visee*d_pc) + loc @ np.stack([A_G @ est, A_G @ nord, A_G @ visee])
    return emballe(pos, mv, bv, R, False)

# ---------------------------------------------------------------- 3. galaxies proches en 3D (nuages diffus)
# Le Grand et le Petit Nuage de Magellan sont à 50-60 kpc : en traversant la galaxie on les voit bouger.
def base_ciel(ra, dec, pa_deg):
    n = unit_icrs(ra, dec)
    a, d = math.radians(ra), math.radians(dec)
    est = np.array([-math.sin(a), math.cos(a), 0.0])
    nord = np.array([-math.sin(d)*math.cos(a), -math.sin(d)*math.sin(a), math.cos(d)])
    p = math.radians(pa_deg)
    grand = math.cos(p)*nord + math.sin(p)*est          # grand axe apparent
    petit = -math.sin(p)*nord + math.cos(p)*est
    return A_G @ n, A_G @ grand, A_G @ petit

def galaxie_disque(ra, dec, dist_pc, v_tot, pa, incl, h, z0, r_max, n, bv, f_bulbe=0.0, s_bulbe=0.0,
                   barre=None):
    vis, grand, petit = base_ciel(ra, dec, pa)
    i = math.radians(incl)
    normale = math.cos(i)*(-vis) + math.sin(i)*petit     # disque incliné autour du grand axe
    e1 = grand; e2 = np.cross(normale, e1)
    n_b = int(n*f_bulbe); n_d = n - n_b
    if barre:   # (fraction, demi-longueur, demi-largeur)
        n_bar = int(n*barre[0]); n_d -= n_bar
    r = RNG.gamma(2.0, h, n_d); r = np.where(r > r_max, RNG.uniform(0, r_max, n_d), r)
    th = RNG.uniform(0, 2*math.pi, n_d)
    pts = [np.outer(r*np.cos(th), e1) + np.outer(r*np.sin(th), e2) + np.outer(RNG.laplace(0, z0, n_d), normale)]
    if n_b:
        pts.append(RNG.normal(0, s_bulbe, (n_b, 3)))
    if barre:
        pts.append(np.outer(RNG.normal(0, barre[1], n_bar), e1) + np.outer(RNG.normal(0, barre[2], n_bar), e2)
                   + np.outer(RNG.normal(0, barre[2]*0.5, n_bar), normale))
    pts = np.concatenate(pts) + vis*dist_pc
    mv = (v_tot - 5*math.log10(dist_pc/10.0)) + 2.5*math.log10(len(pts))
    b = np.clip(RNG.normal(bv, 0.12, len(pts)), BV_MIN, BV_MAX)
    return emballe(pts, np.full(len(pts), mv), b, np.zeros(len(pts)), True)

def petit_nuage(n=30000):
    vis, grand, petit = base_ciel(13.187, -72.829, 45)
    pts = (np.outer(RNG.normal(0, 3000, n), vis*0.8 + grand*0.6) + np.outer(RNG.normal(0, 900, n), petit)
           + np.outer(RNG.normal(0, 1200, n), grand)) + vis*62400.0
    mv = (2.7 - 5*math.log10(62400/10.0)) + 2.5*math.log10(n)
    b = np.clip(RNG.normal(0.45, 0.12, n), BV_MIN, BV_MAX)
    return emballe(pts, np.full(n, mv), b, np.zeros(n), True)

# ---------------------------------------------------------------- 4. fond extragalactique (OpenNGC)
# Galaxies « à l'infini » : direction + ellipse apparente (grand/petit axe en radians) + flux apparent.
EXCLUES = {'NGC0224', 'NGC0598', 'NGC0292', 'ESO056-115'}   # M31, M33, PNM, GNM : déjà en 3D
def lire_galaxies(dossier):
    out = []
    for fic in ('NGC.csv', 'addendum.csv'):
        with open(os.path.join(dossier, fic), encoding='utf-8') as f:
            for r in csv.DictReader(f, delimiter=';'):
                if r['Type'] not in ('G', 'GPair', 'GTrpl', 'GGroup') or r['Name'] in EXCLUES:
                    continue
                try:
                    ra, dec = hms(r['RA']), dms(r['Dec'])
                except ValueError:
                    continue
                v, b, k = r['V-Mag'], r['B-Mag'], r['K-Mag']
                if v: mag = float(v)
                elif b: mag = float(b) - 0.85
                elif k: mag = float(k) + 3.0
                else: continue
                bv = float(b) - float(v) if (b and v) else 0.85
                maj = float(r['MajAx']) if r['MajAx'] else 0.4
                mi = float(r['MinAx']) if r['MinAx'] else maj
                pa = float(r['PosAng']) if r['PosAng'] else RNG.uniform(0, 180)
                n, gr, pe = base_ciel(ra, dec, pa)
                s = math.radians(1/60.0)/5.0          # sigma ≈ D25/5 (D25 en minutes d'arc)
                out.append((n, gr*maj*s, pe*mi*s, 10**(-0.4*mag), bv))
    rec = np.zeros(len(out), dtype=[('n', '<f4', 3), ('a', '<f4', 3), ('b', '<f4', 3), ('f', '<f4'), ('c', '<u4'), ('x', '<u4')])
    for i, (n, a, b, f, bv) in enumerate(out):
        rec[i] = (n, a, b, f, indice_couleur(np.clip(bv, BV_MIN, BV_MAX)), 0)
    return rec

# ---------------------------------------------------------------- 5. destinations
# nom ; type ; AD ; Déc ; distance (AL) ; distance de vue (AL). Étoile : position reprise du catalogue.
DEST = [
    ('Soleil', 'etoile', '*Sol', 'auto ; 1 ; 0.65 ; 4.83 ; 1.0'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Alpha du Centaure', 'etoile', '*Rigil Kentaurus', 'auto ; 1.22 ; 0.71 ; 4.38 ; 1.08'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Sirius', 'etoile', '*Sirius', 'auto ; 1.71 ; 0.00 ; 1.42 ; 2.06'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Véga', 'etoile', '*Vega', 'auto ; 2.5 ; 0.00 ; 0.58 ; 2.15'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Arcturus', 'etoile', '*Arcturus', 'auto ; 25.4 ; 1.23 ; -0.30 ; 1.08'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Aldébaran', 'etoile', '*Aldebaran', 'auto ; 44.1 ; 1.54 ; -0.64 ; 1.16'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Bételgeuse', 'etoile', '*Betelgeuse', 'auto ; 764 ; 1.85 ; -5.85 ; 16.5'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Rigel', 'etoile', '*Rigel', 'auto ; 78.9 ; -0.03 ; -7.84 ; 21'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Antarès', 'etoile', '*Antares', 'auto ; 680 ; 1.83 ; -5.28 ; 13'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Deneb', 'etoile', '*Deneb', 'auto ; 203 ; 0.09 ; -8.38 ; 19'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Étoile Polaire', 'etoile', '*Polaris', 'auto ; 37.5 ; 0.60 ; -3.60 ; 5.4'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Canopus', 'etoile', '*Canopus', 'auto ; 71 ; 0.15 ; -5.71 ; 9.0'),   # vue auto ; rayon (R☉) ; B-V ; Mv ; masse (M☉)
    ('Pléiades (M45)', 'amas_ouvert', '03:47:24 +24:07:00 444', 45),
    ('Hyades', 'amas_ouvert', '04:26:54 +15:52:00 153', 30),
    ('La Ruche (M44)', 'amas_ouvert', '08:40:24 +19:40:00 577', 30),
    ("Amas d'Alpha Persei", 'amas_ouvert', '03:27:00 +49:07:00 570', 40),
    ('Pléiades du Sud (IC 2602)', 'amas_ouvert', '10:42:58 -64:24:00 480', 25),
    ('Amas de la Chevelure de Bérénice', 'amas_ouvert', '12:25:00 +26:00:00 280', 30),
    ('Amas de Ptolémée (M7)', 'amas_ouvert', '17:53:51 -34:47:36 980', 30),
    ('Double amas de Persée', 'amas_ouvert', '02:20:00 +57:08:00 7500', 60),
    ("Nébuleuse d'Orion (M42)", 'nebuleuse_emission', '05:35:17.3 -05:23:28 1344', 40),
    ('Tête de Cheval (B33)', 'nebuleuse_sombre', '05:40:59 -02:27:30 1375', 15),
    ('Nébuleuse de la Californie', 'nebuleuse_emission', '04:03:18 +36:25:18 1000', 60),
    ("Nébuleuse de l'Amérique du Nord", 'nebuleuse_emission', '20:59:17 +44:31:44 2590', 80),
    ('Nébuleuse de la Lagune (M8)', 'nebuleuse_emission', '18:03:37 -24:23:12 4100', 80),
    ('Nébuleuse Trifide (M20)', 'nebuleuse_emission', '18:02:23 -23:01:48 4100', 40),
    ("Nébuleuse de l'Aigle (M16)", 'nebuleuse_emission', '18:18:48 -13:49:00 5700', 60),
    ('Nébuleuse de la Rosette', 'nebuleuse_emission', '06:33:45 +04:59:54 5200', 100),
    ('Nébuleuse de la Carène', 'nebuleuse_emission', '10:45:08.5 -59:52:04 7500', 200),
    ("Nébuleuse de l'Hélice", 'nebuleuse_planetaire', '22:29:38.5 -20:50:14 650', 3),
    ("Nébuleuse de l'Haltère (M27)", 'nebuleuse_planetaire', '19:59:36.3 +22:43:16 1360', 4),
    ("Nébuleuse de l'Anneau (M57)", 'nebuleuse_planetaire', '18:53:35.1 +33:01:45 2570', 3),
    ('Dentelles du Cygne', 'reste_supernova', '20:45:38 +30:42:30 2400', 120),
    ('Nébuleuse du Crabe (M1)', 'reste_supernova', '05:34:31.9 +22:00:52 6500', 15),
    ('Nuage de Rho Ophiuchi', 'nebuleuse_sombre', '16:25:35 -23:26:50 460', 30),
    ('Sac à Charbon', 'nebuleuse_sombre', '12:50:00 -62:30:00 600', 60),
]
# Amas globulaires : AD, Déc, distance (kpc, Baumgardt & Vasiliev 2021), r_h, r_t (pc), Mv totale (Harris 2010)
GLOB = [
    ("Amas d'Hercule (M13)", '16:41:41.24', '+36:27:35.5', 7.42, 3.6, 45, -8.55, 110),
    ('M4', '16:23:35.22', '-26:31:32.7', 1.85, 2.3, 28, -7.19, 70),
    ('M22', '18:36:23.94', '-23:54:17.1', 3.30, 3.2, 31, -8.50, 80),
    ('Oméga du Centaure', '13:26:47.24', '-47:28:46.5', 5.43, 7.9, 75, -10.26, 160),
    ('47 Toucan', '00:24:05.36', '-72:04:53.2', 4.52, 4.2, 55, -9.42, 120),
    ('M5', '15:18:33.22', '+02:04:51.7', 7.48, 3.85, 52, -8.81, 110),
]

def fmt_hms(deg):
    t = int(round((deg % 360.0)/15.0*36000)) % (24*36000)          # dixièmes de seconde
    return f'{t//36000:02d}:{(t//600) % 60:02d}:{(t % 600)/10:04.1f}'
def fmt_dms(deg):
    sg = '-' if deg < 0 else '+'; t = int(round(abs(deg)*3600))
    return f'{sg}{t//3600:02d}:{(t//60) % 60:02d}:{t % 60:02d}'

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--etoiles', nargs='+', required=True)
    ap.add_argument('--gaia-npz', help='étoiles déjà converties par importer_gaiasky.py (remplacent --etoiles)')
    ap.add_argument('--ngc', required=True)
    ap.add_argument('--sortie', required=True)
    ap.add_argument('--destinations')
    ap.add_argument('--destinations-nebuleuses', help='lignes écrites par preparer_nebuleuses.py')
    ap.add_argument('--destinations-trous-noirs', help='lignes écrites par trous_noirs.py (0.7)')
    a = ap.parse_args()
    pos, am, bv, hip, noms = lire_etoiles(a.etoiles, brut=True)
    if a.gaia_npz:                                    # Gaia DR4 (Gaia Sky) : remplace AT-HYG ; les noms restent ceux d'AT-HYG
        z = np.load(a.gaia_npz)
        # étoiles Hipparcos absentes de cette sélection (θ1 Ori C, par exemple) : reprises d'AT-HYG
        dans_dr4 = np.isin(hip, z['hip'][z['hip'] > 0])
        ajout = (hip > 0) & ~dans_dr4
        print(f"  {ajout.sum()} étoiles Hipparcos absentes de Gaia DR4 14M, reprises d'AT-HYG")
        pos = np.concatenate([z['gal'].astype(np.float64), pos[ajout]])
        am = np.concatenate([z['mabs'].astype(np.float64), am[ajout]])
        bv = np.concatenate([np.clip(z['bv'].astype(np.float64), BV_MIN, BV_MAX), bv[ajout]])
        # le Soleil lui-même (absent de Gaia) et les étoiles centrales des nébuleuses
        pos = np.concatenate([pos, np.zeros((1, 3))]); am = np.append(am, 4.83); bv = np.append(bv, 0.65)
        pc_, mc_, cc_ = etoiles_centrales(pos)
        pos = np.concatenate([pos, pc_]); am = np.concatenate([am, mc_]); bv = np.concatenate([bv, cc_])
    pos, am = regrouper_amas(pos, am)
    bords = bords_du_catalogue(pos)
    etoiles = emballe(pos, am, bv, rayon(am, bv), False)
    lignes = ['# GaiaVoyage — destinations. Une ligne par destination, champs séparés par « ; ».',
              '# nom ; type ; ascension droite (h:m:s) ; déclinaison (d:m:s) ; distance du Soleil (AL) ; distance de vue (AL)',
              '#   étoile, en plus : rayon (rayons du Soleil) ; B-V ; magnitude absolue V ; masse (masses solaires)',
              '#   trou noir, en plus : masse (masses solaires) ; nature du compagnon ; B-V du compagnon ; période (jours)',
              "# Distance de vue « auto » : selon la masse. Étoile (0.9) : 1 masse solaire -> disque de 18 % de la largeur de",
              "# l'écran, 20 masses -> 33 %. Trou noir : 6 masses -> ombre de 2 % (petit), 25 -> 10 %, 37 -> 15 % (voir PLAN.txt).",
              '# Les lignes commençant par # sont ignorées. On peut en ajouter : le programme les lit au démarrage.', '']
    for nom, typ, src, vue in DEST:
        if src.startswith('*'):
            p, ra, dec, d = noms[src[1:]]
            lignes.append(f'{nom} ; {typ} ; {fmt_hms(ra)} ; {fmt_dms(dec)} ; {d*AL_PAR_PC:.1f} ; {vue}')
        else:
            ad, de, dist = src.split()
            lignes.append(f'{nom} ; {typ} ; {ad} ; {de} ; {dist} ; {vue}')
    # nébuleuses en volume : coordonnées et distances de vue préparées avec elles (preparer_nebuleuses.py)
    if a.destinations_nebuleuses:
        for l in open(a.destinations_nebuleuses, encoding='utf-8'):
            if not l.strip() or l.startswith('#'): continue
            nom = l.split(';')[0].strip()
            k = next((i for i, x in enumerate(lignes) if x.split(';')[0].strip() == nom), None)
            if k is None: lignes.append(l.rstrip('\n'))
            else: lignes[k] = l.rstrip('\n')
    # les deux bords du catalogue (touche V : traversée)
    for nom, ra, de, dpc in bords:
        lignes.append(f'{nom} ; extremite ; {fmt_hms(ra)} ; {fmt_dms(de)} ; {dpc*AL_PAR_PC:.0f} ; 50')
    amas = []
    for nom, ad, de, kpc, rh, rt, mv, vue in GLOB:
        centre = A_G @ unit_icrs(hms(ad), dms(de))*kpc*1000.0
        amas.append(amas_globulaire(centre, rh, rt, mv))
        lignes.append(f'{nom} ; amas_globulaire ; {ad} ; {de} ; {kpc*1000*AL_PAR_PC:.0f} ; {vue}')
    amas.append(amas_jeune(83.8186, -5.3897, 412.07, 0.5, 3.5, 2400))    # amas de la nébuleuse d'Orion
    # 0.5 : les Nuages de Magellan viennent de la carte de Gaia (fond de ciel, Donnees/voie_lactee.png) ;
    # M31 et M33, que Gaia voit à peine, restent des modèles 3D.
    nuages = [galaxie_disque(10.685, 41.269, 765000, 3.44, 38, 77, 5300, 400, 25000, 80000, 0.80, 0.25, 900),
              galaxie_disque(23.462, 30.660, 850000, 5.72, 23, 55, 1500, 200, 8000, 25000, 0.55)]
    tout = np.concatenate([etoiles] + amas + nuages)
    gal = lire_galaxies(a.ngc)
    lut = np.zeros((256, 4), dtype='<f4')
    for i in range(256):
        lut[i, :3] = couleur_T(bv_vers_T(BV_MIN + (BV_MAX - BV_MIN)*i/255.0))
    fdl, rho, f_nb = fonction_luminosite()
    # Règle de sélection du catalogue, pour que le complément n'ajoute pas d'étoiles déjà présentes : magnitude
    # séparant « brillantes » et « faibles », erreur de parallaxe relative admise pour chacune.
    # Gaia DR4 14M : G < 13,1 et erreur < 20 %, ou erreur < 1 %. AT-HYG : tout jusqu'à V = 11,5 (complet), rien après.
    selection = (13.1, 0.2, 0.01) if a.gaia_npz else (11.5, 1e9, 0.0)
    taille = ecrire_ciel(os.path.join(a.sortie, 'ciel.bin'), tout, gal, lut, fdl, rho, f_nb, selection)   # version 5
    if a.destinations_trous_noirs:
        lignes += ['', '# Trous noirs dormants révélés par Gaia (DR4, décembre 2026 ; les 3 premiers avant) : aucun ne se nourrit,',
                   "# on les a trouvés au mouvement de leur compagnon. Position : à 1' près (identifiant Gaia) ; distance : parallaxe."]
        lignes += [l.rstrip('\n') for l in open(a.destinations_trous_noirs, encoding='utf-8') if l.strip()]
    if a.destinations:
        with open(a.destinations, 'w', encoding='utf-8') as f:
            f.write('\n'.join(lignes) + '\n')
    print(f"étoiles réelles {len(etoiles)}, points d'amas {sum(len(x) for x in amas)}, "
          f"points de galaxies 3D {sum(len(n) for n in nuages)}, galaxies lointaines {len(gal)}")
    print(f"densité locale du complément {rho:.4f} étoiles/pc³ (naines blanches {f_nb:.1%})")
    print(f'ciel.bin : {taille:,} octets')

if __name__ == '__main__':
    main()
