# GaiaVoyage 0.5 — la lueur de la Voie lactée (fond de ciel), d'après la carte du ciel de Gaia EDR3.
#
# Source : « The colour of the sky from Gaia's Early Data Release 3 – equirectangular projection »,
# ESA/Gaia/DPAC, CC BY-SA 3.0 IGO, A. Moitinho (16 000 × 8 000 pixels, coordonnées galactiques, centre au milieu,
# longitude croissante vers la gauche). Chaque pixel = somme du flux de toutes les étoiles qui y tombent (1,8 milliard).
#
# Ce que fait ce script, dans l'ordre :
#   1. remet la carte en lumière linéaire. Mesuré sur 1,9 million d'étoiles isolées de notre catalogue (haute
#      latitude) : valeur = 10^4,211 × flux^0,4202 (flux en « étoiles de magnitude 0 »), saturée à 255 vers la
#      magnitude 10,7. Même loi pour les trois couches (rouge = RP, vert = G, bleu = BP) ;
#   2. retire les doublons : dans chaque pixel, la part de lumière des étoiles que nous dessinons déjà en 3D
#      (catalogue Gaia DR4 14M, vu du Soleil) ; puis les « points » qui restent (étoiles plus brillantes que la
#      magnitude 14 absentes du catalogue) sont remplacés par la médiane de leurs voisins. Il reste la lueur des
#      étoiles trop faibles ou trop lointaines pour le catalogue ;
#   3. efface les objets dessinés en 3D : 6 amas globulaires, M31 et M33 (bouchage par les alentours) ;
#   4. (les Nuages de Magellan restent dans la carte : le shader les tient à l'infini — deux disques doux autour de
#      leurs centres, voir EXTERIEURES —, alors que la lueur de la Voie lactée est peinte sur une sphère de
#      35 000 AL autour du Soleil, pour la parallaxe) ;
#   5. ramène à 4 000 × 2 000 (somme des flux par blocs de 4 × 4), divise par la surface de chaque pixel
#      (cos b) : brillance de surface, en « étoiles de magnitude 0 par degré carré » ;
#   6. équilibre les couleurs sur celles des étoiles 3D, puis code chaque couche en 8 bits :
#      e = (brillance / 0,4)^(1/4) ; le shader fait l'inverse (e^4 × 0,4).
#      0,4 = 4 000 étoiles de magnitude 10 par degré carré, au-dessus du plus brillant de la Voie lactée.
# Fichier : 4 000 × 2 000, ligne 0 = pôle nord galactique, colonne 0 = longitude 180°.
#   voie_lactee.png  : sans perte (7,8 Mo au lieu de 24 Mo en brut) : l'original ; l'app ne le lit que sous
#                      Catalina (macOS 10.15 ne lit pas le WebP) ;
#   voie_lactee.webp : celui de l'app : WebP qualité 90 (méthode 6), 0,60 Mo (0.12, choix d'Alex : ces images
#                      pèsent peu à côté des étoiles ; 0.11 : qualité 84, 0,33 Mo).
#   Le nom de sortie choisit le format ; avec .webp, l'original .png est écrit à côté.
#
# Usage : python3 -I preparer_voie_lactee.py <carte 16k.png> <gaia_dr4_14M.npz> <voie_lactee.webp> [--apercu x.jpg]
import sys, math, argparse, struct
import numpy as np
import cv2

C_LOI, P_LOI = 10**4.211, 0.4202          # valeur = C × flux^P (étape 1)
# Balance des couleurs : sur 1 million d'étoiles isolées (B-V connu), les rapports rouge/vert et bleu/vert de la
# carte, comparés à notre table de couleurs (celle des étoiles 3D), demandent rouge × 1,367 et bleu × 0,786.
# La lueur a ainsi les mêmes couleurs que les étoiles : c'est la lumière de celles qu'on ne dessine pas une à une.
BALANCE = np.array([1.367, 1.0, 0.786])
# Couches saturées (255) au coeur de la Voie lactée : le rouge sature le premier (99,9 % des pixels à la fenêtre
# de Baade), puis le vert. On les estime depuis la couche voisine non saturée, avec les rapports médians mesurés
# sur les pixels brillants non saturés (|b| < 20°) : rouge/vert = 1,45, vert/bleu = 1,05.
RHO_RV, RHO_VB = 1.45, 1.05
ECHELLE = 0.4                             # brillance codée par e = 1 (étape 6)
A_G = np.array([[-0.0548755604162154, -0.8734370902348850, -0.4838350155487132],
                [ 0.4941094278755837, -0.4448296299600112,  0.7469822444972189],
                [-0.8676661490190047, -0.1980763734312015,  0.4559837761750669]])

def gal(ra, de):                          # degrés ICRS -> (l, b) degrés
    r, d = math.radians(ra), math.radians(de)
    v = A_G @ np.array([math.cos(d)*math.cos(r), math.cos(d)*math.sin(r), math.sin(d)])
    return math.degrees(math.atan2(v[1], v[0])), math.degrees(math.asin(v[2]))

def hms(s): h, m, x = (float(t) for t in s.split(':')); return 15*(h + m/60 + x/3600)
def dms(s):
    g = -1 if s.strip().startswith('-') else 1
    d, m, x = (abs(float(t)) for t in s.split(':')); return g*(d + m/60 + x/3600)

# objets dessinés en 3D, à effacer de la carte : les 6 amas globulaires de preparer_donnees.py, M31 et M33 (Gaia
# n'en voit presque rien : un point magenta ; les modèles 3D sont plus beaux). Ascension droite, déclinaison, rayon (°)
EN_3D = [('16:41:41.24', '+36:27:35.5', 0.5), ('16:23:35.22', '-26:31:32.7', 0.7),
         ('18:36:23.94', '-23:54:17.1', 0.6), ('13:26:47.24', '-47:28:46.5', 1.0),
         ('00:24:05.36', '-72:04:53.2', 0.8), ('15:18:33.22', '+02:04:51.7', 0.5),
         ('00:42:44.3', '+41:16:09', 0.5), ('01:33:50.9', '+30:39:36', 0.4)]
# galaxies extérieures gardées dans la carte, tenues à l'infini par le shader (mêmes valeurs dans GaiaVoyage.metal
# et apercu.py) : l, b, rayon plein, rayon où le masque tombe à 0 (degrés)
EXTERIEURES = [(280.47, -32.89, 5.5, 7.5), (302.81, -44.33, 2.6, 3.8)]   # Grand et Petit Nuage de Magellan

def distance_angulaire(l0, b0, L, B):    # tableaux de degrés -> degrés
    l0, b0, L, B = map(np.radians, (l0, b0, L, B))
    c = np.sin(b0)*np.sin(B) + np.cos(b0)*np.cos(B)*np.cos(L - l0)
    return np.degrees(np.arccos(np.clip(c, -1, 1)))

def moyenne_circulaire(x, k):             # moyenne glissante de largeur k sur une ligne qui fait le tour du ciel
    n = len(x)
    c = np.concatenate([np.zeros((1,) + x.shape[1:]), np.cumsum(np.concatenate([x[-k:], x, x[:k]]), axis=0)])
    debut = np.arange(n) + k - k//2
    return (c[debut + k] - c[debut])/k

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('carte'); ap.add_argument('catalogue'); ap.add_argument('sortie')
    ap.add_argument('--apercu')
    a = ap.parse_args()
    img = cv2.imread(a.carte, cv2.IMREAD_UNCHANGED)[..., ::-1]            # RVB, 8 bits
    H, W = img.shape[:2]
    assert (W, H) == (16000, 8000), (W, H)
    # catalogue vu du Soleil : pixel et flux de chaque étoile
    z = np.load(a.catalogue)
    p = z['gal'].astype(np.float64); r = np.linalg.norm(p, axis=1); ok = r > 0
    p, r, mabs = p[ok], r[ok], z['mabs'][ok].astype(np.float64)
    l = np.degrees(np.arctan2(p[:, 1], p[:, 0])); b = np.degrees(np.arcsin(np.clip(p[:, 2]/r, -1, 1)))
    f = 10**(-0.4*(mabs + 5*np.log10(r/10)))
    col = np.floor((0.5 - l/360)*W).astype(np.int64) % W
    row = np.clip(np.floor((0.5 - b/180)*H).astype(np.int64), 0, H - 1)
    del z, p, r, mabs, l, b
    F_SEUIL = 10**(-0.4*14)                # « point » à effacer : plus brillant que la magnitude 14
    F_SAT = (255/C_LOI)**(1/P_LOI)         # flux d'un pixel saturé (magnitude 10,7)
    W4, H4 = W//4, H//4
    out = np.zeros((H4, W4, 3), np.float64)
    BANDE, M = 1000, 4
    for r0 in range(0, H, BANDE):
        r1 = min(r0 + BANDE, H); a0, a1 = max(r0 - M, 0), min(r1 + M, H)
        v = img[a0:a1].astype(np.float32)
        F = (v/C_LOI)**(1/P_LOI)                                         # 1. lumière linéaire
        satR, sat, satB = v[..., 0] >= 255, v[..., 1] >= 255, v[..., 2] >= 255
        F[..., 1] = np.where(sat & ~satB, np.maximum(F[..., 1], F[..., 2]*RHO_VB), F[..., 1])
        F[..., 0] = np.where(satR, np.maximum(F[..., 0], F[..., 1]*RHO_RV), F[..., 0])
        cat = np.zeros((a1 - a0, W), np.float32)                        # 2. lumière du catalogue
        s = (row >= a0) & (row < a1)
        np.add.at(cat, (row[s] - a0, col[s]), f[s])
        part = np.where(F[..., 1] > 0, np.minimum(cat/np.maximum(F[..., 1], 1e-30), 1), 0)
        C = F*(1 - part)[..., None]
        # pixel saturé : étoile brillante isolée (les voisins ne le sont pas) -> médiane des voisins ;
        # au coeur du bulbe (voisins saturés aussi) c'est la lueur elle-même : on la garde telle quelle.
        medF = np.stack([cv2.medianBlur(np.ascontiguousarray(F[..., k]), 5) for k in range(3)], -1)
        satiso = sat & (medF[..., 1] < 0.9*F_SAT)
        C[satiso] = medF[satiso]
        C[sat & ~satiso] = F[sat & ~satiso]
        med = np.stack([cv2.medianBlur(np.ascontiguousarray(C[..., k]), 5) for k in range(3)], -1)
        pic = (C[..., 1] > 6*med[..., 1]) & (C[..., 1] > F_SEUIL)    # étoiles hors catalogue, plus brillantes que 14
        C[pic] = med[pic]
        pic |= satiso
        C = C[r0 - a0:r0 - a0 + (r1 - r0)]
        out[r0//4:r1//4] = C.reshape((r1 - r0)//4, 4, W4, 4, 3).sum(axis=(1, 3))   # 5. blocs de 4 × 4
        print(f"lignes {r0}-{r1} : {pic[r0 - a0:r0 - a0 + (r1 - r0)].sum()} points effacés", flush=True)
    # grilles de coordonnées des pixels 4k (centres)
    L = (0.5 - (np.arange(W4) + 0.5)/W4)*360
    B = (0.5 - (np.arange(H4) + 0.5)/H4)*180
    LL, BB = np.meshgrid(L, B)
    # 3. objets 3D : bouchage par les alentours. Remplissage « harmonique » : chaque pixel du disque devient la
    #    moyenne de ses 4 voisins, jusqu'à stabilité ; les valeurs restent entre celles du bord.
    for ad, de, rayon in EN_3D:
        lg, bg = gal(hms(ad), dms(de))
        c0 = int((0.5 - lg/360)*W4) % W4; r0 = int((0.5 - bg/180)*H4); n = int(rayon/0.09) + 4
        rr = np.arange(r0 - n, r0 + n + 1); cc = np.arange(c0 - n, c0 + n + 1) % W4
        bloc = out[np.ix_(rr, cc)]
        m = distance_angulaire(lg, bg, LL[np.ix_(rr, cc)], BB[np.ix_(rr, cc)]) < rayon
        bloc[m] = np.median(bloc[~m], axis=0)
        for _ in range(400):
            moy = 0.25*(np.roll(bloc, 1, 0) + np.roll(bloc, -1, 0) + np.roll(bloc, 1, 1) + np.roll(bloc, -1, 1))
            bloc[m] = moy[m]
        out[np.ix_(rr, cc)] = bloc
    # 5. brillance de surface : flux du pixel / surface du pixel (degrés carrés)
    surf = (360/W4)*(180/H4)*np.maximum(np.cos(np.radians(BB)), 0.005)
    sb = out/surf[..., None]*BALANCE
    # grain des étoiles faibles : près des pôles les pixels rétrécissent (cos b) ; on moyenne chaque ligne sur une
    # largeur de 1/cos b pixels (même surface de ciel partout), puis un léger flou
    for i in range(H4):
        k = int(min(round(1/max(math.cos(math.radians(B[i])), 1e-3)), W4//4))
        if k > 1: sb[i] = moyenne_circulaire(sb[i], k)
    sb = cv2.GaussianBlur(sb.astype(np.float32), (0, 0), 0.7)
    # derniers points isolés (4k) : médiane des voisins
    med = np.stack([cv2.medianBlur(np.ascontiguousarray(sb[..., k]), 5) for k in range(3)], -1)
    pic = sb[..., 1] > 4*med[..., 1] + 1e-4
    sb[pic] = med[pic]
    print('points isolés effacés en 4k :', pic.sum())
    print('brillance (étoiles de magnitude 0 par degré carré) : max', sb.max(), ' quantiles vert',
          np.percentile(sb[..., 1], [50, 90, 99, 99.9]))
    print('part au-dessus de l\'échelle :', np.mean(sb[..., 1] > ECHELLE)*100, '%')
    # 6. codage 8 bits
    e = np.clip(sb/ECHELLE, 0, 1)**0.25
    from PIL import Image
    im = Image.fromarray(np.round(e*255).astype(np.uint8))
    if a.sortie.lower().endswith('.webp'):                               # 0.11 : celui de l'app, et l'original
        im.save(a.sortie, 'WEBP', quality=90, method=6)
        im.save(a.sortie[:-5] + '.png', 'PNG')
    else:
        im.save(a.sortie, 'PNG')
    if a.apercu:                                                         # aperçu : comme une photo, gamma 2,2
        x = 1 - np.exp(-sb/ECHELLE*4)
        x = (np.clip(x, 0, 1)**(1/2.2)*255).astype(np.uint8)
        cv2.imwrite(a.apercu, cv2.resize(x[..., ::-1], (2000, 1000), interpolation=cv2.INTER_AREA), [cv2.IMWRITE_JPEG_QUALITY, 90])

if __name__ == '__main__':
    main()
