# GaiaVoyage r36 — le gaz des nébuleuses pour Mac, Windows et Linux : Donnees/nebules.bin (manuel § 13).
#   python3 Outils/monde/gaz.py Donnees/nebuleuses.bin Donnees/ciel.bin Donnees/crabe_hst.jpg Donnees/nebules.bin [mot : ces nébuleuses-là seulement, essai]
#   python3 Outils/monde/gaz.py amas Donnees/ciel.bin Donnees/nebules.bin     r40 : refait seulement les voiles des amas ouverts ; le reste du fichier n'est pas touché
# Chaque photo est résumée en taches allongées, placées dans l'espace (ajuster_gaz.c). Chaque tache prend une des quatre matières (FAMILLES), choisie
# zone par zone d'après la photo (le détail, et s'il file dans une direction), corrigée par ce qu'on sait de chaque nébuleuse (table NEB) ; elle est
# couchée le long des filaments. r36 (Alex) : la photo est d'abord séparée en deux, L = E x T : E, le gaz lumineux sans ses creux étroits ; T, ce que
# laisse passer la poussière posée devant. De face on retrouve la photo ; de côté, les nuages sombres glissent devant le gaz.
# Fichier, petit-boutiste : « GVGZ », version 3, nombre, taches en tout, place et taille du JPEG, 8 octets nuls ; par nébuleuse, 80 octets : nom (48),
# centre (3 flottants), R, C, première tache, nombre, flou (0 à 1) ; taches de 16 octets, de la plus importante à la moins importante : x y z (s16,
# 32 767 = R), rayon (u16, 65 535 = R), racines du rouge, du vert, du bleu (255 = lumière C ; trois zéros : poussière), opacité (poussière : épaisseur,
# 255 = 6), direction du fil (3 s8), matière + 4 x allongement (k de 0 à 63 : 12^(k/63)) ; un JPEG de 16 textures de 256 x 256 (racine de la lumière).
import sys, os, struct, ctypes, subprocess, tempfile
import numpy as np, cv2
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [ICI, os.path.dirname(ICI)]
import apercu, nebules
GAMMA = .97**6                                      # luminosité ordinaire de l'application : niveau 6
TEX = 4.                                            # lumière d'un texel blanc (GAZ_TEX dans PC/gv.h, Gaz.blanc dans Gaz.swift)
EPAIS = 6.                                          # poussière : épaisseur optique de l'octet 255 (PC/gaz.c, Gaz.swift)
FAMILLES = ('floue', 'bouclée', 'droite', 'fils')   # une rangée de textures chacune
# penchant pour : flou, bouclé, droit, fils fins | taches, dont grandes et floues | côté de la photo réduite | taille | étirement par matière | poussière | flou
D = dict(n=520, voile=120, G=320, t=1., al=(.7, .5, 2., 4.), p=.0, flou=0.)
NEB = {
    "Nébuleuse d'Orion (M42)": dict(D, w=(1., .35, 1.8, .5), p=.7), 'Nébuleuse de la Lagune (M8)': dict(D, w=(.9, .9, .9, .3), p=.9),
    'Nébuleuse Trifide (M20)': dict(D, w=(1.4, .5, .5, .1), p=1.), "Nébuleuse de l'Aigle (M16)": dict(D, w=(1., .7, 1., .4), p=.9),
    'Nébuleuse Oméga (M17)': dict(D, w=(.8, .3, 1.6, .5), p=.8), 'Nébuleuse de la Rosette': dict(D, w=(1., 1.1, .6, .2), p=.55),
    'Nébuleuse de la Carène': dict(D, w=(.7, .8, 1., .5), p=.8), "Nébuleuse de l'Amérique du Nord": dict(D, n=640, w=(.7, 1.6, 0, 0), p=.6),
    'Nébuleuse de la Californie': dict(D, w=(.6, .3, 1.8, .6), p=.5), "Nébuleuse de l'Hélice": dict(D, n=640, w=(1., .5, 1.15, .2)),
    "Nébuleuse de l'Haltère (M27)": dict(D, n=640, w=(1.4, .3, .9, .4)), "Nébuleuse de l'Anneau (M57)": dict(D, n=640, w=(1.8, 0, .7, .2)),
    'Nébuleuse du Hibou (M97)': dict(D, n=640, w=(2., .2, .1, 0)), 'Nuage de Rho Ophiuchi': dict(D, w=(1.6, .5, .5, .1), p=.8),
    'Tête de Cheval (B33)': dict(D, n=600, w=(1.1, .1, 1.5, .5), p=1.),
    'Dentelles du Cygne': dict(D, G=448, flou=.4),
    'Nébuleuse du Crabe (M1)': dict(D, G=448)}
SOIE = ("Nébuleuse d'Orion (M42)", 'Nébuleuse Oméga (M17)', 'Nébuleuse de la Californie', 'Tête de Cheval (B33)')     # voiles soyeux : couchés aussi le long des grandes formes
RAYONS = ("Nébuleuse de l'Hélice",)                 # fils en rayons autour du centre, comme ses « nœuds cométaires »

# ---------------------------------------------------------------- les textures
def h32(x): x = x.astype(np.uint32); x ^= x >> 16; x *= np.uint32(0x7feb352d); x ^= x >> 15; x *= np.uint32(0x846ca68b); return x ^ x >> 16
def bruit(x, y, g):                                 # comme v3_bruit (visuel3d.inc de GaiaBench)
    i, j = np.floor(x), np.floor(y); fx, fy = x - i, y - j; fx, fy = fx*fx*(3 - 2*fx), fy*fy*(3 - 2*fy); i, j = i.astype(np.int64), j.astype(np.int64)
    c = [(h32((((i + a)*7919) & 0xffffffff) ^ h32((j + b + g) & 0xffffffff).astype(np.int64)) >> 16)/65536. for b in (0, 1) for a in (0, 1)]
    return (c[0] + (c[1] - c[0])*fx)*(1 - fy) + (c[2] + (c[3] - c[2])*fx)*fy
def octaves(u, v, g, p, n, crete=False, k=.62):      # somme de bruits ; crete : des filaments, sinon des masses (0 à 1)
    s, a, t = 0, 1., 0
    for i in range(n): b = bruit(u*p, v*p, g + 20 + i); s = s + a*(np.maximum(1 - 1.7*np.abs(2*b - 1), 0)**2 if crete else b); t += a; a *= k; p *= 2.03
    return s/t
def textures(C=256):
    t = (np.arange(C) + .5)*2/C - 1; x, y = np.meshgrid(t*1.02, t*1.02); L = []; d = np.maximum(1 - x*x - y*y, 0); w = d**4
    for q in range(16):
        g, f = 100*(q + 1), q >> 2; tordu = (.6, 1., .75, .3)[f]
        u = x + tordu*(bruit(x*1.5, y*1.5, g) - .5); v = y + tordu*(bruit(x*1.5, y*1.5, g + 7) - .5)
        if f == 0: b = np.maximum(1 - 1.1*(u*u + v*v), 0); o = d*b**2*(.35 + 1.3*octaves(u, v, g, 1.3, 4))                       # une masse douce
        elif f == 1:                                                                                                         # des boucles, bord déchiqueté
            u = u + .4*(bruit(x*3.7, y*3.7, g + 3) - .5); v = v + .4*(bruit(x*3.7, y*3.7, g + 5) - .5); b = np.maximum(1 - 1.05*(u*u + v*v), 0)
            r = np.clip((b*1.15 + 1.9*octaves(u, v, g, 1.9, 7) - 1.15)/.75, 0, 1); o = d*b**1.5*r*r*(3 - 2*r)*(.38 + 2.6*octaves(u, v, g, 1.9, 7, True))**2
        else:                                                                                                                # le long de x : mèches (2), fils (3)
            e = (.4, .26)[f - 2]; b = np.maximum(1 - u*u*1.05 - (v*(1.05, 1.4)[f - 2])**2, 0); m = octaves(u*e, v*1.4, g, 2., 5, k=.6); c = octaves(u*e*.8, v*1.5, g + 50, (1.9, 2.4)[f - 2], (5, 5)[f - 2], True, .56)
            r = np.clip((b + 1.5*m - .85)/1.1, 0, 1); o = d*b**(1.6, 1.3)[f - 2]*r*r*(3 - 2*r)*((.55 + 1.35*c)**2 if f == 2 else (.25 + 2.1*c)**2)
        o = o*w.sum()/o.sum(); L.append(np.sqrt(np.clip(o/TEX, 0, 1)))
    return (np.concatenate([np.concatenate(L[4*i:4*i + 4], 1) for i in range(4)])*255 + .5).astype(np.uint8)

# ---------------------------------------------------------------- la photo : lumière, poussière, sens des fils
_so = tempfile.mkdtemp() + '/ajuster_gaz.so'; subprocess.check_call(['gcc', '-O3', '-march=native', '-ffast-math', '-w', '-shared', '-fPIC', ICI + '/ajuster_gaz.c', '-o', _so, '-lm'])
C = ctypes.CDLL(_so); C.ajuster.restype = ctypes.c_float; ptr = lambda a: a.ctypes.data_as(ctypes.c_void_p); f32 = lambda a: np.asarray(a, np.float32).copy(order='C')
LUM = np.float32([.2126, .7152, .0722]); flou = lambda a, s: cv2.GaussianBlur(a, (0, 0), s)
lineaire = lambda c: np.where(c <= .04045, c/12.92, ((c + .055)/1.055)**2.4)
def lumiere(T): U = -np.log(1 - lineaire(np.clip(T, 0, .95))); return f32(U*(np.maximum(U @ LUM, 1e-5)**(1/GAMMA - 1))[..., None])      # ton sRGB -> lumière : la courbe de l'application, à l'envers
class Photo:                                        # la partie utile d'une photo en tons d'écran, réduite à G x G, et ses pixels en parsecs (X est, Y nord)
    def __init__(p, T, bmin, bmax, G):
        m = T.max(-1); j, i = np.where(cv2.blur(m, (9, 9)) > .06); L = max(np.ptp(i), np.ptp(j))/2 + 12; ci, cj = (i.min() + i.max())/2, (j.min() + j.max())/2; f = max(1, int(2*L/G)) | 1; h, l = m.shape
        p.V = cv2.warpAffine(cv2.blur(T, (f, f)), np.float32([[G/(2*L), 0, G/2 - ci*G/(2*L)], [0, G/(2*L), G/2 - cj*G/(2*L)]]), (G, G), flags=cv2.INTER_LINEAR); w = np.subtract(bmax, bmin)[:2]/(l, h)
        p.G, p.kx, p.ky = G, 2*L/G*w[0], 2*L/G*w[1]; p.x0, p.y0 = bmin[0] + (ci - L)*w[0], bmin[1] + (cj - L)*w[1]; p.U = lumiere(p.V); p.aire = (p.V.max(-1) > .12).sum()
    def pc(p, x, y): return p.x0 + x*p.kx, p.y0 + y*p.ky
    def grille(p): return p.pc(*np.meshgrid(np.arange(p.G) + .5, np.arange(p.G) + .5))
def tenseur(l, s, S): a = flou(l, s); x, y = cv2.Sobel(a, cv2.CV_32F, 1, 0), cv2.Sobel(a, cv2.CV_32F, 0, 1); return np.stack([flou(x*x, S), flou(y*y, S), flou(x*y, S)])
def fil(J):                                         # tenseur de structure : la direction des filaments (cosinus, sinus) et leur netteté (0 à 1)
    xx, yy, xy = J; t = .5*np.arctan2(2*xy, xx - yy) + np.pi/2; r = np.sqrt((xx - yy)**2 + 4*xy*xy)/(xx + yy + 1e-7); return np.stack([np.cos(t), np.sin(t), np.clip(r*1.25 - .1, 0, 1)], -1).astype(np.float32)
def aspect(U, soie):                                # U : la lumière ; rend la carte des fils et celle du détail (0 : flou, 1 : fouillé)
    l = np.sqrt(U @ LUM + .002); k = len(U)/256; m = flou(l, 7*k); h = l - flou(l, 3.5*k); d = np.sqrt(flou(h*h, 5*k))/(m + .03)
    d = np.clip(d/.16, 0, 1)
    f = fil(tenseur(h, 1.2*k, 6*k) + soie*tenseur(l, 3*k, 9*k)); f[..., 2] *= np.maximum(d*d*(3 - 2*d), .8*soie); return f, d       # sur le détail seul : le bord d'un halo rond n'est pas un filament
def separer(U, k, s=.055, seuil=.16):               # la poussière : épaisseur t telle que U = E exp(-t) ; E comble les creux plus étroits que 2 s (fermeture), en racine : l'œil
    G = len(U); q = np.sqrt(U @ LUM + 1e-4); c = int(s*G) | 1; e = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2*c + 1, 2*c + 1)); E = np.maximum(flou(cv2.erode(cv2.dilate(flou(q, 1.2), e), e), .35*c), q)
    la = np.clip(E*E/np.quantile(E*E, .97)/.25 - .3, 0, 1); return f32(np.clip(flou(2*np.log(E/q), .9) - seuil, 0, 2.)*la*k)       # là où il n'y a pas de gaz, rien à dire

# ---------------------------------------------------------------- d'une image aux taches. Une couche : dict(p (n, 3) en pc, R, c (n, 3), a, D, F, al)
def ajuster(U, fin, x, y, s, smin, force, flouH, tours=500, smax=1.9):
    G = len(U); m = U.max(-1); i, j = np.clip(y, 0, G - 1).astype(int), np.clip(x, 0, G - 1).astype(int); n = len(x); H, O, U = f32(flou(U, flouH)), f32(fin), f32(U)
    P = f32(np.stack([x, y, np.log(s), np.log(np.expm1(np.maximum(m[i, j]*.2, .003))), np.log(smin), force], 1)); Q = np.zeros((n, 3), np.float32)
    e = C.ajuster(ptr(U), ptr(H), ptr(O), G, n, ptr(P), ptr(Q), tours, ctypes.c_float(np.log(smax)), ctypes.c_float(.002)); return P, Q, e
def matieres(w, c, d, g):                           # c : netteté du fil, d : détail
    s = np.stack([w[0]*(1.25 - d), w[1]*(1.1 - c)*(.35 + d), w[2]*(.2 + c)*(.35 + d), w[3]*(.1 + c)*(.2 + d)], 1); return np.argmax(np.log(s + 1e-6) + .22*g.gumbel(size=s.shape), 1)
def espace(n, X, Y, z, u, dz):                      # du ciel (est, nord, fond, en pc) à l'espace ; u : direction du fil sur le ciel, dz : sa pente
    return X[:, None]*n['est'] + Y[:, None]*n['nord'] + z[:, None]*n['visee'], u[:, :1]*n['est'] + u[:, 1:]*n['nord'] + np.clip(dz, -1.5, 1.5)[:, None]*n['visee']
def profondeur(n, b, x, y, g, dx, dy):              # nebules.profondeur, en x, y et un peu plus loin sur le fil : z, et sa pente
    e = g.bit_generator.state; z = nebules.profondeur(n, b, x, y, g); g.bit_generator.state = e; return z, nebules.profondeur(n, b, x + dx, y + dy, g) - z
def gaz(n, b, q, r, g, U, fin=None):                # le gaz lumineux : r = NEB[nom]
    G, N = q.G, r['n']; f, detail = aspect(U, float(n['nom'] in SOIE)); fin = f if fin is None else fin(f, detail)
    if n['nom'] in RAYONS: a, o = np.meshgrid(np.arange(G) - G/2, np.arange(G) - G/2); h = np.hypot(a, o) + 1e-3; fin = f32(np.stack([a/h, o/h, np.clip(h/(.2*G), 0, .45)], -1)); detail = np.maximum(detail, .6)
    m = U.max(-1); p = m.ravel()**.6*(1 + detail.ravel()) + 1e-6*m.max(); i = g.choice(G*G, N, p=p/p.sum()); x, y = i % G, i // G; F = matieres(r['w'], fin[y, x, 2], detail[y, x], g); V = r['voile']; F[:V] = 0
    s0 = np.sqrt(q.aire/np.pi); smin = np.clip(.062*s0, .009*G, .027*G)*r['t']*np.exp(g.uniform(-.35, .45, N))*np.choose(F, (1.35, 1., 1.45, .8)); smin[:V] = np.clip(.10*s0, .013*G, .045*G)*g.uniform(1, 1.5, V)*max(r['t'], 1)
    P, Q, e = ajuster(U, fin, x + g.random(N), y + g.random(N), smin*1.15, smin, np.choose(F, r['al']), 2.5*r['t']); X, Y = q.pc(P[:, 0], P[:, 1]); R = np.exp(P[:, 2])*abs(q.kx)/nebules.SIGMA; u = Q[:, :2]*np.sign((q.kx, q.ky)); h = .3*R
    z, dz = profondeur(n, b, X, Y, g, u[:, 0]*h, u[:, 1]*h); p, L = espace(n, X, Y, z, u, dz/h); c = P[:, 3:].astype(float); return dict(p=p, R=R, c=c, a=.75*(1 - np.exp(-2.2*c.max(1))), D=L, F=F, al=Q[:, 2]), e
def devant(n, b, x, y, g):                          # z de la face du gaz tournée vers la Terre, un peu en avant
    if n['type'] == 0: z = nebules.profondeur(n, b, x, y, g)
    else: z = np.min([nebules.profondeur(n, b, x, y, g) for _ in range(4)], 0)
    e = np.ptp([n['bmin'][0], n['bmax'][0]]); return z - e*(.02 + .02*np.abs(g.standard_normal(len(x))))
def poussiere(n, b, q, t, N, g, taille=1.):         # les nuages sombres de la photo : la même descente, sur l'épaisseur
    G = q.G; p = t.ravel()**.8 + 1e-9; i = g.choice(G*G, N, p=p/p.sum()); x, y = i % G, i // G; f = fil(tenseur(t, 1.5, 5)); F = np.where(f[y, x, 2] > .55, 2, np.where(g.random(N) < .45, 1, 0))
    smin = .0075*G*taille*np.exp(g.uniform(-.2, .7, N)); P, Q, e = ajuster(np.repeat(t[..., None], 3, 2), f, x + g.random(N), y + g.random(N), smin*1.3, smin, np.choose(F, (.8, .5, 2.5, 3.)), 1., smax=3.)
    k = t[np.clip(P[:, 1], 0, G - 1).astype(int), np.clip(P[:, 0], 0, G - 1).astype(int)] > .05; P, Q, F = P[k], Q[k], F[k]; X, Y = q.pc(P[:, 0], P[:, 1]); u = Q[:, :2]*np.sign((q.kx, q.ky)); z = devant(n, b, X, Y, g); p, L = espace(n, X, Y, z, u, 0*X); return sombre(p, np.exp(P[:, 2])*abs(q.kx), P[:, 3], L, F, Q[:, 2])
def sombre(p, s, T, L, F, al):                       # poussière : écart type s (pc), épaisseur T au centre ; le voile d'une texture suit la racine de sa lumière : plus large qu'elle, 1/2 au centre
    return dict(p=np.asarray(p), R=np.asarray(s)/.47, c=np.zeros((len(p), 3)), a=np.clip(2*np.asarray(T)/EPAIS, 0, 1), D=np.asarray(L), F=np.asarray(F), al=np.asarray(al)*np.ones(len(p)))
def ensemble(*l): return {k: np.concatenate([np.asarray(x[k]) for x in l]) for k in l[0]}
def propre(T):                                      # sans les restes d'étoiles : des points blancs, bien plus clairs que ce qui les entoure
    a = (T*255).astype(np.uint8); m = cv2.medianBlur(a, 23); e = (a.min(-1).astype(int) - m.min(-1) > 38).astype(np.uint8); e = cv2.dilate(e, np.ones((5, 5), np.uint8)) > 0; T = T.copy(); T[e] = m[e]/np.float32(255); return T
def une(n, b, g, hst):
    r = NEB[n['nom']]; T, bmin, bmax = nebules.tons(n['mips'][0]), n['bmin'], n['bmax']
    if n['nom'] == 'Tête de Cheval (B33)': return tete(n, b, g, r, T)
    if n['nom'] == 'Dentelles du Cygne': return dentelles(n, g, r, T)
    if 'Crabe' in n['nom']: return crabe(n, g, r, hst)
    q = Photo(propre(T), bmin, bmax, r['G']); l = []; t = separer(q.U, r['p']) if r['p'] else None; U = q.U if t is None else f32(q.U*np.exp(t)[..., None])
    c, e = gaz(n, b, q, r, g, U); l = [c]
    if t is not None: l.append(poussiere(n, b, q, t, int(np.clip(60 + 3.5*np.sqrt((t > .1).sum()), 80, 240)), g))
    return n['nom'], n['centre'], ensemble(*l), e, r['flou']

# ---------------------------------------------------------------- celles qu'on connaît mieux que leur photo
GAL = np.array([[-.0548755604, -.8734370902, -.4838350155], [.4941094279, -.4448296300, .7469822445], [-.8676661490, -.1980763734, .4559837762]])      # équatorial J2000 -> galactique
def vers(ad, dec): a, d = np.radians(ad), np.radians(dec); return GAL @ [np.cos(d)*np.cos(a), np.cos(d)*np.sin(a), np.sin(d)]
def hubble(n, fichier):                             # le Crabe en couleurs : mosaïque de Hubble heic0515a (NASA, ESA, A. Loll et J. Hester), nord en haut, est à gauche, 6,41 minutes de large, sans ses étoiles
    a = cv2.imread(fichier); h, l = a.shape[:2]; y, x = np.ogrid[:h, :l]; s = cv2.morphologyEx(a, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8)); e = (a.max(-1).astype(int) - s.max(-1) > 70) & (a.min(-1) > 110) | (a.min(-1) > cv2.medianBlur(a, 25).min(-1) + 50.) & (np.hypot(x/l - .5, y/h - .5) > .28); e = cv2.dilate(e.astype(np.uint8), np.ones((7, 7), np.uint8)); a = cv2.inpaint(a, e, 3, cv2.INPAINT_TELEA)
    d = np.linalg.norm(n['centre']); o = vers(83.63542, 22.01525)*d - n['centre']; k = np.radians(6.41/60)*d; cx, cy = o @ n['est'], o @ n['nord']
    T = a[::-1, ::-1, ::-1].astype(np.float32)/255; T = np.clip(T - .05, 0, 1)**.85*.86; return T, (cx - k/2, cy - k*h/l/2), (cx + k/2, cy + k*h/l/2)
def dorer(U, x, y, u, L, T, tours=14):              # la couleur de gaussiennes déjà placées (écarts types L le long de u, T en travers) : corrigée peu à peu, toujours positive
    G = len(U); c = np.full((len(x), 3), .01); W = []
    for i in range(len(x)):
        h = 3*np.hypot(L[i]*u[i], T[i]*u[i, ::-1]) + 1; a0, a1, b0, b1 = max(int(x[i] - h[0]), 0), min(int(x[i] + h[0]) + 1, G), max(int(y[i] - h[1]), 0), min(int(y[i] + h[1]) + 1, G); X, Y = np.meshgrid(np.arange(a0, a1) + .5 - x[i], np.arange(b0, b1) + .5 - y[i])
        W.append((slice(b0, b1), slice(a0, a1), np.exp(-.5*(((X*u[i, 0] + Y*u[i, 1])/L[i])**2 + ((Y*u[i, 0] - X*u[i, 1])/T[i])**2))))
    for t in range(tours):
        E = np.full(U.shape, 1e-4)
        for i, (b, a, w) in enumerate(W): E[b, a] += w[..., None]*c[i]
        for i, (b, a, w) in enumerate(W): c[i] *= np.clip((w[..., None]*(U[b, a] + 1e-4)).sum((0, 1))/(w[..., None]*E[b, a]).sum((0, 1)), .3, 3)
    return c
def crete(l, f, x, y, d=6):                          # le sommet de la crête la plus proche, en travers du fil
    G = len(l)
    for _ in range(2): v = f[int(y), int(x)]; k = np.linspace(-d, d, 4*d + 1); X, Y = np.clip(x - v[1]*k, 0, G - 1), np.clip(y + v[0]*k, 0, G - 1); k = k[np.argmax(l[Y.astype(int), X.astype(int)] - .004*np.abs(k))]; x, y = np.clip((x - v[1]*k, y + v[0]*k), 0, G - 1.01)
    return x, y
def rubans(n, q, g, U, couches, face, relief=0.):             # r36 : des taches qui se recouvrent le long des crêtes. Une couche : nombre, épaisseur (pixels), allongement, matière, semis, crêtes (ou None), sens des fils, place dans la coquille (0 : son milieu, 1 : sa peau)
    G = q.G; L = []
    for N, t, al, F, p, l, f, peau in couches:
        c = g.choice(G*G, 14*N, p=p.ravel()/p.sum()); P = np.zeros((0, 8))
        for x, y in zip(c % G + g.random(len(c)), c // G + g.random(len(c))):
            x, y = min(x, G - 1.01), min(y, G - 1.01); x, y = (x, y) if l is None else crete(l, f, x, y); v = f[int(y), int(x)]; A = 1 + (al - 1)*np.clip(v[2]*1.6, .5, 1); s = t*np.exp(g.uniform(-.2, .25)); d = P[:, :2] - (x, y); w = P[:, 2:4]
            if not (((d*w).sum(1)/(.95*P[:, 4]))**2 + ((d[:, 0]*w[:, 1] - d[:, 1]*w[:, 0])/(1.15*P[:, 5]))**2 < 1).any(): P = np.concatenate([P, [[x, y, v[0], v[1], s*A, s, F, peau if peau > .5 else g.uniform(-peau, peau)*2]]])
            if len(P) >= N: break
        L.append(P)
    P = np.concatenate(L); x, y, u, F = P[:, 0], P[:, 1], P[:, 2:4], P[:, 6].astype(int); c = dorer(U, x, y, u, P[:, 4], P[:, 5]); X, Y = q.pc(x, y); u = u*np.sign((q.kx, q.ky)); h = .5*P[:, 4]*abs(q.kx); cx, cy, cz, Q11, Q22, Q33, Q12, Q13, Q23, _ = n['ell']
    k = flou(g.standard_normal((G, G)).astype(np.float32), .035*G); k = P[:, 7]*np.where(face[y.astype(int), x.astype(int)], 1, -1)*(1 - relief*np.clip(.5 + .4*k/k.std(), 0, 1)[y.astype(int), x.astype(int)])      # un ruban reste d'un seul côté de la coquille
    def fond(X, Y): dx, dy = X - cx, Y - cy; B = Q13*dx + Q23*dy; return cz - B/Q33 + k*np.sqrt(np.maximum(B*B - Q33*(Q11*dx*dx + 2*Q12*dx*dy + Q22*dy*dy - 1), 0))/Q33
    z = fond(X, Y); p, D = espace(n, X, Y, z, u, (fond(X + u[:, 0]*h, Y + u[:, 1]*h) - z)/h); return dict(p=p, R=np.sqrt(P[:, 4]*P[:, 5])*abs(q.kx)/nebules.SIGMA, c=c, a=.5*(1 - np.exp(-1.5*c.max(1))), D=D, F=F, al=P[:, 4]/P[:, 5])
colore = lambda U, k: (lambda l: f32(np.maximum(l + k*(U - l), .04*U)))((U @ LUM)[..., None])       # couleurs plus franches, même lumière
cote = lambda g, G, s: flou(g.standard_normal((G, G)).astype(np.float32), s*G) > 0
def crabe(n, g, r, fichier):                        # r36 (Alex : « manque de définition et de couleur ») : une lueur bleue au cœur, dans une cage de fils orange et verts
    q = Photo(*hubble(n, fichier), r['G']); G = q.G; U = colore(q.U, 1.15); l = np.sqrt(U @ LUM); d = np.maximum(l - flou(l, 7), 0); d = d/(l + .25*l.max()); f = fil(tenseur(l, 1.2, 3.)); l1 = flou(l, .8)
    return n['nom'], n['centre'], rubans(n, q, g, U, ((70, 16., 1.3, 0, l, None, f, .3), (400, 4.4, 1.5, 1, l, None, f, .85), (860, 2.2, 1.7, 1, d, l1, f, .95), (300, 1.5, 3.6, 2, d**1.5, l1, f, .95), (260, 1.1, 4., 3, d**1.5, l1, f, .95)), cote(g, G, .05), .45), 0., r['flou']
def dentelles(n, g, r, T):                          # r36 (Alex : « tout décousu ») : de longs rubans flous, sur une lueur continue ; la photo, seuillée, l'avait perdue
    q = Photo(T, n['bmin'], n['bmax'], r['G']); G = q.G; U = colore(.8*flou(q.U, 1.4) + .5*flou(q.U, 6) + .6*flou(q.U, 18), 1.45); l = np.sqrt(U @ LUM); p = np.where(l > .15*np.quantile(l, .99), l, 0)
    cx, cy, cz, Q11, Q22, Q33, Q12, Q13, Q23, _ = n['ell']; X, Y = q.grille(); X, Y = (X - cx)*np.sign(q.kx), (Y - cy)*np.sign(q.ky); h = np.hypot(X, Y) + 1e-6; J = tenseur(l, 2., 12.) + 1.5*tenseur(l, 4., 26.)
    f = fil(J + .35*np.quantile(J[0] + J[1], .97)*np.stack([(X/h)**2, (Y/h)**2, X*Y/h/h]))         # la direction des grandes formes ; à défaut, celle de la coquille
    l = [rubans(n, q, g, U, ((140, 13., 2.5, 0, p, None, f, .92), (400, 3.4, 5.5, 2, p**1.4, l, f, .92), (460, 1.7, 7.5, 2, p**2, l, f, .92)), cote(g, G, .11))]
    # la coquille entière, à peine visible : une brume, et de longs fils qui en font le tour ; ils relient les arcs
    e, v = np.linalg.eigh(np.array([[Q11, Q12, Q13], [Q12, Q22, Q23], [Q13, Q23, Q33]])); ray = 1/np.sqrt(e.max()); unit = lambda w: w/np.linalg.norm(w, axis=-1)[..., None]; teinte = lambda m: np.where(g.random(m)[:, None] < .55, [[1., .2, .15]], [[.16, .5, .68]])
    M = np.stack([n['est'], n['nord'], n['visee']]); pose = lambda w, d, R, c, F, al: dict(p=((w/np.sqrt(e)) @ v.T + (cx, cy, cz)) @ M, R=R, c=c, a=np.full(len(w), .004), D=(d/np.sqrt(e)) @ v.T @ M, F=np.full(len(w), F), al=al)
    m = 28; w = unit(g.standard_normal((m, 3))); brume = pose(w, np.cross(w, g.standard_normal((m, 3))), ray*g.uniform(.5, .8, m), np.exp(g.normal(-5.2, .3, m))[:, None]*teinte(m), 0, g.uniform(1.5, 3, m)); l.append(brume)
    for i in range(24):
        m = int(g.integers(9, 17)); t = (np.arange(m) - m/2)*.11; w = unit(g.standard_normal(3)); d = unit(np.cross(w, g.standard_normal(3))); o = np.cross(w, d); c = np.cos(t)[:, None]*w + np.sin(t)[:, None]*d + (.05*np.sin(t*g.uniform(2, 5) + 6*g.random()) + g.normal(0, .006, m))[:, None]*o; s = g.uniform(.016, .034)
        l.append(pose(unit(c), np.gradient(c, axis=0), ray*s*2.6*g.uniform(.9, 1.1, m), (np.exp(g.normal(-3.75, .45))*np.cos(np.linspace(-1.35, 1.35, m)))[:, None]*teinte(1), 2, np.full(m, .165/s)))
    return n['nom'], n['centre'], ensemble(*l), 0., r['flou']
# Tête de Cheval : repère en minutes d'arc autour de B33, a vers le sud, o vers l'ouest : a à droite et o en haut, comme sur les photos célèbres. Tracés à la main.
CHEVAL = np.array([(-.72, 3.08), (-.29, 2.81), (.23, 2.60), (.76, 2.57), (1.21, 2.45), (1.56, 2.15), (1.75, 1.75), (1.96, 1.33), (2.03, .72), (2.0, .06), (1.88, -.48), (1.75, -1.05), (1.62, -1.7), (1.5, -2.4), (1.5, -3.3), (1.7, -4.4),
    (2.1, -6.4), (2.4, -9), (0, -9.6), (-4, -9.2), (-4.6, -7), (-4.2, -5), (-3.6, -3.4), (-3., -2.3), (-2.3, -1.81), (-1.33, -1.25), (-.84, -.76), (-.61, 0.), (-.55, .6), (-.62, .85), (-.8, .95), (-1.05, .85), (-1.4, .7), (-1.87, .62), (-2.35, .85), (-2.5, 1.3), (-2.25, 1.75), (-1.85, 2.), (-1.4, 2.1), (-1.2, 2.3), (-1.12, 2.5), (-.97, 2.77)])
CRETE = np.array([(-40, 9.5), (-26.4, 7.2), (-19.7, 4.1), (-9.4, 2.4), (-5.3, 1.5), (0, .9), (3.9, 1.3), (13.1, .5), (24.4, -3.1), (34.7, -7.7), (50.1, -15.4), (60.4, -18)])      # où le rideau rouge s'arrête
FLAMME = ((1., 1.7, (-28.4, -9.3, -31, -9.3, -33, -9.1, -34.6, -8.5)), (.55, 1.4, (-34.6, -8.5, -35.5, -7.5)), (.65, 1.2, (-36, -7.7, -37.4, -7.1, -38.6, -5.9, -39.6, -5.4)), (.33, 1.1, (-30.2, -8.2, -30.3, -5.1, -30.8, -2.6, -31.7, -.9)),
    (.33, 1.2, (-30.2, -10.8, -31.7, -12.6, -33.3, -14.1, -34.6, -15.4, -36.6, -16.9, -38.2, -18.6)), (.25, .8, (-35.9, -15.1, -37.6, -13.7, -39, -12.5, -40.2, -13)), (.4, .8, (-29.8, -14.3, -27.9, -15.2, -25.7, -15.9)),
    (.8, .5, (-39.5, -1.5, -39.2, -1.8)), (.35, .9, (-32.4, -1.8, -32.2, -1.9)), (.35, .7, (-36.3, -1.1, -36.2, -1.4)))      # ses branches sombres : largeur, épaisseur, points
def tete(n, b, g, r, T):
    d = np.linalg.norm(n['centre']); k = np.radians(1/60)*d; T = T.copy(); h, l = T.shape[:2]                                       # k : une minute d'arc, en pc
    for x, y, s in ((712, 762, 52), (505, 490, 48), (735, 940, 30)): e = np.zeros((h, l), np.uint8); cv2.circle(e, (x, y), s, 255, -1); T = cv2.inpaint((T*255).astype(np.uint8), e, 9, cv2.INPAINT_TELEA).astype(np.float32)/255      # halos d'Alnitak, de sigma d'Orion : l'application dessine déjà ces étoiles
    q = Photo(T, n['bmin'], n['bmax'], r['G']); c0 = vers(85.24583, -2.45833)*d - n['centre']; X, Y = q.grille(); a, o = -(Y - c0 @ n['nord'])/k, -(X - c0 @ n['est'])/k      # minutes vers le sud, vers l'ouest
    crete = lambda s: np.interp(s, *CRETE.T); pres = lambda A, O, s: np.exp(-((a - A)**2 + (o - O)**2)/2/s**2); fondu = lambda x: np.clip(x, 0, 1)
    U = q.U; lu = U @ LUM; h = o - crete(a); peint = lambda U, m, c, f=1.: U*(1 - m[..., None]) + m[..., None]*(lu*f/(np.float32(c) @ LUM))[..., None]*np.float32(c)
    flamme = fondu((-19 - a)/5)*fondu((9 - o)/5); rouge = fondu((U[..., 0] - 2.2*U[..., 2])/(U[..., 0] + 1e-4)*2.5)*fondu((h + 9)/5)*(1 - flamme); bleu = np.maximum.reduce([pres(-12, -9.5, 5), pres(-9, -29, 4), pres(-57, 1, 4), pres(-58, 12, 4)])
    U = peint(peint(U, flamme, [1, .42, .28], 1.15), rouge, [1, .2, .17]); U = f32(U*(1 - np.maximum(np.minimum(1.6*bleu, 1), .75*pres(-29, 6, 6.5)))[..., None])      # teintes de la photo d'Alex, moins criardes
    voile = np.where(h > 0, np.exp(-(np.maximum(h, 0)/12.5)**2), 0)*fondu((a + 27)/9)*fondu((54 - a)/34); U = f32(np.maximum(U, voile[..., None]*np.float32([.27, .042, .034])))      # le rideau s'étend plus loin que sur la photo
    creux = pres(-.2, -.5, 4.); U = f32(np.maximum(U, creux[..., None]*flou(U, 9.)*1.7*fondu((h + 2.5)/2.5)[..., None])); U = f32(U*(1 - .8*fondu(-h/1.5)*np.exp(-((a + 1)/9)**2))[..., None])      # il passe derrière la tête : le trou de la photo est comblé
    def sens(f, detail):                                                                           # fines stries dans le sens de la lumière de sigma d'Orion (33' à l'ouest, 8' au sud)
        u = np.stack([-(o - 33.5), -(a - 8.5)], -1); u /= np.linalg.norm(u, axis=-1)[..., None] + 1e-6; m = fondu((h - .8)/1.5)*(1 - flamme); w = np.stack([-(o + 9), -(a + 26)], -1); w /= np.linalg.norm(w, axis=-1)[..., None] + 1e-6; sg = np.sign((q.kx, q.ky)); v = lambda u, c: np.concatenate([u*sg, np.full(u.shape[:2] + (1,), c)], -1)
        return f32(np.where(m[..., None] > .35, v(u, .85), np.where(flamme[..., None] > .5, v(w, .3), f)))      # la Flamme, elle, s'ouvre en éventail
    lueur, e = gaz(n, b, q, r, g, U, sens)
    ici = lambda a, o, z: ((c0 @ n['est'] - np.asarray(o)*k)[:, None]*n['est'] + (c0 @ n['nord'] - np.asarray(a)*k)[:, None]*n['nord'] + (np.asarray(z)*k)[:, None]*n['visee'])      # (minutes, z vers le fond) -> pc
    sur = lambda da, do: np.asarray(-do)[:, None]*n['est'] + np.asarray(-da)[:, None]*n['nord']; u = g.uniform; nor = g.normal
    clair = lambda p, R, c, teinte, D, F, al: dict(p=p, R=k*np.asarray(R), c=np.outer(c, teinte), a=np.full(len(p), .02), D=D, F=np.full(len(p), F), al=np.asarray(al)*np.ones(len(p)))
    m = 110; s = u(-23, 56, m); s = s[np.abs(s) > 1.2]; m = len(s); lis = clair(ici(s, crete(s) + nor(.3, .45, m), nor(0, 1.5, m)), u(.7, 1.8, m), np.exp(nor(-2.1, .4, m))*np.exp(-(np.maximum(s - 20, 0)/22)**2), [1, .23, .17], sur(np.ones(m), crete(s + .5) - crete(s - .5) + nor(0, .12, m)), 2, u(2.5, 5, m))
    # le grand nuage sombre, à l'est de la crête, derrière la Flamme : de grosses masses, puis un bord déchiqueté ; devant, un peu de brume rouge puis bleue
    m = 45; s = u(-52, 50, m); v = g.exponential(13, m); gros = sombre(ici(s, crete(s) - 6 - v, u(6, 22, m)), k*u(4, 8.5, m), u(.3, .7, m)*np.exp(-v/45), g.standard_normal((m, 3)), np.where(g.random(m) < .4, 1, 0), u(1, 2, m))
    m = 110; s = u(-24, 44, m); v = np.abs(nor(0, 3, m)); bord = sombre(ici(s, crete(s) - 1. - v, u(-3, 5, m)), k*u(.7, 1.9, m), u(.25, .75, m)*(1 - .5*fondu((s - 4)/20)), sur(np.ones(m), nor(0, .5, m)), np.where(g.random(m) < .6, 1, 0), u(1.2, 2.4, m))
    m = 40; s = u(-24, 46, m); brume = clair(ici(s, crete(s) - u(1, 8, m), u(-4, 4, m)), u(6, 10, m), np.exp(nor(-4.9, .25, m)), [1, .3, .36], g.standard_normal((m, 3)), 0, 1.4); m = 14; s = u(-40, 40, m); nuit = clair(ici(s, crete(s) - u(9, 38, m), u(-2, 6, m)), u(14, 26, m), np.exp(nor(-5.3, .3, m)), [.62, .68, 1.], g.standard_normal((m, 3)), 0, 1.4)
    # la tête : des taches serrées dans le contour, d'autant plus petites que le bord est proche
    B = np.zeros((1120, 700), np.uint8); cv2.fillPoly(B, [np.int32(np.stack([(CHEVAL[:, 0] + 5)*70, (CHEVAL[:, 1] + 10.5)*70], 1))], 255); dist = cv2.distanceTransform(B, cv2.DIST_L2, 5)/70; jj, ii = np.where(dist > .09); pris = np.zeros((0, 3))
    for h in g.permutation(len(ii)):                                                               # une tache si aucune n'est déjà trop près
        x, y = ii[h]/70 - 5, jj[h]/70 - 10.5; rr = min(dist[jj[h], ii[h]], .85 + .15*max(-y - 2, 0))
        if not len(pris) or not (((pris[:, 0] - x)**2 + (pris[:, 1] - y)**2) < (.55*np.maximum(rr, .22))**2).any(): pris = np.concatenate([pris, [[x, y, rr]]])
        if len(pris) >= 360: break
    x, y, rr = pris.T; m = len(x); bas = fondu((-1.5 - y)/7); joue = np.exp(-((x - 1.2)**2/2/.3**2 + (y - .4)**2/2/.7**2))*.6 + np.exp(-((x + .15)**2/2/.3**2 + (y - 1.75)**2/2/.18**2))*.25
    cheval = sombre(ici(x, y, -5 + 7*bas + .5*g.standard_normal(m)), k*np.maximum(rr*.66, .17), 2.2*(1 - bas)*(1 - joue)*(1 - np.minimum(2.5*bas, 1)*fondu(1 - rr/1.1))*u(.8, 1.2, m), sur(nor(0, .4, m), np.ones(m)), np.where(g.random(m) < .3, 1, 0), u(1, 1.5, m))
    # un liseré rouge derrière son contour éclairé, un peu de lumière sur la crinière et le front, et un voile devant : elle n'est pas d'un noir d'encre
    c = CHEVAL[[40, *range(11)]]; t = u(0, 10.99, 46); i = t.astype(int); p = c[i] + (c[i + 1] - c[i])*(t - i)[:, None]; w = c[i + 1] - c[i]; w /= np.linalg.norm(w, axis=1)[:, None]; m = len(t)
    bordure = clair(ici(p[:, 0] - w[:, 1]*.12, p[:, 1] + w[:, 0]*.12, np.full(m, -3.)), u(.35, .75, m), np.exp(nor(-2.1, .3, m)), [1, .22, .22], sur(w[:, 0], w[:, 1]), 2, u(2, 4, m)); j = np.arange(0, m, 2)
    poil = clair(ici(p[j, 0] + w[j, 1]*.35, p[j, 1] - w[j, 0]*.35, np.full(len(j), -6.5)), u(.3, .6, len(j)), np.exp(nor(-4.7, .3, len(j))), [1, .62, .7], sur(w[j, 0], w[j, 1]), 2, u(1.5, 3, len(j)))
    devant_ = clair(ici(np.float64([0, .6, -.6, 0]), np.float64([1.4, 0, -2, -4]), np.full(4, -8.)), [2.6, 2.6, 3.5, 4.5], np.full(4, .0035), [1, .42, .5], g.standard_normal((4, 3)), 0, 1.)
    l = []                                                                                         # NGC 2023, IC 435, IC 432 et IC 431 : des nébuleuses par réflexion, rondes et bleues
    for A, O, s, f in ((-11.4, -8.3, 1.7, 1.), (-7.9, -27.7, 1.1, .5), (-56, 1, 1.5, .4), (-58, 11.8, 1., .3)):
        m = 22; v = np.abs(nor(0, 1, m))*s; t = u(0, 2*np.pi, m); w = np.exp(-(v/s/1.1)**2)[:, None]; e_ = clair(ici(A + v*np.cos(t), O + v*np.sin(t), nor(0, s, m)), .9*s + .55*v, np.ones(m), [1, 1, 1], sur(np.sin(t), -np.cos(t)), 0, u(1, 1.6, m)); e_['F'][::3] = 1; e_['c'] = f*.16*w*(w*[.72, .9, 1.] + (1 - w)*[.2, .6, 1.]) + f*.008*np.array([.2, .6, 1.]); l.append(e_)
    F = []                                                                                         # les branches sombres de la Flamme
    for e_, T_, p in FLAMME: p = np.reshape(p, (-1, 2)); w = np.diff(p, axis=0); L = np.linalg.norm(w, axis=1); t = np.arange(.4*e_, L.sum() + .1, .6*e_); i = np.minimum(np.searchsorted(np.cumsum(L), t), len(L) - 1); f = (t - np.concatenate([[0], np.cumsum(L)])[i])/L[i]; F += [(*(p[i[j]] + w[i[j]]*f[j]), *w[i[j]]/L[i[j]], e_, T_) for j in range(len(t))]
    F = np.array(F); m = len(F); p = F[:, :2] + nor(0, .4, (m, 2))*F[:, 4:5]; z = devant(n, b, c0 @ n['est'] - p[:, 1]*k, c0 @ n['nord'] - p[:, 0]*k, g)/k; branches = sombre(ici(p[:, 0], p[:, 1], z), k*F[:, 4]*u(.6, 1.2, m), F[:, 5]*u(.35, .85, m), sur(F[:, 2], F[:, 3]) + .4*k*g.standard_normal((m, 3)), np.where(g.random(m) < .6, 1, 0), u(1.4, 2.4, m))
    t = f32(separer(U, .8)*pres(-36, -10, 12)); L = ensemble(lueur, poussiere(n, b, q, t, 80, g), lis, gros, bord, brume, nuit, bordure, cheval, poil, devant_, branches, *l)
    # debout : l'ouest en haut, comme sur les photos célèbres. L'application garde la Voie lactée à l'horizontale : vraie orientation, la tête serait presque à l'envers. Tournée autour de la ligne de visée, seule entorse à la réalité
    V = n['visee']; haut = np.array([0, 0, 1.]) - V[2]*V; haut /= np.linalg.norm(haut); W = -n['est']; ct, st = W @ haut, np.cross(W, haut) @ V; o = c0 @ np.stack([n['est'], n['nord']], 1) @ np.stack([n['est'], n['nord']])
    tourne = lambda x: x*ct + np.cross(V, x)*st + np.outer(x @ V, V)*(1 - ct); L['p'] = o + tourne(L['p'] - o); L['D'] = tourne(L['D']); return n['nom'], n['centre'], L, e, r['flou']
def pleiades(ciel, g, N=640):                       # voiles inventés autour des 7 plus vives (vraies places), brossés dans un même sens, comme sur les photos
    k = apercu.decoder_v3(apercu.lire(ciel)['v3']); p = k['p'].astype(float); m = k['k']; s = ((m >> 31) == 0) & (np.sqrt(((p - np.array([-121.5, 28.85, -54.19]))**2).sum(1)) < 6); M = (m & 0xFFFF)/1000. - 20.
    o = np.argsort(M[s])[:7]; p, M = p[s][o], M[s][o]; c0 = p.mean(0); f = 10**(-.16*(M - M[0])); i = g.choice(7, N, p=f/f.sum()); a = np.array([.35, .8, .45]); a /= np.linalg.norm(a)
    t = np.abs(g.standard_normal(N))*.55 + .08; q = p[i] + (g.standard_normal((N, 3))*.35 + a*g.standard_normal(N)[:, None])*t[:, None]; v = .05*np.exp(-t/.8)
    F = g.choice([0, 2, 3], N, p=[.45, .3, .25]); R = (.2 + .85*t)*np.choose(F, (1.25, .9, .9, .75)); D = a + .16*g.standard_normal((N, 3))
    return 'Pléiades', c0, dict(p=q - c0, R=R, c=v[:, None]*np.array([.24, .48, 1.]), a=.75*v, D=D, F=F, al=np.choose(F, (1.4, 1., 2.6, 3.6))), 0., 0.
def charbon(g, N=420):                              # le Sac à Charbon : un vrai nuage sombre ; forme inventée : une marche au hasard en grappes
    p = np.zeros((N, 3)); r = np.zeros(N)
    for i in range(1, N): j = int(g.integers(0, i)); r[i] = 2.6*g.random()**1.5 + .5; p[i] = p[j] + g.standard_normal(3)*np.array([1.5, 1.5, 1.1])*(.35 + r[i]*.45); p[i] *= min(1, 9/np.linalg.norm(p[i]))
    F = np.where((r < 1.1) & (g.random(N) < .5), 1, 0); return 'Sac à Charbon', np.array([99.6, -154.7, 1.2]), sombre(p, .28 + .31*r, np.full(N, .13), g.standard_normal((N, 3)), F, g.uniform(1, 1.8, N)), 0., 0.
# r40 (Alex) : un voile très léger sur les amas ouverts. Pas une photo : une interprétation « plus romantique et allégorique ». Motif et fausses
# couleurs inspirés de l'image infrarouge de Rho Ophiuchi par Spitzer : des voiles brossés par un vent, en éventail, derrière les étoiles les plus
# vives de l'amas (vraies places) ; trois teintes le long du vent : en amont, au cœur, en aval. Éclat demandé : 8 à 11 % de ce qu'on voit sur les
# Pléiades (FORCE). Les amas globulaires n'en ont pas.
TEINTES = dict(sarcelle=(.10, .62, .52), ambre=(.80, .46, .16), rose=(1., .58, .55), bleu=(.22, .40, 1.), vert=(.25, .70, .35), violet=(.62, .30, .95))
AMAS = (    # nom de destinations.txt, ascension droite et déclinaison (degrés), distance (AL), rayon (pc), teintes
    ('Hyades', 66.725, 15.867, 153, 4.5, ('ambre', 'rose', 'sarcelle')), ('La Ruche (M44)', 130.1, 19.667, 577, 4.5, ('sarcelle', 'ambre', 'bleu')),
    ("Amas d'Alpha Persei", 51.75, 49.117, 570, 6., ('bleu', 'sarcelle', 'rose')), ('Pléiades du Sud (IC 2602)', 160.742, -64.4, 480, 3., ('violet', 'bleu', 'sarcelle')),
    ('Amas de la Chevelure de Bérénice', 186.25, 26., 280, 4., ('vert', 'ambre', 'rose')), ('Amas de Ptolémée (M7)', 268.4625, -34.793, 980, 4.5, ('rose', 'ambre', 'vert')),
    ('Double amas de Persée', 35., 57.133, 7500, 20., ('bleu', 'violet', 'ambre')))
FORCE = .03                                        # en lumière. À l'écran (courbe de l'application, sur le fond du ciel) : le voile ajoute à peu près un dixième de ce qu'ajoutent ceux des Pléiades ; à .007 il ne se voyait pas, à .1 c'était une brume
def etoiles(ciel): k = apercu.decoder_v3(apercu.lire(ciel)['v3']); s = (k['k'] >> 31) == 0; return k['p'][s].astype(np.float32), ((k['k'][s] & 0xFFFF)/1000. - 20.).astype(np.float32)
def voile_amas(E, nom, ad, dec, al, Rs, teintes, g, N=160):       # peu de taches, larges et floues : une brume légère coûte peu
    p, M = E; c = vers(ad, dec)*al*apercu.PC; s = np.sqrt(((p - np.float32(c))**2).sum(1)) < Rs; q, m = p[s].astype(float), M[s].astype(float)
    if len(q) < 5: q = c + g.standard_normal((9, 3))*Rs/3; m = np.zeros(9)          # trop loin pour que le catalogue y voie clair : des places inventées
    o = np.argsort(m)[:9]; q, m = q[o], m[o]; f = 10**(-.16*(m - m[0])); c0 = q.mean(0); vue = c/np.linalg.norm(c)
    a = g.standard_normal(3); a -= .7*(a @ vue)*vue; a /= np.linalg.norm(a); b = np.cross(a, vue); b /= np.linalg.norm(b)        # le vent, plutôt en travers de la ligne de visée
    i = g.choice(len(q), N, p=f/f.sum()); t = np.abs(g.standard_normal(N))*.55 + .08; e = np.abs(g.standard_normal(N)); k = Rs/3
    x = q[i] + k*t[:, None]*(.38*g.standard_normal((N, 3)) + a*(1.05*e - .2)[:, None] + b*(.3*np.sin(3*e + i))[:, None])            # des mèches qui filent sous le vent, un peu ondulées
    w = (x - c0) @ a/Rs; u = (x - c0) @ b/Rs; T = np.array([TEINTES[n] for n in teintes]); T = T/T.max(1)[:, None]
    z = np.clip(.5 + .9*(w - .25) + .15*g.standard_normal(N), 0, 1)*2; j = np.minimum(z.astype(int), 1); col = T[j]*(1 - (z - j))[:, None] + T[j + 1]*(z - j)[:, None]
    v = FORCE*.05*np.exp(-t/.8); F = g.choice([0, 1, 2, 3], N, p=[.42, .08, .3, .2]); R = k*(.2 + .85*t)*np.choose(F, (1.3, .9, .95, .8)); D = a + .4*b*u[:, None] + .16*g.standard_normal((N, 3))
    return nom, c0, dict(p=x - c0, R=1.15*R, c=v[:, None]*col, a=.75*v, D=D, F=F, al=np.choose(F, (1.4, 1., 2.6, 3.6))), 0., .6
def voiles(ciel): E = etoiles(ciel); return [voile_amas(E, *l, np.random.default_rng(4040 + i)) for i, l in enumerate(AMAS)]
def coder(nom, c0, k, fl, debut):                    # une nébuleuse : ses 80 octets, ses taches
    m = k['p'].mean(0); q = k['p'] - m; R, c, a, D, F = k['R'], k['c'], k['a'], k['D'], k['F']; noir = c.max(1) <= 0; N = len(R); Rn, lum = float(np.abs(q).max()), max(float(c.max()), 1e-6)
    o = np.argsort(-(np.where(noir, .06*lum*a, np.maximum(c.max(1), .1*a))*R*R)); z = np.zeros(N, dtype=[('p', '<i2', 3), ('r', '<u2'), ('c', 'u1', 3), ('a', 'u1'), ('d', 'i1', 3), ('f', 'u1')])
    z['p'] = np.round(q[o]/Rn*32767); z['r'] = np.clip(np.round(R[o]/Rn*65535), 1, 65535); v = np.round(np.sqrt(c[o]/lum)*255); v[~noir[o], 0] = np.maximum(v[~noir[o], 0], 1); z['c'] = v; z['a'] = np.clip(np.round(a[o]*255), 0, 255)
    z['d'] = np.round(D[o]/(np.linalg.norm(D[o], axis=1)[:, None] + 1e-9)*127); z['f'] = F[o] + 4*np.clip(np.round(np.log(np.maximum(k['al'][o], 1))/np.log(12)*63), 0, 63).astype(int)
    return nom.encode()[:47].ljust(48, b'\0') + struct.pack('<5f2If', *(c0 + m), Rn, lum, debut, N, fl), z.tobytes(), N, Rn, int(noir.sum())
def amas(ciel, sortie):                              # ajoute les voiles des amas (ou les remplace) dans un nebules.bin déjà fait, sans toucher au reste
    d = open(sortie, 'rb').read(); _, ver, n, nt, pos, lj = struct.unpack('<4s5I', d[:24]); assert d[:4] == b'GVGZ' and ver == 3
    noms = [l[0].encode()[:47] for l in AMAS]; e = t = b''; debut = 0; n2 = 0
    for i in range(n):
        x = d[32 + 80*i:112 + 80*i]; t0, m = struct.unpack('<2I', x[68:76])
        if x[:48].rstrip(b'\0') in noms: continue
        e += x[:68] + struct.pack('<2I', debut, m) + x[76:]; t += d[32 + 80*n + 16*t0:32 + 80*n + 16*(t0 + m)]; debut += m; n2 += 1
    for nom, c0, k, ec, fl in voiles(ciel):
        x, y, N, Rn, _ = coder(nom, c0, k, fl, debut); e += x; t += y; debut += N; n2 += 1; print('%-34s R %6.2f pc, %4d taches, lumière %.4f' % (nom, Rn, N, k['c'].max()), flush=True)
    p2 = 32 + len(e) + len(t); open(sortie, 'wb').write(struct.pack('<4s5I', b'GVGZ', 3, n2, debut, p2, lj) + bytes(8) + e + t + d[pos:pos + lj]); print(sortie, p2 + lj, 'octets,', n2, 'nébuleuses')
def _une(x): nebs, b, nb = apercu.lire_nebuleuses(x[0]); n = nebs[x[1]]; return une(n, b, np.random.default_rng(2027 + x[1]), x[2]) if n['nom'] in NEB and x[3] in n['nom'] else None
def ecrire(fichier, ciel, crabe, sortie, mot=''):
    from multiprocessing import Pool
    g = np.random.default_rng(2027)
    with Pool(2) as P: L = [l for l in ([] if mot else [pleiades(ciel, g), charbon(g)] + voiles(ciel)) + P.map(_une, [(fichier, i, crabe, mot) for i in range(18)], chunksize=1) if l]
    ok, j = cv2.imencode('.jpg', cv2.merge([textures()]*3), [cv2.IMWRITE_JPEG_QUALITY, 90]); e = t = b''; debut = 0
    for nom, c0, k, ec, fl in L:
        x, y, N, Rn, noirs = coder(nom, c0, k, fl, debut); e += x; t += y; debut += N; F = k['F']
        print('%-34s R %6.2f pc, %4d taches dont %3d de poussière, écart %.3f ; %s' % (nom, Rn, N, noirs, ec, ', '.join('%s %d %%' % (FAMILLES[k], round(100*(F == k).mean())) for k in range(4))), flush=True)
    pos = 32 + len(e) + len(t); open(sortie, 'wb').write(struct.pack('<4s5I', b'GVGZ', 3, len(L), debut, pos, len(j)) + bytes(8) + e + t + j.tobytes()); print(sortie, pos + len(j), 'octets')
if __name__ == '__main__': amas(*sys.argv[2:4]) if sys.argv[1] == 'amas' else ecrire(*sys.argv[1:6])
