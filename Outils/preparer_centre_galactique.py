#!/usr/bin/env python3
# GaiaVoyage 0.9 — centre galactique vu par le Nancy Grace Roman Space Telescope (NASA, STScI, Caltech/IPAC).
#
# Usage : python3 preparer_centre_galactique.py <image Roman (jpg)> <ciel.bin> <dossier de sortie> [--vote]
#
# Ce que l'on garde de l'image : son DÉTAIL FIN seulement (filaments sombres, grain des étoiles du bulbe que Gaia ne
# voit pas). La couleur et la lumière d'ensemble restent celles de la carte du ciel (voie_lactee.png) : le raccord
# est donc invisible par construction.
#   1. Recalage sur les étoiles du catalogue (vues du Soleil) : vote (rotation, échelle, parité, position), puis
#      transformation affine par moindres carrés sur ~3 000 étoiles appariées (écart ~0,5 pixel, 2,4″).
#   2. Les étoiles du catalogue sont effacées de l'image (le programme les dessine lui-même, en 3D), comme au
#      correcteur de Photoshop : bouchage en douceur (Telea), puis grain recopié d'un endroit voisin sans étoile.
#   3. Détail = lumière / lumière adoucie (flou gaussien de 35 pixels, l'échelle de la carte du ciel) ; il s'efface
#      vers 1 (aucun effet) sur 600 pixels (0,77°) avant les bords de la mosaïque : passage très progressif.
#   4. Sortie : centre_galactique.jpg (2 048 pixels de large, gris : 64 × détail, linéaire : les versions réduites
#      que calcule le GPU gardent alors la lumière moyenne ; en logarithme, elles l'assombrissaient) et
#      centre_galactique.txt (projection : u = h1·q / c·q, v = h2·q / c·q, q direction galactique vue du Soleil).
import sys, os, math, subprocess, tempfile
import numpy as np, cv2
from scipy.spatial import cKDTree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apercu

# Sgr A* (RA 17:45:40.04, Dec -29:00:28.1) : centre du plan tangent
L0, B0 = math.radians(359.94423), math.radians(-0.04608)
C = np.array([math.cos(B0)*math.cos(L0), math.cos(B0)*math.sin(L0), math.sin(B0)])
EL = np.array([-math.sin(L0), math.cos(L0), 0.0]); EB = np.cross(C, EL)

def plan(u):                                   # directions -> (xi, eta) en degrés (xi vers +l, eta vers +b)
    z = u @ C
    return np.degrees(u @ EL/z), np.degrees(u @ EB/z)

def etoiles_catalogue(chemin, demi=3.0):
    c = apercu.lire(chemin); v3 = c['v3']; rec = v3['rec']; recu = v3['recu']
    Cf = rec[:, :3].astype(np.float64); R = rec[:, 3].astype(np.float64)*1.7320508
    d = np.linalg.norm(Cf, axis=1); z = Cf @ C; perp = np.sqrt(np.maximum(d*d - z*z, 0))
    ok = ((z + R > 0) & (perp - R < math.tan(math.radians(demi))*(np.maximum(z, 0) + R))) | (d < R)
    idx = np.where(ok)[0]
    nb = recu[idx, 5].astype(np.int64); deb = recu[idx, 4].astype(np.int64)
    et = apercu.decoder_v3(v3, np.concatenate([np.arange(a, a + n) for a, n in zip(deb, nb) if n > 0]), np.repeat(idx, nb))
    p = et['p'].astype(np.float64); k = et['k']
    dist = np.linalg.norm(p, axis=1); u = p/np.maximum(dist[:, None], 1e-9)
    xi, eta = plan(u)
    m = (k & 0xFFFF)/1000.0 - 20 + 5*np.log10(np.maximum(dist, 1e-3)/10)
    garde = (u @ C > math.cos(math.radians(demi*1.5))) & ((k >> 31) == 0) & (np.abs(xi) < demi) & (np.abs(eta) < demi)
    o = np.argsort(m[garde])
    return np.stack([xi[garde][o], eta[garde][o], m[garde][o]], 1)

def lumiere(img8):                             # sRGB (0-255) -> lumière linéaire (float32)
    x = img8.astype(np.float32)/255.0
    return np.where(x <= 0.04045, x/12.92, ((x + 0.055)/1.055)**2.4).astype(np.float32)

def pics(lin, valide):                         # étoiles ponctuelles : pics au-dessus du fond local
    Y = lin @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    fond = cv2.blur(cv2.medianBlur((np.clip(Y, 0, 1)*65535).astype(np.uint16), 5).astype(np.float32)/65535, (9, 9))
    det = Y - fond
    pic = (det == cv2.dilate(det, np.ones((5, 5), np.uint8))) & (det > 0.01) & (valide > 0)
    ys, xs = np.nonzero(pic)
    flux = cv2.filter2D(np.maximum(det, 0), -1, np.ones((5, 5), np.float32))[ys, xs]
    pad = np.pad(np.maximum(det, 0), 1); w = np.zeros(len(xs)); sx = np.zeros(len(xs)); sy = np.zeros(len(xs))
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            v = pad[ys + 1 + dy, xs + 1 + dx]; w += v; sx += v*dx; sy += v*dy
    o = np.argsort(-flux)
    return np.stack([xs + sx/np.maximum(w, 1e-9), ys + sy/np.maximum(w, 1e-9)], 1)[o], det

def recaler(G, I, vote):
    if vote:                                   # recherche complète (une minute environ, deux cœurs)
        dos = os.path.dirname(os.path.abspath(__file__)); exe = os.path.join(tempfile.gettempdir(), 'recaler_vote')
        subprocess.run(['cc', '-O3', '-fopenmp', '-o', exe, os.path.join(dos, 'recaler_vote.c'), '-lm'], check=True)
        g = os.path.join(tempfile.gettempdir(), 'g.bin'); i = os.path.join(tempfile.gettempdir(), 'i.bin')
        G[:150, :2].astype(np.float64).tofile(g); I[:1000].astype(np.float64).tofile(i)
        r = subprocess.run([exe, g, '150', i, '1000', '550', '950', '0.006', '0.5', '8', '300', '1700', '900', '2300'],
                           capture_output=True, text=True, check=True).stdout.splitlines()[0].split()
        th, s, x0, y0 = math.radians(float(r[3])), float(r[5]), float(r[10].strip('(,')), float(r[11].strip(')'))
        print('vote :', ' '.join(r))
    else:                                      # résultat du vote sur l'image de décembre 2026 (2 329 x 2 576)
        th, s, x0, y0 = math.radians(359.5), 782.79, 920.0, 1608.0
    A = s*np.array([[math.cos(th), -math.sin(th)], [math.sin(th), math.cos(th)]]); t = np.array([x0, y0])
    for nimg, rayon, nG in ((5000, 12, 400), (20000, 4, 2000), (40000, 2.5, 6000), (40000, 2.0, 12000)):
        arbre = cKDTree(I[:nimg])
        d, j = arbre.query(G[:nG, :2] @ A.T + t, distance_upper_bound=rayon)
        ok = np.isfinite(d)
        X = np.c_[G[:nG][ok, :2], np.ones(ok.sum())]; Y = I[j[ok]]
        for _ in range(4):
            M, *_ = np.linalg.lstsq(X, Y, rcond=None)
            r = np.linalg.norm(X @ M - Y, axis=1); garde = r < max(3*np.median(r), 0.8)
            X, Y = X[garde], Y[garde]
        A, t = M[:2].T, M[2]
    r = np.linalg.norm(X @ M - Y, axis=1)
    Q = np.c_[X[:, :2], np.ones(len(X)), X[:, 0]**2, X[:, 0]*X[:, 1], X[:, 1]**2]
    Mq, *_ = np.linalg.lstsq(Q, Y, rcond=None)
    print(f'recalage : {len(X)} étoiles, écart RMS {np.sqrt(np.mean(r*r)):.2f} px ; échelle {np.linalg.norm(A[:, 0]):.2f} px/degré')
    return A, t, Mq

def effacer(img8, P, valide):
    # P : positions (px) des étoiles du catalogue dans l'image. Rayon de chaque étoile mesuré sur son profil.
    # Bouchage en valeurs sRGB (l'inpaint d'OpenCV 5 sur des flottants donne n'importe quoi ; en 8 bits, il est juste).
    H, W = img8.shape[:2]
    # éclat au-dessus d'un fond large (médiane 41 x 41) : le halo des grosses étoiles reste visible
    Y = lumiere(img8) @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    det = Y - cv2.medianBlur(np.clip(np.round(Y*255), 0, 255).astype(np.uint8), 41).astype(np.float32)/255
    ang = np.linspace(0, 2*math.pi, 8, endpoint=False)
    rr = np.arange(0, 16, dtype=np.float32)
    xs = (P[:, 0, None, None] + rr[None, :, None]*np.cos(ang)[None, None, :]).astype(np.float32)
    ys = (P[:, 1, None, None] + rr[None, :, None]*np.sin(ang)[None, None, :]).astype(np.float32)
    prof = np.empty((len(P), len(rr)), np.float32)
    for i0 in range(0, len(P), 1024):                      # échantillons bilinéaires (remap par paquets)
        sx = xs[i0:i0 + 1024].reshape(-1, 8); sy = ys[i0:i0 + 1024].reshape(-1, 8)
        v = cv2.remap(det, sx, sy, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REFLECT)
        prof[i0:i0 + 1024] = v.reshape(-1, len(rr), 8).min(axis=2)   # minimum : un voisin ne gêne qu'une direction
    p0 = np.maximum(det[np.clip(np.round(P[:, 1]).astype(int), 0, H - 1), np.clip(np.round(P[:, 0]).astype(int), 0, W - 1)],
                    prof[:, 0])
    bas = prof < np.maximum(0.06*p0, 0.012)[:, None]
    r_et = np.where(bas.any(axis=1), bas.argmax(axis=1), len(rr)).astype(np.float32)
    vis = p0 > 0.006                                        # étoiles invisibles dans l'infrarouge : rien à effacer
    # rayon : là où le profil (le plus bas des 8 directions : un voisin n'en gêne qu'une) retombe à 6 % du pic
    rayon = np.clip(1.5 + 1.15*r_et, 1.8, 15.0)
    masque = np.zeros((H, W), np.uint8)
    for (x, y), r in zip(P[vis], rayon[vis]):
        cv2.circle(masque, (int(round(x*16)), int(round(y*16))), int(round(r*16)), 255, -1, cv2.LINE_8, 4)
    print(f'effacées : {vis.sum()} étoiles du catalogue sur {len(P)} ({(masque > 0).mean()*100:.2f} % de l\'image)')
    # bouchage en douceur (valeurs sRGB, 8 bits)
    doux = cv2.inpaint(np.ascontiguousarray(img8), masque, 4, cv2.INPAINT_TELEA).astype(np.float32)
    # grain recopié d'un voisin sans étoile (décalages fixes, le premier libre l'emporte), comme le correcteur
    src8 = img8.astype(np.float32)
    grain = src8 - cv2.GaussianBlur(src8, (0, 0), 1.2)
    lin = src8
    libre = cv2.dilate(masque, np.ones((3, 3), np.uint8)) == 0
    pris = np.zeros((H, W), bool); g = np.zeros_like(lin)
    for dx, dy in ((23, 11), (-19, 17), (13, -25), (-27, -9), (31, 29), (-11, -33), (37, -5), (-35, 21)):
        M = np.float32([[1, 0, dx], [0, 1, dy]])
        src = cv2.warpAffine(grain, M, (W, H), flags=cv2.INTER_NEAREST, borderMode=cv2.BORDER_REFLECT)
        ok = cv2.warpAffine((libre & (valide > 0)).astype(np.uint8), M, (W, H), flags=cv2.INTER_NEAREST,
                            borderMode=cv2.BORDER_CONSTANT, borderValue=0) > 0
        z = (masque > 0) & ~pris & ok
        g[z] = src[z]; pris |= z
    a = cv2.GaussianBlur(masque.astype(np.float32)/255, (0, 0), 0.7)[..., None]   # bord doux
    propre8 = np.clip(src8*(1 - a) + (doux + g)*a, 0, 255)
    return lumiere(propre8), masque

def main():
    if len(sys.argv) < 4: print(__doc__ if __doc__ else 'usage'); sys.exit(1)
    img8 = cv2.imread(sys.argv[1], cv2.IMREAD_COLOR)[:, :, ::-1]
    H, W = img8.shape[:2]
    lin = lumiere(img8)
    valide = cv2.erode((img8.max(axis=2) > 5).astype(np.uint8), np.ones((15, 15), np.uint8))
    I, _ = pics(lin, valide)
    G = etoiles_catalogue(sys.argv[2])
    A, t, Mq = recaler(G, I, '--vote' in sys.argv)
    # étoiles du catalogue dans l'image (transformation quadratique : la plus juste)
    Q = np.c_[G[:, :2], np.ones(len(G)), G[:, 0]**2, G[:, 0]*G[:, 1], G[:, 1]**2]
    P = Q @ Mq
    dedans = (P[:, 0] > -20) & (P[:, 0] < W + 20) & (P[:, 1] > -20) & (P[:, 1] < H + 20)
    propre, masque = effacer(img8, P[dedans], valide)
    # détail fin : lumière / lumière adoucie (échelle de la carte du ciel : 0,09° = 70 pixels ici)
    Y = np.maximum(propre @ np.array([0.2126, 0.7152, 0.0722], np.float32), 1e-5)
    lisse = np.maximum(cv2.GaussianBlur(Y, (0, 0), 35), 1e-5)
    D = Y/lisse
    # fondu vers 1 (aucun effet) avant les bords de la mosaïque, sur 600 pixels
    dist = cv2.distanceTransform(cv2.erode(valide, np.ones((9, 9), np.uint8)), cv2.DIST_L2, 5)
    x = np.clip(dist/600, 0, 1); w = x*x*(3 - 2*x)
    D = np.clip(1 + w*(D - 1), 0, 255/64)
    print('détail : moyenne', round(float(D[w > 0.99].mean()), 3), ' écart type', round(float(D[w > 0.99].std()), 3),
          ' 1 % / 99 % :', np.percentile(D[w > 0.99], [1, 99]).round(2), ' écrêtés', f'{(D >= 255/64).mean()*100:.2f} %')
    # 2 048 pixels de large, gris 8 bits, linéaire (64 = aucun effet)
    W2 = 2048; H2 = int(round(H*W2/W))
    l2 = cv2.resize(D, (W2, H2), interpolation=cv2.INTER_AREA)
    g8 = np.clip(np.round(64*l2), 0, 255).astype(np.uint8)
    os.makedirs(sys.argv[3], exist_ok=True)
    # trois canaux égaux (sans profil de couleur) : macOS le lit tel quel, sans conversion « gris -> sRGB »
    cv2.imwrite(os.path.join(sys.argv[3], 'centre_galactique.jpg'), np.dstack([g8, g8, g8]),
                [cv2.IMWRITE_JPEG_QUALITY, 93, cv2.IMWRITE_JPEG_SAMPLING_FACTOR, cv2.IMWRITE_JPEG_SAMPLING_FACTOR_444])
    # projection : pixel (x, y) de l'image d'origine = A (xi, eta) + t ; texture : (x + 0,5) / W, (y + 0,5) / H
    K = 180/math.pi
    h1 = (K*(A[0, 0]*EL + A[0, 1]*EB) + (t[0] + 0.5)*C)/W
    h2 = (K*(A[1, 0]*EL + A[1, 1]*EB) + (t[1] + 0.5)*C)/H
    texel = math.radians(1/np.linalg.norm(A[:, 0]))*W/W2
    with open(os.path.join(sys.argv[3], 'centre_galactique.txt'), 'w') as f:
        f.write('# GaiaVoyage — centre galactique : image du Nancy Grace Roman Space Telescope (NASA, STScI, Caltech/IPAC),\n'
                '# 7 décembre 2026 ; seul son détail fin est gardé (voir Outils/preparer_centre_galactique.py).\n'
                '# Texture : u = (h1 · q) / (c · q), v = (h2 · q) / (c · q), q = direction (repère galactique, vue du\n'
                '# Soleil) ; valeur = 64 × détail (64 : aucun effet). texel : angle d\'un pixel de la texture (radians).\n')
        f.write('h1 = %.9g %.9g %.9g\n' % tuple(h1))
        f.write('h2 = %.9g %.9g %.9g\n' % tuple(h2))
        f.write('c = %.9g %.9g %.9g\n' % tuple(C))
        f.write('texel = %.9g\n' % texel)
    # contrôles visuels (hors du programme)
    cv2.imwrite(os.path.join(sys.argv[3], 'controle_efface.jpg'),
                (np.clip(np.where(propre <= 0.0031308, 12.92*propre, 1.055*np.power(np.maximum(propre, 0), 1/2.4) - 0.055), 0, 1)*255
                 ).astype(np.uint8)[:, :, ::-1], [cv2.IMWRITE_JPEG_QUALITY, 92])
    cv2.imwrite(os.path.join(sys.argv[3], 'controle_masque.png'), masque)
    print('ok :', W2, 'x', H2, ' texel', f'{math.degrees(texel)*3600:.2f}″')

if __name__ == '__main__':
    main()
