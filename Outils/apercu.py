#!/usr/bin/env python3
# GaiaVoyage 0.6 — rendu de RÉFÉRENCE sur le processeur (lent, mais lisible).
# Mêmes formules que le shader Metal : sert à vérifier les calculs et à régler les paramètres.
# (Le complément procédural utilise ici le générateur aléatoire de numpy : mêmes lois, autres tirages.)
#
# Usage : python3 apercu.py <ciel.bin> <sortie.png> <scène> [nebuleuses.bin] [gain] [niveau de luminosité]
#   scènes : soleil_orion, pleiades, vol, orion_lunette (vue de la Terre, champ de 4°),
#            orion_face, orion_cote, orion_dos (à 40 AL de M42), orion_approche (à 200 AL)

import struct, sys, math, os
import numpy as np
from PIL import Image

PC = 1.0/3.26156                       # 1 AL en parsecs
P = dict(                              # valeurs par défaut (identiques à reglages.txt)
    magnitude_limite=10.0, gain_diffus=100.0, sigma_coeur=0.605,
    halo1_poids=0.040, halo1_sigma=3.6, halo2_poids=0.0060, halo2_sigma=16.8,
    halo_lum=0.35, halo_lum_ref=3.0, halo_lum_max=8.0, contraste=1.06,
    saturation=1.6, diametre_max=5.0, taille_ref_AL=3.0, champ=60.0, seuil=0.001,
    aigrettes=0.002, aigrettes_longueur=14.0, aigrettes_magnitude=0.0, aigrettes_angle=45.0,
    complement=1.0, complement_rayon_AL=300.0, complement_cellule_AL=30.0,
    extinction_kpc=0.7, nebuleuses=12.0, nebuleuses_pas=128, luminosite=0,
    voie_lactee=25.6, voie_lactee_rayon_AL=35000.0, voie_lactee_couleur=0.75, voie_lactee_decalage=-2.0,
    rougeur=0.5, halpha=0.10,          # 0.7
    # r23 : règles du jeu de données (entrée « regles » ; ici : MEDIUM avant r23 = tous les halos, DR4 entier)
    halo_bv=9.0, halo_absolue=-99.0, halo_mag=-99.0, complement_jeu=1.0, complement_mag=99.0,
    complement_soleil_pc=0.0, complement_absolue=-99.0, complement_bulle_pc=0.0, bulles=())

def lire_regles(chemin):               # entrée « regles » d'un jeu (texte « cle = valeur », « bulle = x y z »)
    r = dict(bulles=[])
    for l in open(chemin, encoding='ascii'):
        l = l.split('#')[0]
        if '=' not in l: continue
        k, v = [x.strip() for x in l.split('=', 1)]
        if k == 'bulle': r['bulles'].append([float(x) for x in v.split()])
        elif k == 'complement': r['complement_jeu'] = float(v)
        else: r[k] = float(v)
    return r

def reglage_lumineux(p):                # luminosité (flèches) : exposition × 1,25 et gamma × 0,97 par cran
    gamma = 0.97**p.get('luminosite', 0)
    return 1.25**p.get('luminosite', 0), gamma, p['seuil']**(1/gamma)

def lire(chemin):
    b = open(chemin, 'rb').read()
    _, ver, ne, ng, ol, oe, og, of, rho, fnb, lim, pbr, pfa = struct.unpack_from('<4sIIIIIIIfffff', b, 0)
    assert ver in (2, 3, 4, 5)             # 0.11 : version 4, étoiles sur 6 octets ; 0.12 : version 5, 8 octets
    if lim <= 0: lim, pbr, pfa = 11.5, 1e9, 0.0          # ancien fichier (AT-HYG)
    lut = np.frombuffer(b, '<f4', 256*4, ol).reshape(256, 4)[:, :3]
    fdl = np.frombuffer(b, '<f4', 64*4, of).reshape(64, 4)
    v3 = None
    if ver == 2:
        et = np.frombuffer(b, dtype=[('p', '<f4', 3), ('k', '<u4')], count=ne, offset=oe)
    else:
        et = None                         # décodées à la demande (toutes, ou celles du choix des feuilles)
        nf, o_f, o_t, o_r, o_l, o_c, o_ce = struct.unpack_from('<7I', b, 52)
        rec = np.frombuffer(b, np.float32, nf*8, o_f).reshape(nf, 8)
        mots = (np.frombuffer(b, np.uint16, ne*3, oe).reshape(ne, 3) if ver == 4
                else np.frombuffer(b, np.uint32, ne*2, oe).reshape(ne, 2))          # versions 3 et 5 : 8 octets
        v3 = dict(nf=nf, ver=ver, rec=rec, recu=rec.view(np.uint32), mots=mots,
                  ray=np.frombuffer(b, np.uint8, 512*64, o_r),
                  T=np.frombuffer(b, np.uint16, nf*32, o_t).reshape(nf, 32).astype(np.int64),
                  L=np.frombuffer(b, np.float32, nf*32, o_l).reshape(nf, 32).astype(np.float64),
                  C=np.frombuffer(b, np.uint8, nf*32, o_c).reshape(nf, 32),
                  Ce=np.frombuffer(b, np.float32, nf*4, o_ce).reshape(nf, 4).astype(np.float64))
    ga = np.frombuffer(b, dtype=[('n', '<f4', 3), ('a', '<f4', 3), ('b', '<f4', 3), ('f', '<f4'), ('c', '<u4'), ('x', '<u4')], count=ng, offset=og)
    return dict(lut=lut, fdl=fdl, et=et, v3=v3, ne=ne, ga=ga, rho=rho, fnb=fnb, selection=(lim, pbr, pfa))

# ciel.bin v3 (8 octets par étoile) et v4 (0.11, 6 octets) : positions relatives à leur feuille d'octree (voir
# preparer_donnees.py). On reconstruit ici le format d'avant (position en flottants + mot de 32 bits), comme le
# fait le shader. Version 4 : magnitude entière d'après le rang de l'étoile dans sa feuille et la table de comptage.
def decoder_v3(v3, idx=None, feuille=None):
    rec, recu, ray = v3['rec'], v3['recu'], v3['ray']
    if idx is None:                                    # toutes les étoiles
        feuille = np.repeat(np.arange(v3['nf']), recu[:, 5].astype(np.int64)); mots = v3['mots']
        idx = np.arange(len(mots))
    else:
        mots = v3['mots'][idx]
    if v3.get('ver', 3) == 5:                          # 0.12 : positions sur 17 bits, le reste comme la version 4
        lo, hi = mots[:, 0].astype(np.uint32), mots[:, 1].astype(np.uint32)
        q = np.stack([lo & 0x1FFFF, (lo >> 17) | ((hi & 3) << 15), (hi >> 2) & 0x1FFFF], 1).astype(np.float32)
        p = rec[feuille, :3] + (q/np.float32(65535.5) - np.float32(1.0))*rec[feuille, 3:4]
        rang = np.asarray(idx, np.int64) - recu[feuille, 4].astype(np.int64)
        j = np.empty(len(mots), np.int64)
        for a in range(0, len(mots), 1_000_000):
            z = slice(a, a + 1_000_000)
            j[z] = (v3['T'][feuille[z]] <= rang[z, None]).sum(1)
        frac = (hi >> 19) & 15
        m9 = np.where(j >= 1, 16*(3 + j) + frac, (frac << 2) + 2).astype(np.uint32)
        c6 = (hi >> 23) & 63
        dif = (hi >> 29) & 1
        qm = np.clip(np.round((-14.0 + 0.0625*m9 + 20.0)*1000.0), 0, 65535).astype(np.uint32)
        et = np.zeros(len(mots), dtype=[('p', '<f4', 3), ('k', '<u4')])
        et['p'] = p
        et['k'] = qm | ((c6*4 + 2) << 16) | (ray[(np.minimum(m9, 511) << 6) | c6].astype(np.uint32) << 24) | (dif << 31)
        return et
    if v3.get('ver', 3) == 4:
        q = (mots & 0xFFF).astype(np.float32)
        p = rec[feuille, :3] + (q/np.float32(2047.5) - np.float32(1.0))*rec[feuille, 3:4]
        rang = np.asarray(idx, np.int64) - recu[feuille, 4].astype(np.int64)
        j = np.empty(len(mots), np.int64)
        for a in range(0, len(mots), 1_000_000):
            z = slice(a, a + 1_000_000)
            j[z] = (v3['T'][feuille[z]] <= rang[z, None]).sum(1)
        frac = (mots[:, 0] >> 12).astype(np.uint32)
        m9 = np.where(j >= 1, 16*(3 + j) + frac, (frac << 2) + 2).astype(np.uint32)
        c6 = ((((mots[:, 1] >> 12).astype(np.uint32)) << 2) | ((mots[:, 2] >> 12) & 3)).astype(np.uint32)
        dif = ((mots[:, 2] >> 14) & 1).astype(np.uint32)
        qm = np.clip(np.round((-14.0 + 0.0625*m9 + 20.0)*1000.0), 0, 65535).astype(np.uint32)
        et = np.zeros(len(mots), dtype=[('p', '<f4', 3), ('k', '<u4')])
        et['p'] = p
        et['k'] = qm | ((c6*4 + 2) << 16) | (ray[(m9 << 6) | c6].astype(np.uint32) << 24) | (dif << 31)
        return et
    q = np.stack([mots[:, 0] & 0xFFFF, mots[:, 0] >> 16, mots[:, 1] & 0xFFFF], 1).astype(np.float32)
    p = rec[feuille, :3] + (q/np.float32(32767.5) - np.float32(1.0))*rec[feuille, 3:4]
    m9 = (mots[:, 1] >> 16) & 0x1FF; c6 = (mots[:, 1] >> 25) & 0x3F; dif = mots[:, 1] >> 31
    qm = np.clip(np.round((-14.0 + 0.0625*m9 + 20.0)*1000.0), 0, 65535).astype(np.uint32)
    et = np.zeros(len(mots), dtype=[('p', '<f4', 3), ('k', '<u4')])
    et['p'] = p
    et['k'] = qm | ((c6*4 + 2) << 16) | (ray[(m9 << 6) | c6].astype(np.uint32) << 24) | (dif << 31)
    return et

def choisir_feuilles(ciel, cam, cam_av, W, H, p, expo, seuil, budget):
    # Même calcul que Rendu.choisirFeuilles (Swift) : feuilles dans le champ, étoiles assez lumineuses vues du point
    # le plus proche, coupure relevée pour tenir le budget ; lueurs des étoiles non lues.
    v3 = ciel['v3']; rec = v3['rec']; recu = v3['recu']; T = v3['T']; L = v3['L']; Ce = v3['Ce']
    C_ = rec[:, :3].astype(np.float64); h = rec[:, 3].astype(np.float64); R_ = h*1.7320508
    nb = recu[:, 5].astype(np.int64); dif = (recu[:, 6] & 1) != 0
    f = (W/2)/math.tan(math.radians(p['champ'])/2); s0 = p['sigma_coeur']**2 + 1/12.0
    tx, ty = (W/2 + 400)/f, (H/2 + 400)/f; nx, ny = math.sqrt(1 + tx*tx), math.sqrt(1 + ty*ty)
    def champ(pos, Rc):
        v = C_ - pos; z = v @ Rc[2]
        return (z >= -R_) & ((np.abs(v @ Rc[0]) - z*tx)/nx <= R_) & ((np.abs(v @ Rc[1]) - z*ty)/ny <= R_)
    idx = np.where(champ(*cam) | champ(*cam_av))[0]
    v = C_[idx] - cam[0]
    d = np.maximum(np.linalg.norm(np.maximum(np.abs(v) - h[idx, None], 0), axis=1), 1e-3)
    K0 = 2e-4
    m0 = -2.5*math.log10(K0*seuil/expo) - 5*np.log10(d/10) + np.where(dif[idx], 2.5*math.log10(p['gain_diffus']), 0)
    def compte(m):
        x = m + 10; out = np.empty(len(x), np.int64)
        tout = ~(x < 31); bas = x <= 0; mil = ~tout & ~bas
        out[tout] = nb[idx[tout]]; out[bas] = T[idx[bas], 0]
        j = x[mil].astype(int); fr = x[mil] - j; a = T[idx[mil], j]; c = T[idx[mil], j + 1]
        out[mil] = np.minimum(np.ceil(a + (c - a)*fr).astype(np.int64), nb[idx[mil]])
        return out
    s = 0.0
    if compte(m0).sum() > budget:
        lo, hi = 0.0, 4.0
        while compte(m0 - hi).sum() > budget and hi < 64: lo, hi = hi, hi*2
        for _ in range(12):
            m = 0.5*(lo + hi)
            if compte(m0 - m).sum() > budget: lo = m
            else: hi = m
        s = hi
    m = m0 - s; cnt = compte(m)
    debut = recu[idx, 4].astype(np.int64)
    etoiles = np.concatenate([np.arange(a, a + c) for a, c in zip(debut, cnt) if c > 0]) if cnt.sum() else np.zeros(0, int)
    feuille = np.repeat(idx, cnt)
    # lueurs
    x = m + 10; lum = np.zeros(len(idx)); jj = np.zeros(len(idx), int)
    bas = x <= 0; lum[bas] = L[idx[bas], 0]
    mil = (x > 0) & (x < 31); j = x[mil].astype(int); fr = x[mil] - j
    lum[mil] = L[idx[mil], j] + (L[idx[mil], j + 1] - L[idx[mil], j])*fr; jj[mil] = j + (fr > 0.5)
    lum[cnt >= nb[idx]] = 0
    lum = lum*np.where(dif[idx], p['gain_diffus'], 1.0)
    lueurs = dict(c=Ce[idx, :3], sig=Ce[idx, 3], lum=lum, coul=v3['C'][idx, np.minimum(jj, 31)])
    ok = lum > 0
    lueurs = {k_: a_[ok] for k_, a_ in lueurs.items()}
    return etoiles, feuille, K0*10**(0.4*s), s, lueurs

def base(pos, cible):
    f = cible - pos; f /= np.linalg.norm(f)
    r = np.cross(f, [0, 0, 1.0]); r /= np.linalg.norm(r)
    return np.stack([r, np.cross(r, f), f])          # lignes : droite, haut, avant

def erf(x):  # Abramowitz & Stegun 7.1.26 — la même approximation que dans le shader
    s = np.sign(x); x = np.abs(x); t = 1.0/(1.0 + 0.3275911*x)
    y = 1.0 - (((((1.061405429*t - 1.453152027)*t) + 1.421413741)*t - 0.284496736)*t + 0.254829592)*t*np.exp(-x*x)
    return s*y

def noyau(x, y, p0x, p0y, dx, dy, a11, a12, a22):
    # Gaussienne 2D (matrice inverse de covariance A) déplacée de p0 à p0+d pendant la pose, moyennée dans le temps.
    yx, yy = x - p0x, y - p0y
    a = dx*(a11*dx + a12*dy) + dy*(a12*dx + a22*dy)
    b = dx*(a11*yx + a12*yy) + dy*(a12*yx + a22*yy)
    c = yx*(a11*yx + a12*yy) + yy*(a12*yx + a22*yy)
    nrm = np.sqrt(np.maximum(a11*a22 - a12*a12, 1e-20))/(2*math.pi)
    fixe = nrm*np.exp(-0.5*c)
    aa = np.maximum(a, 1e-12); r2a = np.sqrt(2*aa)
    flou = nrm*np.exp(-0.5*np.maximum(c - b*b/aa, 0))*np.sqrt(math.pi/(2*aa))*(erf((aa - b)/r2a) + erf(b/r2a))
    return np.where(a < 1e-6, fixe, flou)

def doux(x):
    x = np.clip(x, 0, 1); return x*x*(3 - 2*x)

def gamma_lum(a, g):                   # luminosité : gamma sur la luminance, couleurs inchangées (comme fsFinal)
    if abs(g - 1) < 0.001: return a
    l = a @ np.array([0.2126, 0.7152, 0.0722])
    return a*np.where(l > 1e-20, np.power(np.maximum(l, 1e-20), g - 1), 0)[..., None]

class Image_:
    # acc : étoiles et nébuleuses ; ciel : lueur de la Voie lactée, avec son propre gamma (0.6)
    def __init__(s, W, H, gamma=1.0, gamma_ciel=1.0):
        s.W, s.H, s.gamma, s.gamma_ciel = W, H, gamma, gamma_ciel
        s.acc = np.zeros((H, W, 3), np.float64); s.ciel = None

    def splats(s, p0, d, A, w, col, rayon):
        lo = np.floor(np.minimum(p0, p0 + d) - rayon[:, None]).astype(int)
        hi = np.ceil(np.maximum(p0, p0 + d) + rayon[:, None]).astype(int)
        taille = np.max(hi - lo, axis=1) + 1
        for k in (4, 8, 16, 32, 64, 128, 256, 512, 1024):
            sel = np.where((taille <= k) & (taille > k//2 if k > 4 else taille <= k))[0]
            for i0 in range(0, len(sel), max(1, 400000//(k*k))):
                j = sel[i0:i0 + max(1, 400000//(k*k))]
                ox, oy = np.meshgrid(np.arange(k), np.arange(k))
                px = lo[j, 0][:, None, None] + ox[None]; py = lo[j, 1][:, None, None] + oy[None]
                v = noyau(px + 0.5, py + 0.5, p0[j, 0][:, None, None], p0[j, 1][:, None, None],
                          d[j, 0][:, None, None], d[j, 1][:, None, None],
                          A[j, 0][:, None, None], A[j, 1][:, None, None], A[j, 2][:, None, None]) * w[j][:, None, None]
                ok = (px >= 0) & (px < s.W) & (py >= 0) & (py < s.H) & (v > 0)
                jj = np.broadcast_to(np.arange(len(j))[:, None, None], v.shape)[ok]
                for c in range(3):
                    np.add.at(s.acc[:, :, c], (py[ok], px[ok]), v[ok]*col[j, c][jj])

    def pixels(s, q, e):        # dépôt sur un seul pixel (étoiles invisibles une à une : elles ne font que la lueur)
        px = np.floor(q[:, 0]).astype(int); py = np.floor(q[:, 1]).astype(int)
        ok = (px >= 0) & (px < s.W) & (py >= 0) & (py < s.H)
        for c in range(3):
            np.add.at(s.acc[:, :, c], (py[ok], px[ok]), e[ok, c])

    def points(s, q, e):        # dépôt bilinéaire sur les 4 pixels les plus proches (même règle que « deposer »)
        x0 = np.floor(q[:, 0] - 0.5).astype(int); y0 = np.floor(q[:, 1] - 0.5).astype(int)
        for dx in (0, 1):
            for dy in (0, 1):
                px, py = x0 + dx, y0 + dy
                w = np.maximum(1 - np.abs(px + 0.5 - q[:, 0]), 0)*np.maximum(1 - np.abs(py + 0.5 - q[:, 1]), 0)
                ok = (px >= 0) & (px < s.W) & (py >= 0) & (py < s.H)
                for c in range(3):
                    np.add.at(s.acc[:, :, c], (py[ok], px[ok]), (w*e[:, c])[ok])

    def png(s, chemin, graine=1):
        a = gamma_lum(np.maximum(s.acc, 0), s.gamma)
        if s.ciel is not None: a = a + gamma_lum(np.maximum(s.ciel, 0), s.gamma_ciel)
        x = 1.0 - np.exp(-a)                                         # courbe de réponse (« film »)
        e = np.where(x <= 0.0031308, 12.92*x, 1.055*np.power(np.maximum(x, 0), 1/2.4) - 0.055)   # lumière -> valeur sRGB
        rng = np.random.default_rng(graine)
        e = e*255.0 + (rng.random(e.shape) - rng.random(e.shape))   # tramage triangulaire ±1 niveau
        Image.fromarray(np.clip(np.round(e), 0, 255).astype(np.uint8)).save(chemin)

def complement(ciel, pos, p):
    # Même loi que le noyau « complement » du shader (tirages numpy au lieu de PCG).
    fdl = ciel['fdl']; S = p['complement_cellule_AL']*PC; R = p['complement_rayon_AL']*PC
    rho0 = ciel['rho']*p['complement']*p.get('complement_jeu', 1.0); N = int(math.ceil(R/S)) + 1
    r23 = fdl[0, 0] < 0                 # table r23 (M -5 à 17,5, quantiles au cube, géantes en colonne 3)
    c0 = np.floor(pos/S).astype(int)
    pts, mv, bv, lr = [], [], [], []
    for ix in range(-N, N + 1):
        for iy in range(-N, N + 1):
            for iz in range(-N, N + 1):
                c = c0 + np.array([ix, iy, iz]); coin = c*S; centre = coin + 0.5*S
                if np.linalg.norm(centre - pos) > R + 0.87*S: continue
                Rg = math.hypot(centre[0] - 8200.0, centre[1]); z = abs(centre[2])
                rho = rho0*math.exp(-(Rg - 8200.0)/2600.0)*(0.88*math.exp(-z/300.0) + 0.12*math.exp(-z/900.0))
                g = np.random.default_rng(abs(hash((int(c[0]), int(c[1]), int(c[2])))) % (2**32))
                n = int(rho*S**3 + g.random())
                a = g.random((n, 7))
                p3 = coin + S*a[:, :3]
                x = (np.cbrt(a[:, 3]) if r23 else a[:, 3])*63.0; i = np.minimum(x.astype(int), 62); fr = x - i
                t = fdl[i]*(1 - fr[:, None]) + fdl[i + 1]*fr[:, None]
                nb = a[:, 4] < ciel['fnb']
                ge = ~nb & (a[:, 6] < t[:, 3])                                # r23 : géante rouge
                m = np.where(nb, 11.0 + 4.5*a[:, 3], t[:, 0])
                b = np.where(nb, 0.5*a[:, 5], np.where(ge, np.clip(1.05 - 0.09*m, 0.85, 1.4) + 0.3*(a[:, 5] - 0.5),
                                                       t[:, 1] + 0.08*(a[:, 5] - 0.5)))
                l = np.where(nb, -6.3, np.where(ge, 0.593 - 0.6644*(m - 4.83), t[:, 2]))
                pts.append(p3); mv.append(m); bv.append(b); lr.append(l)
    p3 = np.concatenate(pts); m = np.concatenate(mv); b = np.concatenate(bv); l = np.concatenate(lr)
    dcam = np.linalg.norm(p3 - pos, axis=1); dsol = np.maximum(np.linalg.norm(p3, axis=1), 1.0)
    # déjà dans le catalogue ? (même règle que le shader : erreur de parallaxe estimée selon la magnitude)
    gsol = m + 5*np.log10(dsol*0.1) + p['extinction_kpc']/1000*dsol
    lim, pbr, pfa = ciel['selection']
    sig = 0.01*np.power(40.0, np.maximum(gsol - 13.0, 0)/7.0)
    prec = np.where(gsol < lim, pbr, pfa)
    dans_catalogue = (gsol < 20.7) & (dsol < 1000.0*prec/sig)
    # r23 : le jeu de données n'a gardé qu'une partie de ces étoiles (règles de reduire_ciel.py) ; les bulles :
    # les 4 destinations les plus proches de la caméra (comme le shader)
    garde = (m + 5*np.log10(dsol*0.1) <= p.get('complement_mag', 99)) | (dsol <= p.get('complement_soleil_pc', 0)) \
            | (m <= p.get('complement_absolue', -99))
    bl = sorted(p.get('bulles', ()), key=lambda q: float(np.sum((np.asarray(q) - pos)**2)))[:4]
    for q in bl:
        garde |= np.sum((p3 - np.asarray(q))**2, axis=1) <= p.get('complement_bulle_pc', 0)**2
    dans_catalogue &= garde
    fondu = doux((R - dcam)/(0.3*R))
    ok = (dcam <= R) & ~dans_catalogue & (fondu > 0.001)
    me = m[ok] - 2.5*np.log10(fondu[ok])
    return p3[ok], me, np.clip(b[ok], -0.4, 2.0), l[ok]

def rendu(ciel, cam, cam_av, W, H, p=P, avec_complement=True, stats=None):
    lut, ga = ciel['lut'], ciel['ga']
    f = (W/2)/math.tan(math.radians(p['champ'])/2)
    s0 = p['sigma_coeur']**2 + 1/12.0
    kexpo, gamma, seuil = reglage_lumineux(p)
    expo = p['seuil']*2*math.pi*s0/10**(-0.4*p['magnitude_limite'])*kexpo
    img = Image_(W, H, gamma, 0.97**(p.get('luminosite', 0) + p.get('voie_lactee_decalage', 0)))
    pos, R = cam; pos_av, R_av = cam_av
    coupure, lueurs = 2e-4, None
    if ciel['v3'] is not None and p.get('etoiles_max', 0) > 0:      # 0.6 : choix des feuilles et budget
        idx_e, feuille, coupure, s_, lueurs = choisir_feuilles(ciel, cam, cam_av, W, H, p, expo, seuil, p['etoiles_max'])
        et = decoder_v3(ciel['v3'], idx_e, feuille)
        if stats is not None: stats['lues'] = len(et); stats['coupure_mag'] = s_; stats['lueurs'] = len(lueurs['lum'])
    else:
        if ciel['et'] is None: ciel['et'] = decoder_v3(ciel['v3'])
        et = ciel['et']
    k = et['k']; xyz = et['p'].astype(np.float64)
    M = (k & 0xFFFF)*0.001 - 20.0
    ci = (k >> 16) & 0xFF
    rs = 2.0**(((k >> 24) & 0x7F)/8.0 - 4.0)
    diff = ((k >> 31) & 1).astype(bool)
    if avec_complement and p['complement'] > 0:
        cp, cm, cb, cl = complement(ciel, pos, p)
        if stats is not None:
            stats['complement'] = len(cp); stats['naines_rouges'] = int((cm > 8.5).sum())
        xyz = np.concatenate([xyz, cp]); M = np.concatenate([M, cm])
        ci = np.concatenate([ci, np.clip(np.round((cb + 0.4)/2.4*255), 0, 255).astype(np.uint32)])
        rs = np.concatenate([rs, 2.0**cl]); diff = np.concatenate([diff, np.zeros(len(cp), bool)])
    v = xyz - pos; c = v @ R.T; c0 = (xyz - pos_av) @ R_av.T
    ok = (c[:, 2] > 1e-7) & (c0[:, 2] > 1e-7)
    v, c, c0, M, ci, rs, diff = v[ok], c[ok], c0[ok], M[ok], ci[ok], rs[ok], diff[ok]
    dist = np.maximum(np.linalg.norm(v, axis=1), 1e-6)
    q1 = np.stack([W/2 + f*c[:, 0]/c[:, 2], H/2 - f*c[:, 1]/c[:, 2]], 1)
    q0 = np.stack([W/2 + f*c0[:, 0]/c0[:, 2], H/2 - f*c0[:, 1]/c0[:, 2]], 1)
    flux0 = 10**(-0.4*M)*(10.0/dist)**2
    mapp = -2.5*np.log10(np.maximum(flux0, 1e-30))
    flux = flux0*expo*np.where(diff, p['gain_diffus'], 1.0)
    fs = seuil*2*math.pi*s0
    flux = np.where(~diff & (flux > fs), flux*np.power(np.maximum(flux/fs, 1), p['contraste'] - 1), flux)
    flux = np.minimum(flux, 3e4)
    col = lut[ci]
    lum = col @ np.array([0.2126, 0.7152, 0.0722])
    sat = p['saturation']*(1 + p.get('rougeur', 0)*doux((ci.astype(np.float64) - 170)/85))   # 0.7 : étoiles froides
    col = np.maximum(lum[:, None] + sat[:, None]*(col - lum[:, None]), 0)
    D = np.where(diff, 0, np.minimum(np.cbrt(rs)*(p['taille_ref_AL']*PC)/dist, p['diametre_max']))
    var0 = s0 + D**2/16.0
    g = np.where(diff, 1.0, np.clip(10**(0.4*(p['halo_lum_ref'] - M)*p['halo_lum']), 1.0, p['halo_lum_max']))
    l = np.sqrt(g)
    w0 = flux*max(1 - p['halo1_poids'] - p['halo2_poids'], 0)
    # r23 : halos selon la règle du jeu de données (couleur, luminosité, éclat à l'écran) ; cœur inchangé
    avec_halo = (ci/255*2.4 - 0.4 < p.get('halo_bv', 9)) | (M < p.get('halo_absolue', -99)) | (mapp < p.get('halo_mag', -99))
    g = np.where(avec_halo, g, 0.0)
    brillante = (w0/(2*math.pi*var0) > 0.15*seuil) | (D > 1.0)
    m = 400
    vis = (np.maximum(q0[:, 0], q1[:, 0]) > -m) & (np.minimum(q0[:, 0], q1[:, 0]) < W + m) & \
          (np.maximum(q0[:, 1], q1[:, 1]) > -m) & (np.minimum(q0[:, 1], q1[:, 1]) < H + m) & (flux >= coupure*seuil)
    if stats is not None:
        stats['brillantes'] = int((vis & brillante).sum()); stats['points'] = int((vis & ~brillante).sum())
        ph = flux*p['halo1_poids']*g/(2*math.pi*(var0 + p['halo1_sigma']**2*l))        # halos dessinés et leur surface
        hv = vis & brillante & (ph > seuil*0.2)
        stats['halos'] = int(hv.sum())
        stats['halos_px'] = int((4*2*(var0 + p['halo1_sigma']**2*l)*np.log(np.maximum(ph/(seuil*0.2), 1.0)))[hv].sum())
    # étoiles faibles : lumière déposée directement (0.6 : 4 pixels, ou 1 seul sous 0,1 × seuil)
    pt = vis & ~brillante & (flux >= 0.1*seuil); p1_ = vis & ~brillante & (flux < 0.1*seuil)
    img.points(q1[pt], flux[pt][:, None]*col[pt])
    img.pixels(q1[p1_], flux[p1_][:, None]*col[p1_])
    # étoiles brillantes : coeur + halos (renforcés selon la luminosité)
    b = vis & brillante
    for wt, var_h in ((w0, None), (flux*p['halo1_poids']*g, p['halo1_sigma']**2*l), (flux*p['halo2_poids']*g, p['halo2_sigma']**2*l)):
        var = var0 if var_h is None else var0 + var_h
        pic = wt/(2*math.pi*var)
        if var_h is not None:            # traînée : la lumière s'étale, le pic baisse d'autant (comme le shader)
            pic = pic*np.minimum(1.0, np.sqrt(2*math.pi*var)/np.maximum(np.linalg.norm(q1 - q0, axis=1), 1e-3))
        r = np.sqrt(2*var*np.log(np.maximum(pic/(seuil*0.2), 1.0)))
        r = np.maximum(r, 3*np.sqrt(var)) if var_h is None else r
        sel = b & (r > 0.5) & ((var_h is None) | (pic > seuil*0.2))
        r = np.minimum(r, 400)
        A = np.stack([1/var, np.zeros_like(var), 1/var], 1)
        img.splats(q0[sel], (q1 - q0)[sel], A[sel], wt[sel], col[sel], r[sel])
    # aigrettes (croix) pour les étoiles très brillantes
    exces = p['aigrettes_magnitude'] - mapp
    sel = b & ~diff & (exces > 0) & (p['aigrettes'] > 0)
    for quart in (0, 1):
        ang = math.radians(p['aigrettes_angle']) + quart*math.pi/2
        e = np.array([math.cos(ang), math.sin(ang)]); n = np.array([-e[1], e[0]])
        Ls = np.minimum(p['aigrettes_longueur']*(1 + 0.25*exces), 150)
        vl = Ls**2 + var0; vc = 0.36 + var0
        A = np.stack([e[0]**2/vl + n[0]**2/vc, e[0]*e[1]/vl + n[0]*n[1]/vc, e[1]**2/vl + n[1]**2/vc], 1)
        w = flux*p['aigrettes']*doux(exces/2.0)
        pic = w/(2*math.pi*np.sqrt(vl*vc))
        s2 = sel & (pic > seuil*0.2)
        r = np.minimum(np.sqrt(2*vl*np.log(np.maximum(pic/(seuil*0.2), 1.0))), 400)
        img.splats(q0[s2], (q1 - q0)[s2], A[s2], w[s2], col[s2], r[s2])
    # lueurs des étoiles non lues (budget) : une tache gaussienne par feuille (comme vsLueur)
    if lueurs is not None and len(lueurs['lum']):
        cl = lueurs['c']; v1 = cl - pos; c1 = v1 @ R.T; c0_ = (cl - pos_av) @ R_av.T
        ok = (c1[:, 2] > 1e-3) & (c0_[:, 2] > 1e-3)
        z1 = np.where(ok, c1[:, 2], 1); z0 = np.where(ok, c0_[:, 2], 1)
        q1l = np.stack([W/2 + f*c1[:, 0]/z1, H/2 - f*c1[:, 1]/z1], 1); q0l = np.stack([W/2 + f*c0_[:, 0]/z0, H/2 - f*c0_[:, 1]/z0], 1)
        fl = np.minimum(lueurs['lum']*100/np.maximum((v1**2).sum(1), 1e-6)*expo, 3e4)
        sp = f*lueurs['sig']/z1; var = s0 + sp**2; pic = fl/(2*math.pi*var); sl = 0.001*seuil
        ok &= (pic > sl) & (sp <= 0.25*H)
        r = np.minimum(np.minimum(np.sqrt(2*var*np.log(np.maximum(pic/sl, 1.0))), 3.5*np.sqrt(var)), 0.25*H)
        cc = lut[lueurs['coul']]; lc = cc @ np.array([0.2126, 0.7152, 0.0722])
        sat = p['saturation']*(1 + p.get('rougeur', 0)*doux((np.asarray(lueurs['coul'], np.float64) - 170)/85))
        cc = np.maximum(lc[:, None] + sat[:, None]*(cc - lc[:, None]), 0)
        A = np.stack([1/var, np.zeros_like(var), 1/var], 1)
        img.splats(q0l[ok], (q1l - q0l)[ok], A[ok], fl[ok], cc[ok], r[ok])
    # galaxies lointaines (à l'infini : seule la rotation compte)
    n = ga['n'].astype(np.float64); cn = n @ R.T; cn0 = n @ R_av.T
    ok = (cn[:, 2] > 0.05) & (cn0[:, 2] > 0.05)
    gg, cn, cn0 = ga[ok], cn[ok], cn0[ok]
    q1 = np.stack([W/2 + f*cn[:, 0]/cn[:, 2], H/2 - f*cn[:, 1]/cn[:, 2]], 1)
    q0 = np.stack([W/2 + f*cn0[:, 0]/cn0[:, 2], H/2 - f*cn0[:, 1]/cn0[:, 2]], 1)
    def jac(vc_, cz):
        return np.stack([f*(vc_[:, 0] - cn[:, 0]/cz*vc_[:, 2])/cz, -f*(vc_[:, 1] - cn[:, 1]/cz*vc_[:, 2])/cz], 1)
    ja = jac(gg['a'] @ R.T, cn[:, 2]); jb = jac(gg['b'] @ R.T, cn[:, 2])
    s11 = ja[:, 0]**2 + jb[:, 0]**2 + s0; s12 = ja[:, 0]*ja[:, 1] + jb[:, 0]*jb[:, 1]; s22 = ja[:, 1]**2 + jb[:, 1]**2 + s0
    det = s11*s22 - s12*s12
    A = np.stack([s22/det, -s12/det, s11/det], 1)
    img.splats(q0, q1 - q0, A, gg['f']*expo*p['gain_diffus'], lut[gg['c']], np.minimum(3.5*np.sqrt(np.maximum(s11, s22)), 200))
    return img

# ------------------------------------------------------------------ nébuleuses (même calcul que fsNebuleuse)
def pyramide(img):                       # niveaux réduits par moyennes 2 × 2 (comme generateMipmaps)
    niv = [img]
    while niv[-1].shape[0] > 1 and niv[-1].shape[1] > 1:
        a = niv[-1]; h, w = a.shape[0]//2, a.shape[1]//2
        niv.append(a[:2*h, :2*w].reshape(h, 2, w, 2, -1).mean((1, 3)))
    return niv

def pyramide3(b):                        # bruit 3D : moyennes 2 × 2 × 2 arrondies (comme Nebuleuses.swift)
    niv = [b.astype(np.int32)]
    while niv[-1].shape[0] > 1:
        a = niv[-1]; m = a.shape[0]//2
        niv.append((a.reshape(m, 2, m, 2, m, 2).sum((1, 3, 5)) + 4)//8)
    return [n.astype(np.float32)/255.0 for n in niv]

def lire_nebuleuses(chemin):            # nebuleuses.bin, version 2 (images brutes) ou 3 (images WebP)
    import io
    from PIL import Image
    b = open(chemin, 'rb').read()
    mag, ver, n, nb = struct.unpack_from('<4sIII', b, 0)
    assert mag == b'GVNB' and ver in (2, 3)
    out = []; fin = 16 + 256*n
    for i in range(n):
        o = 16 + 256*i
        v = struct.unpack_from('<16f', b, o + 64); fo = struct.unpack_from('<8f', b, o + 128)
        w, h, pos, typ = struct.unpack_from('<4I', b, o + 160)
        zlo, zhi, ech = struct.unpack_from('<3f', b, o + 176)
        ell = struct.unpack_from('<10f', b, o + 188); kb, = struct.unpack_from('<f', b, o + 228)
        if ver == 2:
            taille = w*h*4
            q = np.frombuffer(b, np.uint8, taille, pos).reshape(h, w, 4)[..., :3].astype(np.float64)/255
        else:
            taille, = struct.unpack_from('<I', b, o + 232)
            q = np.asarray(Image.open(io.BytesIO(b[pos:pos + taille])).convert('RGB')).astype(np.float64)/255
        img = np.where(q <= 0.04045, q/12.92, ((q + 0.055)/1.055)**2.4)*ech     # sRGB -> lumière, comme le GPU
        fin = max(fin, pos + taille)
        out.append(dict(nom=b[o:o + 64].split(b'\0')[0].decode(), type=typ, centre=np.array(v[0:3]),
                        est=np.array(v[3:6]), nord=np.array(v[6:9]), visee=np.array(v[9:12]),
                        bmin=np.array([v[12], v[13], zlo]), bmax=np.array([v[12] + v[14], v[13] + v[15], zhi]),
                        forme=fo, ell=ell, kb=kb, mips=pyramide(img), texel=v[14]/w))
    return out, pyramide3(np.frombuffer(b, np.uint8, nb**3, fin).reshape(nb, nb, nb)), nb

def _bilineaire(a, x, y, repete):       # a[ligne, colonne, ...] ; x, y en texels (centres à +0,5)
    h, w = a.shape[0], a.shape[1]
    x = x - 0.5; y = y - 0.5; x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int); fx = x - x0; fy = y - y0
    acc = 0
    for dx, wx in ((0, 1 - fx), (1, fx)):
        for dy, wy in ((0, 1 - fy), (1, fy)):
            xi, yi = x0 + dx, y0 + dy
            if repete:
                v = a[yi % h, xi % w]
            else:
                ok = (xi >= 0) & (xi < w) & (yi >= 0) & (yi < h)
                v = a[np.clip(yi, 0, h - 1), np.clip(xi, 0, w - 1)] * (ok[:, None] if a.ndim == 3 else ok)
            acc = acc + v*((wx*wy)[:, None] if a.ndim == 3 else wx*wy)
    return acc

def echantillon2(mips, u, v, lod):       # trilinéaire, bords à zéro
    lod = np.clip(lod, 0, len(mips) - 1); l0 = np.floor(lod).astype(int); f = lod - l0; out = np.zeros((len(u), 3))
    for l in np.unique(l0):
        s_ = l0 == l
        a = mips[l]; c0 = _bilineaire(a, u[s_]*a.shape[1], v[s_]*a.shape[0], False)
        if l + 1 < len(mips):
            b2 = mips[l + 1]; c1 = _bilineaire(b2, u[s_]*b2.shape[1], v[s_]*b2.shape[0], False)
            c0 = c0*(1 - f[s_])[:, None] + c1*f[s_][:, None]
        out[s_] = c0
    return out

def _trilineaire(a, x, y, z):           # a[z, y, x], répété
    n = a.shape[0]; x = x*n - 0.5; y = y*n - 0.5; z = z*n - 0.5
    x0, y0, z0 = np.floor(x).astype(int), np.floor(y).astype(int), np.floor(z).astype(int)
    fx, fy, fz = x - x0, y - y0, z - z0; acc = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (fx if dx else 1 - fx)*(fy if dy else 1 - fy)*(fz if dz else 1 - fz)
                acc = acc + a[(z0 + dz) % n, (y0 + dy) % n, (x0 + dx) % n]*w
    return acc

def gauss3(bruit, c, lod):               # bruit codé 0,5 + x/6 -> x
    lod = np.clip(lod, 0, len(bruit) - 1); l0 = np.floor(lod).astype(int); f = lod - l0; out = np.zeros(len(c))
    for l in np.unique(l0):
        s_ = l0 == l
        v0 = _trilineaire(bruit[l], c[s_, 0], c[s_, 1], c[s_, 2])
        if l + 1 < len(bruit):
            v0 = v0*(1 - f[s_]) + _trilineaire(bruit[l + 1], c[s_, 0], c[s_, 1], c[s_, 2])*f[s_]
        out[s_] = v0
    return 6.0*(out - 0.5)

def alea(i, j, n):                       # même hachage entier que alea() du shader
    h = (i.astype(np.uint32)*np.uint32(1973) + j.astype(np.uint32)*np.uint32(9277) + np.uint32(n*26699))
    h = (h ^ (h >> np.uint32(15)))*np.uint32(2246822519); h = (h ^ (h >> np.uint32(13)))*np.uint32(3266489917)
    h ^= h >> np.uint32(16)
    return h.astype(np.float64)/4294967296.0

def rendu_nebuleuses(nebs, bruit, nb, cam, W, H, p=P):
    pos, R = cam
    f = (W/2)/math.tan(math.radians(p['champ'])/2)
    s0 = p['sigma_coeur']**2 + 1/12.0
    expo = p['seuil']*2*math.pi*s0/10**(-0.4*p['magnitude_limite'])*reglage_lumineux(p)[0]
    w2, h2 = (W + 1)//2, (H + 1)//2
    jj, ii = np.mgrid[0:h2, 0:w2]
    px, py = (ii + 0.5)*2, (jj + 0.5)*2
    dc = np.stack([(px - 0.5*W)/f, -(py - 0.5*H)/f, np.ones_like(px, float)], -1).reshape(-1, 3)
    d = dc @ R; d /= np.linalg.norm(d, axis=1)[:, None]
    out = np.zeros((h2*w2, 3))
    jit = alea(ii.ravel(), jj.ravel(), 17)
    N = int(p['nebuleuses_pas'])
    for nbl in nebs:
        z0, rho, zmin, tau0, tau1, taumax, mod, relief = nbl['forme']
        coquille = nbl['type'] == 1
        cx, cy, cz, Q11, Q22, Q33, Q12, Q13, Q23, aeff = nbl['ell']; kb = nbl['kb']
        Bx = np.stack([nbl['est'], nbl['nord'], nbl['visee']])
        ol = Bx @ (pos - nbl['centre']); dl = d @ Bx.T
        with np.errstate(divide='ignore', invalid='ignore'):
            inv = 1.0/dl
            ta = (nbl['bmin'] - ol)*inv; tb = (nbl['bmax'] - ol)*inv
        t0 = np.maximum(np.max(np.minimum(ta, tb), 1), 0); t1 = np.min(np.maximum(ta, tb), 1)
        act = np.where(t1 > t0)[0]
        if len(act) == 0: continue
        dt = (t1[act] - t0[act])/N
        pasxy = 0.5*dt*np.hypot(dl[act, 0], dl[act, 1])
        biais = mod*np.sqrt(np.maximum(1 - dl[act, 2]**2, 0))
        E = np.zeros((len(act), 3))
        taille = (nbl['bmax'] - nbl['bmin'])[:2]
        for k in range(N):
            t = t0[act] + (k + jit[act])*dt
            p3 = ol + dl[act]*t[:, None]
            if not coquille:
                r = np.hypot(p3[:, 0], p3[:, 1])
                za = np.maximum(z0 - r*r/(2*rho), zmin); zb = za
                tau = np.minimum(tau0 + tau1*r, taumax)
            else:
                dx, dy = p3[:, 0] - cx, p3[:, 1] - cy
                B = Q13*dx + Q23*dy; C = Q11*dx*dx + 2*Q12*dx*dy + Q22*dy*dy - 1
                zm = cz - B/Q33; D = B*B - Q33*C
                hh = np.where(D > 0, np.sqrt(np.maximum(D, 0))/Q33, 0)
                za, zb = zm - hh, zm + hh
                tau = np.where(D > 0, tau0, np.minimum(tau0 + 0.5*(np.sqrt(np.maximum(C + 1 - B*B/Q33, 1)) - 1)*aeff, 3*tau0))
            marge = 3*(tau + relief)
            s_ = (p3[:, 2] >= za - marge) & (p3[:, 2] <= zb + marge)
            if coquille: s_ &= ~((p3[:, 2] > za + marge) & (p3[:, 2] < zb - marge))
            if not s_.any(): continue
            q3, t_, tau_, za_, zb_, dt_ = p3[s_], t[s_], tau[s_], za[s_], zb[s_], dt[s_]
            F = np.maximum(t_*2.0/f, 0.5*dt_); Fi = np.maximum(t_*2.0/f, pasxy[s_]); bi = biais[s_]
            z = q3[:, 2] - relief*gauss3(bruit, q3*(0.05*kb), np.log2(F*nb*0.05*kb))
            qa, qb = (z - za_)/tau_, (z - zb_)/tau_
            if coquille:
                c2 = np.stack([q3[:, 0]*(0.06*kb), q3[:, 1]*(0.06*kb), np.full(len(q3), 0.37)], 1)
                sp = np.where(zb_ > za_, np.clip(0.5 + 0.3*gauss3(bruit, c2, np.log2(F*nb*0.06*kb)), 0.1, 0.9), 1.0)
                w = sp*np.exp(-0.5*qa*qa) + np.where(zb_ > za_, (1 - sp)*np.exp(-0.5*qb*qb), 0)
            else:
                w = np.exp(-0.5*qa*qa)
            w = w*(0.39894228/tau_)
            s2 = w >= 1e-6
            if not s2.any(): continue
            q3, F, Fi, bi, w, dt_ = q3[s2], F[s2], Fi[s2], bi[s2], w[s2], dt_[s2]
            uv = (q3[:, :2] - nbl['bmin'][:2])/taille
            c = echantillon2(nbl['mips'], uv[:, 0], uv[:, 1], np.maximum(np.log2(Fi/nbl['texel']), 0))
            x = 1.3867505*(0.6*gauss3(bruit, q3*(0.16*kb), np.log2(F*nb*0.16*kb))
                           + 0.4*gauss3(bruit, q3[:, [2, 0, 1]]*(0.5*kb) + 0.37, np.log2(F*nb*0.5*kb)))
            m = np.where(bi > 0.01, np.maximum(1 + bi*x, 0), 1.0)
            idx = np.where(s_)[0][s2]
            E[idx] += c*(w*m*dt_)[:, None]
        out[act] += E*(p['nebuleuses']*expo/(f*f))
    img = out.reshape(h2, w2, 3)
    # retour à la pleine résolution : bilinéaire (comme l'échantillonneur de la passe finale)
    return _plein(img, W, H)

def _plein(img, W, H):                   # agrandissement ×2 bilinéaire, bords recopiés (clamp_to_edge)
    h2, w2 = img.shape[:2]
    x = (np.arange(W) + 0.5)*w2/W - 0.5; y = (np.arange(H) + 0.5)*h2/H - 0.5
    x0 = np.clip(np.floor(x).astype(int), 0, w2 - 1); x1 = np.clip(x0 + 1, 0, w2 - 1); fx = np.clip(x - x0, 0, 1)
    y0 = np.clip(np.floor(y).astype(int), 0, h2 - 1); y1 = np.clip(y0 + 1, 0, h2 - 1); fy = np.clip(y - y0, 0, 1)
    a = img[y0][:, x0]*(1 - fx)[None, :, None] + img[y0][:, x1]*fx[None, :, None]
    b = img[y1][:, x0]*(1 - fx)[None, :, None] + img[y1][:, x1]*fx[None, :, None]
    return a*(1 - fy)[:, None, None] + b*fy[:, None, None]

# ---------------------------------------------------------------- lueur de la Voie lactée (0.5), comme le shader
# Carte de Gaia sans les étoiles déjà dessinées, codée e = (brillance/0,4)^(1/4), brillance en « étoiles de
# magnitude 0 par degré carré ». La lueur galactique est peinte sur une sphère de rayon R autour du Soleil
# (parallaxe approchée) ; les Nuages de Magellan (couche alpha) restent à l'infini.
def magellan(v):                       # mêmes disques que le shader : Grand et Petit Nuage, tenus à l'infini
    m = np.zeros(v.shape[:-1])
    for c, r0, r1 in (((0.15259, -0.82573, -0.54303), 5.5, 7.5), ((0.38760, -0.60121, -0.69879), 2.6, 3.8)):
        a = np.degrees(np.arccos(np.clip(v @ np.array(c), -1, 1)))
        m = np.maximum(m, np.clip((r1 - a)/(r1 - r0), 0, 1))
    return m[..., None]

def detail_centre(chemin, q, f, p):       # 0.9 : centre galactique (image Roman), même calcul que detail_centre (shader)
    import cv2
    dos = os.path.dirname(chemin)
    ti, tt = os.path.join(dos, 'centre_galactique.jpg'), os.path.join(dos, 'centre_galactique.txt')
    if p.get('centre_galactique', 1.0) <= 0 or not (os.path.exists(ti) and os.path.exists(tt)):
        return np.ones(q.shape[:-1] + (1,))
    v = {}
    for l in open(tt, encoding='utf-8'):
        if not l.startswith('#') and '=' in l:
            k, x = l.split('=', 1); v[k.strip()] = [float(y) for y in x.split()]
    h1, h2, c = (np.array(v[k]) for k in ('h1', 'h2', 'c'))
    img = cv2.imread(ti, cv2.IMREAD_GRAYSCALE).astype(np.float32)
    lod = max(0.0, math.log2((1/f)/v['texel'][0]))
    mips = pyramide(img[..., None])                          # même réduction que generateMipmaps
    z = q @ c
    u_, w_ = (q @ h1)/np.maximum(z, 1e-9), (q @ h2)/np.maximum(z, 1e-9)
    ok = (z > 0.99) & (u_ > 0) & (u_ < 1) & (w_ > 0) & (w_ < 1)
    val = np.full(q.shape[:-1], 64.0)
    if ok.any():
        val[ok] = echantillon_borde(mips, u_[ok], w_[ok], lod)
    return np.maximum(1 + p.get('centre_galactique', 1.0)*(val/64 - 1), 0)[..., None]

def echantillon_borde(mips, u, v, lod):      # trilinéaire, bords recopiés (clamp_to_edge)
    import cv2
    l0 = int(math.floor(lod)); fr = lod - l0
    n = len(u); m = -(-n//1024)*1024
    def niveau(k):
        k = min(k, len(mips) - 1); a = np.ascontiguousarray(mips[k][..., 0], np.float32); h, w = a.shape
        mx = np.zeros(m, np.float32); my = np.zeros(m, np.float32); mx[:n] = u*w - 0.5; my[:n] = v*h - 0.5
        return cv2.remap(a, mx.reshape(-1, 1024), my.reshape(-1, 1024), cv2.INTER_LINEAR,
                         borderMode=cv2.BORDER_REPLICATE).reshape(-1)[:n]
    a = niveau(l0)
    return a if fr < 1e-6 else a*(1 - fr) + niveau(l0 + 1)*fr

def rendu_voie_lactee(chemin, cam, W, H, p=P):
    import cv2
    from PIL import Image
    t = np.asarray(Image.open(chemin).convert('RGB')).astype(np.float32)/255
    th, tw = t.shape[:2]
    pos, R = cam
    f = (W/2)/math.tan(math.radians(p['champ'])/2)
    s0 = p['sigma_coeur']**2 + 1/12.0
    kexpo = reglage_lumineux(p)[0]
    expo = p['seuil']*2*math.pi*s0/10**(-0.4*p['magnitude_limite'])*kexpo
    K = 0.4*(180/(math.pi*f))**2*expo*p['voie_lactee']*1.25**p.get('voie_lactee_decalage', 0)   # crans en moins
    x, y = np.meshgrid(np.arange(W) + 0.5 - W/2, np.arange(H) + 0.5 - H/2)
    d = R[2][None, None, :] + (x[..., None]*R[0] - y[..., None]*R[1])/f
    d /= np.linalg.norm(d, axis=2, keepdims=True)
    o = np.asarray(pos, float)/(p['voie_lactee_rayon_AL']*PC)
    bb = d @ o; tt = -bb + np.sqrt(np.maximum(bb*bb - o @ o + 1, 0))
    q = o[None, None, :] + tt[..., None]*d; q /= np.linalg.norm(q, axis=2, keepdims=True)
    def lire(v):
        u = (0.5 - np.arctan2(v[..., 1], v[..., 0])/(2*math.pi))*tw - 0.5
        w = (0.5 - np.arcsin(np.clip(v[..., 2], -1, 1))/math.pi)*th - 0.5
        return cv2.remap(t, u.astype(np.float32), w.astype(np.float32), cv2.INTER_LINEAR, borderMode=cv2.BORDER_WRAP)
    g, e = lire(q), lire(d)
    c = K*(g**4*(1 - magellan(q))*detail_centre(chemin, q, f, p) + e**4*magellan(d))
    lum = c @ np.array([0.2126, 0.7152, 0.0722])                   # couleurs atténuées (l'oeil, la nuit...)
    c = lum[..., None] + p['voie_lactee_couleur']*(c - lum[..., None])
    ha = os.path.join(os.path.dirname(chemin), 'halpha.png')       # 0.7 : voile H-alpha, même sphère
    if p.get('halpha', 0) > 0 and os.path.exists(ha):
        t = np.asarray(Image.open(ha).convert('RGB')).astype(np.float32)[..., :1]/255
        th, tw = t.shape[:2]
        h = lire(q); h = h[..., 0] if h.ndim == 3 else h
        c = c + (K*p['halpha']*h*h)[..., None]*np.array([1.0, 0.07, 0.10])
    return c

def camera(pos, cible):
    pos = np.asarray(pos, float); return pos, base(pos, np.asarray(cible, float))

def gal(ra, dec, al):   # position galactique (pc) d'un objet donné en AD/Déc (degrés) et distance (AL)
    A_G = np.array([[-0.0548755604162154, -0.8734370902348850, -0.4838350155487132],
                    [0.4941094278755837, -0.4448296299600112, 0.7469822444972189],
                    [-0.8676661490190047, -0.1980763734312015, 0.4559837761750669]])
    a, d = math.radians(ra), math.radians(dec)
    return A_G @ np.array([math.cos(d)*math.cos(a), math.cos(d)*math.sin(a), math.sin(d)])*al*PC

def apercu_nebuleuse(chemin_bin, sortie, nom, angle, vue_al, gain=12.0, W=960, H=540):
    # une nébuleuse seule (sans étoiles), vue à « vue_al » de son origine : de face (côté Terre), de côté, de dos
    nebs, bruit, nb = lire_nebuleuses(chemin_bin)
    nbl = [x for x in nebs if nom.lower() in x['nom'].lower()][0]
    c = nbl['centre']; v = c/np.linalg.norm(c)
    cote = np.cross(v, [0, 0, 1.0]); cote /= np.linalg.norm(cote)
    dirs = {'face': -v, 'cote': cote, 'dos': v, 'trois_quarts': -v + 1.2*cote}
    dd = np.asarray(dirs[angle], float); dd /= np.linalg.norm(dd)
    cam = camera(c + dd*vue_al*PC, c)
    p = dict(P); p['nebuleuses'] = gain
    img = Image_(W, H)
    img.acc += rendu_nebuleuses([nbl], bruit, nb, cam, W, H, p)
    img.png(sortie)

if __name__ == '__main__' and sys.argv[1] == '--nebuleuse':
    # python3 apercu.py --nebuleuse nebuleuses.bin sortie.png "<nom partiel>" face|cote|dos|trois_quarts <vue AL> [gain]
    apercu_nebuleuse(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], float(sys.argv[6]),
                     float(sys.argv[7]) if len(sys.argv) > 7 else 12.0)
    print('ok', sys.argv[3])
elif __name__ == '__main__':
    ciel = lire(sys.argv[1]); sortie = sys.argv[2]; scene = sys.argv[3]
    nebs = lire_nebuleuses(sys.argv[4]) if len(sys.argv) > 4 else None
    p = dict(P)
    if len(sys.argv) > 5: p['nebuleuses'] = float(sys.argv[5])
    if len(sys.argv) > 6: p['luminosite'] = int(sys.argv[6])
    if len(sys.argv) > 7: p['voie_lactee'] = float(sys.argv[7])
    if len(sys.argv) > 8: p['voie_lactee_couleur'] = float(sys.argv[8])
    if len(sys.argv) > 9: p['voie_lactee_decalage'] = float(sys.argv[9])
    if len(sys.argv) > 10: p['etoiles_max'] = float(sys.argv[10])     # 0.6 : budget d'étoiles lues (0 = toutes)
    W = int(sys.argv[11]) if len(sys.argv) > 11 else 1920; H = W*9//16
    if len(sys.argv) > 12: p['halpha'] = float(sys.argv[12])          # 0.7
    if len(sys.argv) > 13: p['rougeur'] = float(sys.argv[13])
    if len(sys.argv) > 14: p['centre_galactique'] = float(sys.argv[14])   # 0.9
    m42 = gal(83.8186, -5.3897, 1344)
    def orbite(dir_, al=40):   # caméra à « al » de M42, dans la direction dir_ (repère galactique)
        dir_ = np.array(dir_, float); dir_ /= np.linalg.norm(dir_)
        return camera(m42 + dir_*al*PC, m42)
    if scene == 'soleil_orion':
        cam = camera([0, 0, 0.0005], gal(83.8, -1.0, 1344))
    elif scene == 'orion_lunette':     # comme une photo au télescope : champ de 4°
        p['champ'] = 4.0; cam = camera([0, 0, 0.0005], m42)
    elif scene == 'pleiades':
        c = gal(56.85, 24.1167, 444); dn = c/np.linalg.norm(c); cam = camera(c - dn*45*PC, c)
    elif scene == 'orion_face':        # du côté de la Terre
        cam = orbite(-m42)
    elif scene == 'orion_cote':        # de côté : on voit la profondeur
        v = m42/np.linalg.norm(m42); cam = orbite(np.cross(v, [0, 0, 1.0]))
    elif scene == 'orion_trois_quarts':
        v = m42/np.linalg.norm(m42); c_ = np.cross(v, [0, 0, 1.0]); c_ /= np.linalg.norm(c_); cam = orbite(-v + 1.2*c_)
    elif scene == 'orion_dos':
        cam = orbite(m42)
    elif scene == 'orion_approche':
        cam = orbite(-m42, 200)
    elif scene == 'sagittaire':        # du Soleil, vers le centre galactique (champ de 60°)
        cam = camera([0, 0, 0.0005], gal(266.4, -28.9, 26000))
    elif scene == 'centre_zoom':       # 0.9 : du Soleil, champ de 8°, sur Sgr A* (image Roman)
        p['champ'] = 8.0; cam = camera([0, 0, 0.0005], gal(266.41683, -29.00781, 26000))
    elif scene == 'centre_zoom3':      # 0.9 : champ de 3°
        p['champ'] = 3.0; cam = camera([0, 0, 0.0005], gal(266.41683, -29.00781, 26000))
    elif scene == 'cygne':             # du Soleil, vers le Cygne et la Grande Faille
        cam = camera([0, 0, 0.0005], gal(305.0, 40.0, 3000))
    elif scene == 'carene_retour':     # depuis la Carène (7 500 AL), regard vers le centre galactique
        cam = camera(gal(161.27, -59.68, 7500), gal(266.4, -28.9, 26000))
    elif scene == 'bord_scorpion':     # au bord du catalogue vers le Scorpion, regard vers le Soleil (début de V)
        b_ = gal(271.8, -37.4, 27542); cam = camera(b_, np.zeros(3))
    elif scene == 'bord_cocher':       # au bord du catalogue vers le Cocher, regard vers le Soleil
        b_ = gal(93.16, 38.115, 12672); cam = camera(b_, np.zeros(3))
    if scene == 'vol':        # en vol vers Orion, à 120 AL/s, image à 60 i/s
        c = gal(83.8, -5.4, 1344); dn = c/np.linalg.norm(c)
        pos = c*0.5; av = pos - dn*(120*PC/60.0)
        img = rendu(ciel, camera(pos, c), camera(av, c), W, H, p)
    else:
        st = {}
        img = rendu(ciel, cam, cam, W, H, p, stats=st)
        print(st)
        if nebs is not None and p['nebuleuses'] > 0:
            img.acc += rendu_nebuleuses(nebs[0], nebs[1], nebs[2], cam, W, H, p)
        dossier = os.path.dirname(os.path.abspath(sys.argv[1]))           # 0.11 : WebP, ou l'original PNG
        vl = os.path.join(dossier, 'voie_lactee.png')
        if not os.path.exists(vl): vl = os.path.join(dossier, 'voie_lactee.webp')
        if p['voie_lactee'] > 0 and os.path.exists(vl):
            img.ciel = rendu_voie_lactee(vl, cam, W, H, p)
    img.png(sortie)
    print('ok', sortie)
