#!/usr/bin/env python3
# GaiaVoyage — préparation des nébuleuses en volume (0.4 : 15 nébuleuses ; 0.7 : 18, avec la Tête de Cheval,
# le nuage de Rho Ophiuchi et le Sac à Charbon).
#
# Usage : python3 preparer_nebuleuses.py <dossier des textures Stellarium (nebulae/default)> <sortie nebuleuses.bin>
#                 [--catalogue hygdata_v41.csv] [--apercus dossier] [--destinations lignes.txt]
#
# Méthode, la même pour toutes :
#  1. une photo calibrée du ciel (texture de Stellarium : coordonnées des 4 coins dans textures.json),
#     ramenée en lumière linéaire ;
#  2. on en efface les étoiles (le catalogue les dessine déjà, en 3D) et le fond du ciel de la photo ;
#  3. on la recale sur un repère local en parsecs (x vers l'est, y vers le nord, z en s'éloignant de la Terre) ;
#  4. son éclat est calibré sur la magnitude intégrée de la nébuleuse : vue de la Terre, la brillance est physique ;
#  5. la profondeur vient d'un modèle simple, choisi selon la nature de l'objet :
#     - « cuvette » : couche émissive courbée (régions HII en bordure d'un nuage : Orion, Lagune, Aigle...) ;
#     - « coquille » : enveloppe ellipsoïdale (Rosette, planétaires, Crabe, Dentelles du Cygne) ; hors de l'ellipse
#       projetée, la photo est atténuée (le halo faible, qui ne trouve pas de place crédible en 3D).
#     Dans tous les cas, la lumière d'une ligne de visée terrestre est répartie en profondeur sans être changée :
#     vue de la Terre, l'image est restituée exactement ; vue d'ailleurs, la forme est plausible.
# 0.7 : une image peut aussi venir d'ailleurs que de Stellarium (« fichier », avec ses coins, ou une taille en
# degrés centrée sur l'objet) : mosaïque de Rho Ophiuchi assemblée par mosaique_rho_oph(), et « nuage d'attente »
# découpé dans une image d'exemple pour le Sac à Charbon (aucune photo exploitable : forme inventée, teinte de
# poussière, éclat faible ; à remplacer dès qu'une vraie photo calibrée sera disponible).

import argparse, csv, gzip, json, math, struct, os
import numpy as np
from PIL import Image
from scipy import ndimage

AL_PAR_PC = 3.26156
A_G = np.array([[-0.0548755604162154, -0.8734370902348850, -0.4838350155487132],
                [ 0.4941094278755837, -0.4448296299600112,  0.7469822444972189],
                [-0.8676661490190047, -0.1980763734312015,  0.4559837761750669]])
TYPES = {'cuvette': 0, 'coquille': 1}

def hms(h, m, s): return 15.0*(h + m/60.0 + s/3600.0)
def dms(d, m, s): return math.copysign(abs(d) + m/60.0 + s/3600.0, d if d != 0 else 1)

# Pour chaque nébuleuse : nom (= destinations.txt), type de destination, photo, origine du repère (étoile
# excitatrice, ou centre), distance (AL), distance de vue (AL), magnitude intégrée V (pour calibrer ; ±0,5 au
# mieux), rayon de calibration (pc ; None = toute la photo), zone protégée de la photo (fraction de sa taille),
# forme. Confiance dans la forme indiquée en commentaire.
CUVETTE = dict(type='cuvette', bruit=0.5)
NEBULEUSES = [
    # Front d'ionisation à 0,3 pc derrière le Trapèze, remontant vers nous (Wen & O'Dell 1995). Coeur : 70 %.
    dict(nom="Nébuleuse d'Orion (M42)", genre='nebuleuse_emission', image='m42', centre=(83.8186, -5.3897),
         al=1344, vue=40, v=4.0, rcal=3.6, protege=0.047,
         forme=dict(CUVETTE, z0=0.3, rho=1.5, zmin=-1.0, tau0=0.2, tau1=0.08, taumax=0.6, relief=0.3)),
    # Région HII au bord d'un nuage, ionisée par 9 Sgr et Herschel 36 (origine) ; cuvette large. 35 %.
    dict(nom='Nébuleuse de la Lagune (M8)', genre='nebuleuse_emission', image='m8',
         centre=(hms(18, 3, 40.3), dms(-24, 22, 43)), al=4100, vue=80, v=6.0, rcal=15, protege=0.03, nettoyage=2,
         forme=dict(CUVETTE, z0=0.8, rho=5.0, zmin=-3.0, tau0=0.3, tau1=0.0, taumax=0.3, relief=0.6)),
    # Bulle HII autour de HD 164492 (origine) ; la partie bleue au nord reste en avant-plan. 30 %.
    dict(nom='Nébuleuse Trifide (M20)', genre='nebuleuse_emission', image='m20',
         centre=(hms(18, 2, 23.55), dms(-23, 1, 51)), al=4100, vue=50, v=6.3, rcal=None, protege=0.05, nettoyage=2,
         forme=dict(type='coquille', bruit=0.5, rayon=4.5, tau=0.25, relief=0.3)),
    # Cavité creusée par l'amas NGC 6611 (origine) ; les Piliers sur la paroi du fond. 30 %.
    dict(nom="Nébuleuse de l'Aigle (M16)", genre='nebuleuse_emission', image='m16',
         centre=(hms(18, 18, 48), dms(-13, 49, 0)), al=5700, vue=60, v=6.0, rcal=10, protege=0.02, nettoyage=2,
         forme=dict(CUVETTE, z0=2.0, rho=8.0, zmin=-4.0, tau0=0.25, tau1=0.0, taumax=0.25, relief=0.45)),
    # Cavité de l'amas NGC 6618 ; même modèle que l'Aigle. 25 %.
    dict(nom='Nébuleuse Oméga (M17)', genre='nebuleuse_emission', image='m17',
         centre=(hms(18, 20, 29.9), dms(-16, 10, 44)), al=5500, vue=50, v=6.0, rcal=8, protege=0.03, nettoyage=2,
         forme=dict(CUVETTE, z0=1.5, rho=6.0, zmin=-3.0, tau0=0.2, tau1=0.0, taumax=0.2, relief=0.4)),
    # Coquille autour de l'amas NGC 2244, cavité centrale soufflée par ses vents. 60 %. Magnitude de calibration
    # 5, choisie à l'oeil (la valeur V publiée, 9, ignore la raie H-alpha, qui domine sur les photos ; de même
    # Californie et Dentelles : 4,5).
    dict(nom='Nébuleuse de la Rosette', genre='nebuleuse_emission', image='n2244',
         centre=(hms(6, 31, 55), dms(4, 56, 30)), al=5200, vue=130, v=5.0, rcal=None, protege=0.0, nettoyage=2,
         forme=dict(type='coquille', bruit=0.5, rayon=13.0, tau=0.8, relief=0.75)),
    # Complexe géant autour d'Êta Carinae (origine) ; cuvette très large. 25 %.
    dict(nom='Nébuleuse de la Carène', genre='nebuleuse_emission', image='etaCarinae',
         centre=(hms(10, 45, 3.59), dms(-59, 41, 4.3)), al=7500, vue=200, v=2.5, rcal=30, protege=0.03, nettoyage=2,
         forme=dict(CUVETTE, z0=3.0, rho=20.0, zmin=-10.0, tau0=0.8, tau1=0.0, taumax=0.8, relief=1.5)),
    # Grande région HII derrière le nuage sombre qui dessine le « golfe du Mexique » : couche plane. 25 %.
    dict(nom="Nébuleuse de l'Amérique du Nord", genre='nebuleuse_emission', image='n7000',
         centre=(hms(20, 59, 17), dms(44, 31, 44)), al=2590, vue=125, v=3.5, rcal=25, protege=0.0, nettoyage=2, ouverture=3,
         forme=dict(CUVETTE, z0=0.0, rho=1e6, zmin=-1e3, tau0=0.3, tau1=0.0, taumax=0.3, relief=0.8)),
    # Nuage ionisé par Xi Persei : couche plane. 25 %.
    dict(nom='Nébuleuse de la Californie', genre='nebuleuse_emission', image='n1499',
         centre=(hms(4, 3, 18), dms(36, 25, 18)), al=1000, vue=60, v=4.5, rcal=12, protege=0.0, nettoyage=2,
         forme=dict(CUVETTE, z0=0.0, rho=1e6, zmin=-1e3, tau0=0.25, tau1=0.0, taumax=0.25, relief=0.45)),
    # Anneau épais vu presque de face : ellipsoïde aplati, profondeur 0,6 × le grand rayon. 40 %.
    dict(nom="Nébuleuse de l'Hélice", genre='nebuleuse_planetaire', image='n7293',
         centre=(hms(22, 29, 38.55), dms(-20, 50, 13.6)), al=650, vue=6, v=7.6, rcal=None, protege=0.04,
         forme=dict(type='coquille', bruit=0.4, axes=(0.36, 0.31), profondeur=('a', 0.6), tau=0.03, relief=0.04)),
    # Tonneau allongé vu de côté : grand axe dans le plan du ciel. 35 %.
    dict(nom="Nébuleuse de l'Haltère (M27)", genre='nebuleuse_planetaire', image='m27dumont',
         centre=(hms(19, 59, 36.34), dms(22, 43, 16.1)), al=1360, vue=6, v=7.5, rcal=None, protege=0.04, nettoyage=2,
         forme=dict(type='coquille', bruit=0.4, axes=(0.49, 0.34), profondeur=('b', 1.0), tau=0.03, relief=0.03)),
    # Tonneau vu dans l'axe (O'Dell 2013) : plus long en profondeur qu'en largeur. 45 %.
    dict(nom="Nébuleuse de l'Anneau (M57)", genre='nebuleuse_planetaire', image='m57dumont',
         centre=(hms(18, 53, 35.08), dms(33, 1, 45.0)), al=2570, vue=3.5, v=8.8, rcal=None, protege=0.04,
         forme=dict(type='coquille', bruit=0.4, axes=(0.17, 0.125), profondeur=('a', 1.6), tau=0.015, relief=0.02)),
    # Coquille presque sphérique. 40 %.
    dict(nom='Nébuleuse du Hibou (M97)', genre='nebuleuse_planetaire', image='m97dumont',
         centre=(hms(11, 14, 47.73), dms(55, 1, 8.5)), al=2030, vue=5, v=9.9, rcal=None, protege=0.04, nettoyage=2,
         forme=dict(type='coquille', bruit=0.4, axes=(0.31, 0.30), profondeur=('moy', 1.0), tau=0.025, relief=0.03)),
    # 0.7 — Tête de Cheval : IC 434, front ionisé (par Sigma Orionis) du nuage L1630 ; la Tête (B33) est un doigt
    # de ce nuage, en ombre chinoise devant lui. Couche presque plane, légèrement creusée. Éclat choisi à l'oeil. 40 %.
    dict(nom='Tête de Cheval (B33)', genre='nebuleuse_sombre', image='ic434',
         centre=(hms(5, 40, 59), dms(-2, 27, 30)), al=1375, vue=25, v=5.5, rcal=None, protege=0.03, nettoyage=2,
         forme=dict(CUVETTE, z0=0.3, rho=12.0, zmin=-1.5, tau0=0.15, tau1=0.0, taumax=0.15, relief=0.2)),
    # 0.7 — Nuage de Rho Ophiuchi (mosaïque ESO/S. Guisard, 4 photos) : poussière éclairée par Antarès (jaune),
    # Rho Oph (bleu) et Sigma Sco (rouge, H-alpha). Couche plane épaisse. Éclat choisi à l'oeil. 30 %.
    dict(nom='Nuage de Rho Ophiuchi', genre='nebuleuse_sombre', image='rho_oph', fichier='mosaique',
         centre=(hms(16, 25, 35), dms(-23, 26, 50)), al=460, vue=50, v=2.0, rcal=None, protege=0.0, nettoyage=2,
         forme=dict(CUVETTE, z0=0.0, rho=1e6, zmin=-1e3, tau0=0.6, tau1=0.0, taumax=0.6, relief=0.8)),
    # 0.7 — Sac à Charbon : nuage d'attente (voir plus haut), 6,5° de côté, poussière brun-gris très peu
    # lumineuse. Forme inventée : 5 % au plus.
    dict(nom='Sac à Charbon', genre='nebuleuse_sombre', image='attente_sac', fichier='attente',
         taille=6.5, centre=(hms(12, 50, 0), dms(-62, 30, 0)), al=600, vue=60, v=4.0, rcal=None, protege=0.0,
         nettoyage=2, ouverture=2, teinte='poussiere',
         forme=dict(CUVETTE, z0=0.0, rho=1e6, zmin=-1e3, tau0=1.2, tau1=0.0, taumax=1.2, relief=1.5)),
    # Coquille de l'onde de choc, presque sphérique (rayon 18 pc). 60 %.
    dict(nom='Dentelles du Cygne', genre='reste_supernova', image='n6960',
         centre=(hms(20, 51, 0), dms(30, 40, 0)), al=2400, vue=150, v=4.5, rcal=None, protege=0.0, nettoyage=2,
         forme=dict(type='coquille', bruit=0.5, rayon=18.4, tau=0.6, relief=0.9)),
    # Cage de filaments autour de la nébuleuse synchrotron : coquille ellipsoïdale, autour du pulsar (origine). 50 %.
    dict(nom='Nébuleuse du Crabe (M1)', genre='reste_supernova', image='m1dumont',
         centre=(hms(5, 34, 31.94), dms(22, 0, 52.2)), al=6500, vue=25, v=8.4, rcal=None, protege=0.04, nettoyage=2,
         forme=dict(type='coquille', bruit=0.4, axes=(2.0, 1.45), profondeur=('geo', 1.0), tau=0.12, relief=0.11)),
]

def srgb_vers_lin(x):
    return np.where(x <= 0.04045, x/12.92, ((x + 0.055)/1.055)**2.4)

def lin_vers_srgb(x):
    return np.where(x <= 0.0031308, 12.92*x, 1.055*np.power(np.maximum(x, 0), 1/2.4) - 0.055)

def lire_coins(dossier):
    t = open(os.path.join(dossier, 'textures.json'), encoding='utf-8').read()
    d = json.loads(t, strict=False)
    out = {}
    for e in d.get('subTiles', []):
        u = e.get('imageUrl') or ''
        nom = u.rsplit('/', 1)[-1].rsplit('.', 1)[0]
        wc = e.get('worldCoords')
        if wc:
            out[nom] = dict(coins=[[(a % 360.0), b] for a, b in wc[0]], fichier=u.rsplit('/', 1)[-1],
                            credit=(e.get('imageCredits') or {}).get('short', ''))
    return out

def lire_catalogue(chemin):
    ouvrir = gzip.open if chemin.endswith('.gz') else open
    out = []
    with ouvrir(chemin, 'rt', encoding='utf-8') as f:
        for r in csv.DictReader(f):
            if not r['ra'] or not r['mag']: continue
            m = float(r['mag'])
            if -5 < m < 9.5:
                out.append((float(r['ra'])*15, float(r['dec']), m))
    return np.array(out)

def retirer_anneaux(rgb, etoiles_px, protege_xy, protege_r):
    # Chaque étoile laisse un disque ou un anneau bleuté sur ces photos. Le catalogue dit où elles sont : on bouche un
    # disque dont le rayon croît avec l'éclat (convolution normalisée des pixels voisins non masqués).
    H, W, _ = rgb.shape
    yy, xx = np.mgrid[0:H, 0:W]
    masque = np.zeros((H, W), bool)
    k = W/1024.0                                   # rayons calibrés pour une photo de 1 024 pixels
    for x, y, m in etoiles_px:
        if math.hypot(x - protege_xy[0], y - protege_xy[1]) < protege_r: continue
        r = min(max(5 + 4.0*(9 - m), 5), 36)*k
        x0, x1, y0, y1 = int(max(x - r - 1, 0)), int(min(x + r + 2, W)), int(max(y - r - 1, 0)), int(min(y + r + 2, H))
        if x1 <= x0 or y1 <= y0: continue
        masque[y0:y1, x0:x1] |= np.hypot(xx[y0:y1, x0:x1] - x, yy[y0:y1, x0:x1] - y) <= r
    if not masque.any():
        return rgb, 0.0
    garde = (~masque).astype(float)
    sortie = rgb.copy()
    fait = ~masque
    for sig in (4, 10, 25):                        # du plus fin au plus large : les grands trous se remplissent aussi
        num = np.stack([ndimage.gaussian_filter(rgb[..., c]*garde, sig*k) for c in range(3)], -1)
        den = ndimage.gaussian_filter(garde, sig*k)
        a_remplir = masque & ~fait & (den > 0.05)
        sortie[a_remplir] = (num/np.maximum(den, 1e-6)[..., None])[a_remplir]
        fait |= a_remplir
    poids = ndimage.gaussian_filter(masque.astype(float), 1.5*k)[..., None]
    return rgb*(1 - poids) + sortie*poids, masque.mean()

def retirer_etoiles(rgb, protege_xy, protege_r, rayon=5, aire_max=150, contraste=0.6):
    # Étoiles absentes du catalogue : points compacts, ronds et contrastés seulement (les filaments restent).
    L = rgb @ np.array([0.2126, 0.7152, 0.0722])
    disque = np.hypot(*np.mgrid[-rayon:rayon + 1, -rayon:rayon + 1]) <= rayon
    fond = ndimage.grey_opening(L, footprint=disque)
    reste = L - fond
    cand = (reste > 0.006) & (reste > contraste*fond)
    yy, xx = np.mgrid[0:L.shape[0], 0:L.shape[1]]
    cand &= np.hypot(xx - protege_xy[0], yy - protege_xy[1]) > protege_r
    lab, n = ndimage.label(cand)
    if n == 0:
        return rgb, 0.0
    garde = np.zeros(n + 1, bool)
    for i, sl in enumerate(ndimage.find_objects(lab), 1):
        h, w = sl[0].stop - sl[0].start, sl[1].stop - sl[1].start
        aire = (lab[sl] == i).sum()
        garde[i] = aire < aire_max and max(h, w) < 2.5*min(h, w) + 1 and aire > 0.35*h*w
    masque = ndimage.binary_dilation(garde[lab], iterations=2)
    lisse = np.stack([ndimage.gaussian_filter(ndimage.grey_opening(rgb[..., c], footprint=disque), 2) for c in range(3)], -1)
    poids = ndimage.gaussian_filter(masque.astype(float), 1.0)[..., None]
    return rgb*(1 - poids) + lisse*poids, masque.mean()

def gnomonique(ra, de, ra0, de0):
    a, d, a0, d0 = map(np.radians, (ra, de, ra0, de0))
    cc = np.sin(d0)*np.sin(d) + np.cos(d0)*np.cos(d)*np.cos(a - a0)
    xi = np.cos(d)*np.sin(a - a0)/cc                     # vers l'est
    eta = (np.cos(d0)*np.sin(d) - np.sin(d0)*np.cos(d)*np.cos(a - a0))/cc   # vers le nord
    return xi, eta

def unit(ra, de):
    a, d = math.radians(ra), math.radians(de)
    return np.array([math.cos(d)*math.cos(a), math.cos(d)*math.sin(a), math.sin(d)])

def base_locale(ra0, de0):
    a = math.radians(ra0)
    visee = unit(ra0, de0)
    est = np.array([-math.sin(a), math.cos(a), 0.0])
    nord = np.cross(visee, est)
    return A_G @ est, A_G @ nord, A_G @ visee            # en repère galactique

def ellipsoide(f, grille, gx, gy):
    # Axes de l'enveloppe : donnés (rayon, ou demi-axes publiés) ; l'orientation du grand axe vient des moments de
    # l'image (partie brillante, au-dessus de 10 % du maximum). Pour une coquille mince projetée, <x²> = a²/3.
    if 'rayon' in f:
        a = b = c = f['rayon']; pa = 0.0
    else:
        L = grille @ np.array([0.2126, 0.7152, 0.0722])
        w = np.where(L > 0.1*L.max(), L, 0)
        sw = w.sum()
        mxx, myy, mxy = (w*gx*gx).sum()/sw, (w*gy*gy).sum()/sw, (w*gx*gy).sum()/sw
        val, vec = np.linalg.eigh(np.array([[mxx, mxy], [mxy, myy]]))
        a, b = math.sqrt(3.0*val[1]), math.sqrt(3.0*val[0])
        if isinstance(f['axes'], tuple): a, b = f['axes']
        pa = math.degrees(math.atan2(vec[0, 1], vec[1, 1]))           # angle du grand axe, du nord vers l'est
        qui, coef = f['profondeur']
        c = coef*{'a': a, 'b': b, 'moy': 0.5*(a + b), 'geo': math.sqrt(a*b)}[qui]
    t = math.radians(pa)
    u = np.array([math.sin(t), math.cos(t), 0.0]); v = np.array([math.cos(t), -math.sin(t), 0.0]); z = np.array([0, 0, 1.0])
    Q = np.outer(u, u)/a**2 + np.outer(v, v)/b**2 + np.outer(z, z)/c**2
    return (a, b, c, pa), Q

# Mosaïque de Rho Ophiuchi : quatre photos de 512 px (rho-a00 en bas à gauche, a10 en bas à droite, a01 en haut
# à gauche, a11 en haut à droite : leurs coins se touchent dans textures.json) -> une image de 1 024 px.
def mosaique_rho_oph(dossier, coins, sortie):
    tuiles = {k: Image.open(os.path.join(dossier, coins['rho-' + k]['fichier'])).convert('RGB')
              for k in ('a00', 'a10', 'a01', 'a11')}
    n = tuiles['a00'].size[0]
    m = Image.new('RGB', (2*n, 2*n))
    m.paste(tuiles['a01'], (0, 0)); m.paste(tuiles['a11'], (n, 0))
    m.paste(tuiles['a00'], (0, n)); m.paste(tuiles['a10'], (n, n))
    m.save(sortie)
    c = [coins['rho-a00']['coins'][0], coins['rho-a10']['coins'][1], coins['rho-a11']['coins'][2],
         coins['rho-a01']['coins'][3]]
    return dict(coins=c, fichier=sortie, credit=coins['rho-a00']['credit'])

# Nuage d'attente : une portion d'image d'exemple, posée sur un carré de « taille » degrés centré sur l'objet
# (nord en haut, est à gauche, comme une photo du ciel)
def coins_carre(ra0, de0, taille):
    # carré exact dans le plan tangent (projection gnomonique inverse) : l'ajustement affine est alors parfait
    h = math.tan(math.radians(taille/2.0))
    a0, d0 = math.radians(ra0), math.radians(de0)
    out = []
    for xi, eta in ((h, -h), (-h, -h), (-h, h), (h, h)):          # est-sud, ouest-sud, ouest-nord, est-nord
        rho = math.hypot(xi, eta); c = math.atan(rho)
        de = math.asin(math.cos(c)*math.sin(d0) + eta*math.sin(c)*math.cos(d0)/rho)
        ra = a0 + math.atan2(xi*math.sin(c), rho*math.cos(d0)*math.cos(c) - eta*math.sin(d0)*math.sin(c))
        out.append([math.degrees(ra) % 360.0, math.degrees(de)])
    return out

def preparer(neb, dossier, coins, catalogue, apercus):
    info = coins[neb['image']]
    rgb = srgb_vers_lin(np.asarray(Image.open(os.path.join(dossier, info['fichier'])).convert('RGB')).astype(np.float64)/255)
    if neb.get('teinte') == 'poussiere':           # poussière : brun-gris, à peine colorée, reliefs adoucis
        L = rgb @ np.array([0.2126, 0.7152, 0.0722])
        L = L/(L + 0.25)
        rgb = L[..., None]*np.array([1.0, 0.80, 0.62])[None, None, :]
    H, W, _ = rgb.shape
    C = np.array(info['coins'])
    D = neb['al']/AL_PAR_PC
    ra0, de0 = neb['centre']
    # coins -> (x, y) en pc ; ajustement affine (u, v) <-> (x, y) (champ petit : écart négligeable)
    xi, eta = gnomonique(C[:, 0], C[:, 1], ra0, de0)
    XY = np.stack([xi*D, eta*D], 1)
    UV = np.array([[0, 0], [1, 0], [1, 1], [0, 1]], float)
    Aff, *_ = np.linalg.lstsq(np.hstack([XY, np.ones((4, 1))]), UV, rcond=None)     # (x, y, 1) -> (u, v)
    residu = np.abs(np.hstack([XY, np.ones((4, 1))]) @ Aff - UV).max()
    u0, v0 = np.array([0, 0, 1]) @ Aff
    centre_px = (u0*W, (1 - v0)*H)
    protege = neb['protege']*W
    print(f"  photo {W}×{H} (crédit : {info['credit']}) ; origine au pixel ({centre_px[0]:.0f}, {centre_px[1]:.0f}) ;"
          f" résidu affine {residu:.4f}")
    if catalogue is not None and len(catalogue) and neb.get('fichier') != 'attente':   # (étoiles inventées)
        dra = np.abs(((catalogue[:, 0] - ra0 + 180) % 360) - 180)*math.cos(math.radians(de0))
        proches = catalogue[(dra < 6) & (np.abs(catalogue[:, 1] - de0) < 6)]
        if len(proches):
            xi_e, eta_e = gnomonique(proches[:, 0], proches[:, 1], ra0, de0)
            uv_e = np.stack([xi_e*D, eta_e*D, np.ones(len(proches))], 1) @ Aff
            dans = (uv_e[:, 0] > -0.05) & (uv_e[:, 0] < 1.05) & (uv_e[:, 1] > -0.05) & (uv_e[:, 1] < 1.05)
            etoiles_px = [(u*W - 0.5, (1 - v)*H - 0.5, m) for (u, v), m in zip(uv_e[dans], proches[dans, 2])]
            rgb, part = retirer_anneaux(rgb, etoiles_px, centre_px, protege)
            print(f'  {len(etoiles_px)} étoiles du catalogue dans le champ ; disques bouchés : {part:.1%}')
    rgb, part = retirer_etoiles(rgb, centre_px, protege)
    if neb.get('nettoyage', 1) >= 2:                 # champs riches en étoiles : aussi les plus grosses
        rgb, part2 = retirer_etoiles(rgb, centre_px, protege, rayon=9, aire_max=600*(W/1024)**2, contraste=0.8)
        part += part2
    if neb.get('ouverture', 0) > 0:                  # champ saturé d'étoiles : on efface tout point plus petit que ça
        o = neb['ouverture']
        d_ = np.hypot(*np.mgrid[-o:o + 1, -o:o + 1]) <= o
        rgb = np.stack([ndimage.grey_opening(rgb[..., c], footprint=d_) for c in range(3)], -1)
    print(f'  étoiles retirées (points) : {part:.1%}')
    # fond du ciel de la photo : à retirer, sinon une plaque grise apparaît vue de côté
    fond = np.quantile(rgb.reshape(-1, 3), 0.30, axis=0)
    rgb = np.maximum(rgb - fond*1.1, 0)
    # bords adoucis (pas d'arête visible de côté)
    uu, vv = np.meshgrid((np.arange(W) + 0.5)/W, 1 - (np.arange(H) + 0.5)/H)
    bord = np.minimum.reduce([uu, 1 - uu, vv, 1 - vv])
    rgb *= (np.clip(bord/0.08, 0, 1)**2)[..., None]
    # grille locale régulière (x vers l'est, y vers le nord), ligne 0 au sud
    x0, x1, y0, y1 = XY[:, 0].min(), XY[:, 0].max(), XY[:, 1].min(), XY[:, 1].max()
    N = min(max(W, H), 1024)
    gx, gy = np.meshgrid(x0 + (np.arange(N) + 0.5)*(x1 - x0)/N, y0 + (np.arange(N) + 0.5)*(y1 - y0)/N)
    uv = np.stack([gx.ravel(), gy.ravel(), np.ones(N*N)], 1) @ Aff
    col, lig = uv[:, 0]*W - 0.5, (1 - uv[:, 1])*H - 0.5
    hors = ((uv[:, 0] < 0) | (uv[:, 0] > 1) | (uv[:, 1] < 0) | (uv[:, 1] > 1)).reshape(N, N)
    grille = np.stack([ndimage.map_coordinates(rgb[..., c], [lig, col], order=1, mode='constant').reshape(N, N)
                       for c in range(3)], -1)
    grille[hors] = 0
    grille = np.maximum(grille, 0)
    # calibration : magnitude intégrée -> flux (étoile de magnitude 0 = 1) par stéradian
    lum = grille @ np.array([0.2126, 0.7152, 0.0722])
    om = ((x1 - x0)/N/D)*((y1 - y0)/N/D)
    r = np.hypot(gx, gy)
    zone = r < neb['rcal'] if neb['rcal'] else np.ones_like(r, bool)
    K = 10**(-0.4*neb['v'])/(lum[zone].sum()*om)
    image = grille*K
    f = dict(neb['forme'])
    typ = TYPES[f['type']]
    ell = (0, 0, 0, 1, 1, 1, 0, 0, 0, 1)
    if typ == 0:
        rr = np.linspace(0, max(math.hypot(x, y) for x in (x0, x1) for y in (y0, y1)), 2000)
        zf = np.maximum(f['z0'] - rr*rr/(2*f['rho']), f['zmin'])
        tau = np.minimum(f['tau0'] + f['tau1']*rr, f['taumax'])
        zlo = float((zf - 3*tau).min() - 3*f['relief']); zhi = float((zf + 3*tau).max() + 3*f['relief'])
        forme = (f['z0'], f['rho'], f['zmin'], f['tau0'], f['tau1'], f['taumax'], f['bruit'], f['relief'])
        desc = f"cuvette, front à {f['z0']} pc, couche {f['tau0']} à {f['taumax']} pc"
    else:
        (a, b, c, pa), Q = ellipsoide(f, grille, gx, gy)
        demi_z = 1.0/math.sqrt(Q[2, 2])                     # sans inclinaison vers nous : demi-profondeur = c
        marge = 3*(f['tau'] + f['relief'])
        zlo, zhi = -demi_z - marge, demi_z + marge
        # hors de l'ellipse projetée, la photo est atténuée : exp(-((rho - 1)/0,4)²), rho = rayon elliptique
        rho = np.sqrt(Q[0, 0]*gx*gx + 2*Q[0, 1]*gx*gy + Q[1, 1]*gy*gy)
        image *= np.where(rho > 1, np.exp(-((rho - 1)/0.4)**2), 1.0)[..., None]
        aeff = math.sqrt(a*b)
        zlo, zhi = min(zlo, -9*f['tau'] - 3*f['relief']), max(zhi, 9*f['tau'] + 3*f['relief'])
        ell = (0.0, 0.0, 0.0, Q[0, 0], Q[1, 1], Q[2, 2], Q[0, 1], Q[0, 2], Q[1, 2], aeff)
        forme = (0, 0, 0, f['tau'], 0, f['tau'], f['bruit'], f['relief'])
        desc = f"{f['type']} {a:.2f} × {b:.2f} × {c:.2f} pc, grand axe à {pa:.0f}°, épaisseur {f['tau']} pc"
    print(f'  grille {N}×{N} sur {x1 - x0:.2f} × {y1 - y0:.2f} pc ; {desc} ; z {zlo:.2f} à {zhi:.2f} pc')
    est, nord, visee = base_locale(ra0, de0)
    centre = A_G @ (unit(ra0, de0)*D)
    if apercus:   # image recalée et nettoyée, orientée comme le ciel (nord en haut, est à gauche)
        x = np.clip(image/max(np.quantile(image, 0.999), 1e-30), 0, 1)
        Image.fromarray((lin_vers_srgb(x)[::-1, ::-1]*255).astype(np.uint8)).resize((384, 384)).save(
            os.path.join(apercus, neb['image'] + '_nettoyee.png'))
    # échelle des motifs du bruit : celle d'Orion (vue à 12,3 pc) ramenée à la distance de vue de chaque objet
    kb = 12.27/(neb['vue']/AL_PAR_PC)
    return dict(nom=neb['nom'], type=typ, centre=centre, est=est, nord=nord, visee=visee,
                ext=(x0, y0, x1 - x0, y1 - y0), image=image.astype(np.float32), forme=forme, zlo=zlo, zhi=zhi,
                ell=ell, kb=kb)

def bruit3d(n=128, graine=7):
    # bruit lissé, ramené à une loi normale réduite x, codé sur un octet : 0,5 + x/6 (de -3 à +3 écarts-types)
    rng = np.random.default_rng(graine)
    b = ndimage.gaussian_filter(rng.standard_normal((n, n, n)), 2.0, mode='wrap')
    b = (b - b.mean())/b.std()
    return np.round(np.clip(0.5 + b/6, 0, 1)*255).astype(np.uint8)

def fmt_hms(deg):
    t = int(round((deg % 360.0)/15.0*36000)) % (24*36000)          # dixièmes de seconde
    return f'{t//36000:02d}:{(t//600) % 60:02d}:{(t % 600)/10:04.1f}'

def fmt_dms(deg):
    sg = '-' if deg < 0 else '+'; t = int(round(abs(deg)*3600))
    return f'{sg}{t//3600:02d}:{(t//60) % 60:02d}:{t % 60:02d}'

def webp(rgb8):                            # image RVB 8 bits -> octets JPEG (0.8 : qualité 92, couleurs 4:4:4 ;
    import io                              # le WebP n'est lu qu'à partir de macOS 11) ; nom gardé pour l'historique
    from PIL import Image
    f = io.BytesIO(); Image.fromarray(rgb8).save(f, 'JPEG', quality=92, subsampling=0, optimize=True)
    return f.getvalue()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('dossier'); ap.add_argument('sortie')
    ap.add_argument('--catalogue', help='HYG (csv) : positions des étoiles à effacer des photos')
    ap.add_argument('--apercus', help='dossier où écrire les images nettoyées (contrôle)')
    ap.add_argument('--destinations', help='fichier où écrire les lignes de destinations des nébuleuses')
    ap.add_argument('--attente', help="portion d'image d'exemple pour les nuages d'attente (Sac à Charbon)")
    a = ap.parse_args()
    coins = lire_coins(a.dossier)
    cat = lire_catalogue(a.catalogue) if a.catalogue else None
    if a.apercus: os.makedirs(a.apercus, exist_ok=True)
    travail = os.path.dirname(os.path.abspath(a.sortie))
    for neb in NEBULEUSES:
        if neb.get('fichier') == 'mosaique':
            coins[neb['image']] = mosaique_rho_oph(a.dossier, coins, os.path.join(travail, 'rho_oph_mosaique.png'))
        elif neb.get('fichier') == 'attente':
            if not a.attente: raise SystemExit("--attente manquant (image du nuage d'attente)")
            coins[neb['image']] = dict(coins=coins_carre(*neb['centre'], neb['taille']), fichier=os.path.abspath(a.attente),
                                       credit="image d'exemple (nuage d'attente)")
    nebs = []
    for neb in NEBULEUSES:
        print(neb['nom'])
        nebs.append(preparer(neb, a.dossier, coins, cat, a.apercus))
    bruit = bruit3d()
    # nebuleuses.bin, version 3 (petit-boutiste) : « GVNB », version, nombre, côté du bruit ; puis un bloc de
    # 256 octets par nébuleuse : nom (64 o) ; à 64, 16 flottants (origine, axes est, nord, visée, étendue
    # x0 y0 lx ly) ; à 128, 8 flottants (z0, rho, zmin, tau0, tau1, taumax, modulation, relief) ; à 160, largeur,
    # hauteur, position de l'image, type (entiers) ; à 176, z min et z max ; à 184, échelle de l'image ; à 188,
    # 10 flottants de l'ellipsoïde (centre x y z, Q11 Q22 Q33 Q12 Q13 Q23, rayon moyen) ; à 228, échelle du bruit ;
    # à 232, taille de l'image en octets. Puis les images (0.6 : WebP qualité 90, sRGB, valeur 1 = échelle, ligne 0
    # au sud : seize fois moins de place qu'en brut) et le bruit 3D (octets).
    entetes, donnees = [], []
    pos = 16 + 256*len(nebs)
    for nb in nebs:
        img = nb['image']; h, w, _ = img.shape
        echelle = float(np.quantile(img.max(-1), 0.9995))           # les rares pixels plus brillants saturent
        q = np.round(np.clip(lin_vers_srgb(np.clip(img/echelle, 0, 1)), 0, 1)*255).astype(np.uint8)
        rgba = webp(q)
        bloc = bytearray(256)
        nom = nb['nom'].encode('utf-8')[:63]
        bloc[:len(nom)] = nom
        struct.pack_into('<16f', bloc, 64, *nb['centre'], *nb['est'], *nb['nord'], *nb['visee'], *nb['ext'])
        struct.pack_into('<8f', bloc, 128, *nb['forme'])
        struct.pack_into('<4I', bloc, 160, w, h, pos, nb['type'])
        struct.pack_into('<3f', bloc, 176, nb['zlo'], nb['zhi'], echelle)
        struct.pack_into('<10f', bloc, 188, *nb['ell'])
        struct.pack_into('<f', bloc, 228, nb['kb'])
        struct.pack_into('<I', bloc, 232, len(rgba))
        entetes.append(bloc); donnees.append(rgba); pos += len(rgba)
    with open(a.sortie, 'wb') as fo:
        fo.write(struct.pack('<4sIII', b'GVNB', 3, len(nebs), bruit.shape[0]))
        for b in entetes: fo.write(b)
        for d in donnees: fo.write(d)
        fo.write(bruit.tobytes())
    print(f'{a.sortie} : {os.path.getsize(a.sortie):,} octets')
    if a.destinations:
        with open(a.destinations, 'w', encoding='utf-8') as f:
            for neb in NEBULEUSES:
                f.write(f"{neb['nom']} ; {neb['genre']} ; {fmt_hms(neb['centre'][0])} ; {fmt_dms(neb['centre'][1])} ;"
                        f" {neb['al']} ; {neb['vue']}\n")

if __name__ == '__main__':
    main()
