# GaiaVoyage r35 — le gaz des nébuleuses pour Mac, Windows et Linux : Donnees/nebules.bin (manuel § 13).
#   python3 Outils/monde/gaz.py Donnees/nebuleuses.bin Donnees/ciel.bin Donnees/nebules.bin
# Chaque photo est résumée en N taches allongées, placées dans l'espace (ajuster_gaz.c), de la plus lumineuse à la moins lumineuse. Chaque tache prend une des quatre matières (FAMILLES), choisie zone par zone d'après la photo (le détail,
# et s'il file dans une direction), corrigée par ce qu'on sait de chaque nébuleuse (ASPECT) ; elle est couchée le long des filaments.
# Fichier, petit-boutiste : « GVGZ », version 2, nombre, taches, place et taille du JPEG, 8 octets nuls ; par nébuleuse : nom (48 octets), centre
# (3 flottants), R, C, 12 octets nuls ; taches de 16 octets : x y z (s16, 32 767 = R), rayon (u16, 65 535 = R), racines du rouge, du vert, du bleu (255 =
# lumière C), opacité, direction du fil (3 s8), matière + 4 x allongement (0 à 63 : 1 à 5) ; un JPEG de 16 textures de 256 x 256 (racine de la lumière).
import sys, os, struct, ctypes, subprocess, tempfile
import numpy as np, cv2
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [ICI, os.path.dirname(ICI)]
import apercu, nebules
N, VOILE, G = 640, 120, 320                         # taches ; dont grandes et floues (le gaz diffus) ; côté de la photo réduite
GAMMA = .97**6                                      # luminosité ordinaire de l'application : niveau 6
TEX = 4.                                            # lumière d'un texel blanc (GAZ_TEX dans PC/gv.h, Gaz.blanc dans Gaz.swift)
FAMILLES = ('floue', 'bouclée', 'droite', 'fils')   # une rangée de textures chacune
ASPECT = {                                          # penchant pour : flou, bouclé, droit, fils fins
    "Nébuleuse d'Orion (M42)": (1., .35, 1.8, .5), 'Nébuleuse de la Lagune (M8)': (.9, .9, .9, .3), 'Nébuleuse Trifide (M20)': (1.4, .5, .5, .1),
    "Nébuleuse de l'Aigle (M16)": (1., .7, 1., .4), 'Nébuleuse Oméga (M17)': (.8, .3, 1.6, .5), 'Nébuleuse de la Rosette': (1., 1.1, .6, .2),
    'Nébuleuse de la Carène': (.7, .8, 1., .5), "Nébuleuse de l'Amérique du Nord": (.7, 1.6, 0, 0), 'Nébuleuse de la Californie': (.6, .3, 1.8, .6),
    "Nébuleuse de l'Hélice": (1., .5, 1.15, .2), "Nébuleuse de l'Haltère (M27)": (1.4, .3, .9, .4), "Nébuleuse de l'Anneau (M57)": (1.8, 0, .7, .2),
    'Nébuleuse du Hibou (M97)': (2., .2, .1, 0), 'Tête de Cheval (B33)': (.9, .1, 1.5, .7), 'Nuage de Rho Ophiuchi': (1.6, .5, .5, .1),
    'Dentelles du Cygne': (.7, .15, 1.2, 1.6), 'Nébuleuse du Crabe (M1)': (.9, .5, .6, 1.1)}
SOIE = ("Nébuleuse d'Orion (M42)", 'Nébuleuse Oméga (M17)', 'Nébuleuse de la Californie', 'Tête de Cheval (B33)')     # voiles soyeux : couchés aussi le long des grandes formes
RAYONS = ("Nébuleuse de l'Hélice",)                 # fils en rayons autour du centre, comme ses « nœuds cométaires »

# ---------------------------------------------------------------- les textures
def h32(x): x = x.astype(np.uint32); x ^= x >> 16; x *= np.uint32(0x7feb352d); x ^= x >> 15; x *= np.uint32(0x846ca68b); return x ^ x >> 16
def bruit(x, y, g):                                 # comme v3_bruit (visuel3d.inc)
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

# ---------------------------------------------------------------- d'une photo aux taches
_so = tempfile.mkdtemp() + '/ajuster_gaz.so'; subprocess.check_call(['gcc', '-O3', '-march=native', '-ffast-math', '-w', '-shared', '-fPIC', ICI + '/ajuster_gaz.c', '-o', _so, '-lm'])
C = ctypes.CDLL(_so); C.ajuster.restype = ctypes.c_float; ptr = lambda a: a.ctypes.data_as(ctypes.c_void_p)
flou = lambda a, s: cv2.GaussianBlur(a, (0, 0), s)
def tenseur(l, s, S): a = flou(l, s); x, y = cv2.Sobel(a, cv2.CV_32F, 1, 0), cv2.Sobel(a, cv2.CV_32F, 0, 1); return np.stack([flou(x*x, S), flou(y*y, S), flou(x*y, S)])
def fil(J):                                         # tenseur de structure : la direction des filaments (cosinus, sinus) et leur netteté (0 à 1)
    xx, yy, xy = J; t = .5*np.arctan2(2*xy, xx - yy) + np.pi/2; r = np.sqrt((xx - yy)**2 + 4*xy*xy)/(xx + yy + 1e-7); return np.stack([np.cos(t), np.sin(t), np.clip(r*1.25 - .1, 0, 1)], -1).astype(np.float32)
def aspect(U, soie):                                      # U : la lumière ; rend la carte des fils et celle du détail (0 : flou, 1 : fouillé)
    l = np.sqrt(U @ np.float32([.2126, .7152, .0722]) + .002); k = G/256; m = flou(l, 7*k); h = l - flou(l, 3.5*k); d = np.sqrt(flou(h*h, 5*k))/(m + .03)
    d = np.clip(d/.16, 0, 1)
    f = fil(tenseur(h, 1.2*k, 6*k) + soie*tenseur(l, 3*k, 9*k)); f[..., 2] *= np.maximum(d*d*(3 - 2*d), .8*soie); return f, d       # sur le détail seul : le bord d'un halo rond n'est pas un filament
def profondeur(n, b, x, y, g, dx, dy):              # nebules.profondeur, en x, y et un peu plus loin sur le fil : z, et sa pente
    e = g.bit_generator.state; z = nebules.profondeur(n, b, x, y, g); g.bit_generator.state = e; return z, nebules.profondeur(n, b, x + dx, y + dy, g) - z
def une(n, b, g):
    im = n['mips'][0]; T = nebules.tons(im); m = T.max(-1); j, i = np.where(cv2.blur(m, (9, 9)) > .06); L = max(np.ptp(i), np.ptp(j))/2 + 12   # la partie utile
    ci, cj = (i.min() + i.max())/2, (j.min() + j.max())/2; A = np.float32([[G/(2*L), 0, G/2 - ci*G/(2*L)], [0, G/(2*L), G/2 - cj*G/(2*L)]]); f = max(1, int(2*L/G)) | 1
    V = np.clip(cv2.warpAffine(cv2.blur(T, (f, f)), A, (G, G), flags=cv2.INTER_LINEAR), 0, .95); aire = (V.max(-1) > .12).sum()
    V = np.where(V <= .04045, V/12.92, ((V + .055)/1.055)**2.4); U = -np.log(1 - V)                       # ton sRGB -> lumière : la courbe de l'application, à l'envers
    U = (U*(np.maximum(U @ [.2126, .7152, .0722], 1e-5)**(1/GAMMA - 1))[..., None]).astype(np.float32).copy(order='C')
    fin, detail = aspect(U, float(n['nom'] in SOIE)); w = ASPECT[n['nom']]
    if n['nom'] in RAYONS: a, o = np.meshgrid(np.arange(G) - G/2, np.arange(G) - G/2); r = np.hypot(a, o) + 1e-3; fin = np.stack([a/r, o/r, np.clip(r/(.2*G), 0, .45)], -1).astype(np.float32); detail = np.maximum(detail, .6)
    m = U.max(-1); p = m.ravel()**.6*(1 + detail.ravel()) + 1e-6*m.max(); i = g.choice(G*G, N, p=p/p.sum()); x, y = i % G, i // G; c, d = fin[y, x, 2], detail[y, x]
    s = np.stack([w[0]*(1.25 - d), w[1]*(1.1 - c)*(.35 + d), w[2]*(.2 + c)*(.35 + d), w[3]*(.1 + c)*(.2 + d)], 1); F = np.argmax(np.log(s + 1e-6) + .22*g.gumbel(size=s.shape), 1); F[:VOILE] = 0
    lit = lambda q: q[(np.clip(P[:, 1], 0, G - 1)).astype(int), (np.clip(P[:, 0], 0, G - 1)).astype(int)]
    s0 = np.sqrt(aire/np.pi); smin = np.clip(.062*s0, .009*G, .027*G)*np.exp(g.uniform(-.35, .45, N)); smin[F == 3] *= .8; smin[F == 2] *= 1.45; smin[F == 0] *= 1.35; smin[:VOILE] = np.clip(.10*s0, .013*G, .045*G)*g.uniform(1, 1.5, VOILE)
    P = np.stack([x + g.random(N), y + g.random(N), np.log(smin*1.15), np.log(np.expm1(np.maximum(m[y, x]*.2, .003))), np.log(smin), np.choose(F, (.7, .5, 2., 4.))], 1).astype(np.float32).copy(order='C'); Q = np.zeros((N, 3), np.float32)
    H = flou(U, 2.5).copy(order='C'); O = fin.copy(order='C'); e = C.ajuster(ptr(U), ptr(H), ptr(O), G, N, ptr(P), ptr(Q), 500, ctypes.c_float(np.log(1.9)), ctypes.c_float(.002))
    w = n['bmax'][:2] - n['bmin'][:2]; k = 2*L/G/np.array(im.shape[1::-1])*w; X = n['bmin'][0] + ((ci - L)/im.shape[1])*w[0] + P[:, 0]*k[0]; Y = n['bmin'][1] + ((cj - L)/im.shape[0])*w[1] + P[:, 1]*k[1]
    R = np.exp(P[:, 2])*abs(k[0])/nebules.SIGMA; u = Q[:, :2]*np.sign(k); h = .3*R; z, dz = profondeur(n, b, X, Y, g, u[:, 0]*h, u[:, 1]*h)
    p = X[:, None]*n['est'] + Y[:, None]*n['nord'] + z[:, None]*n['visee']; D = u[:, :1]*n['est'] + u[:, 1:]*n['nord'] + np.clip(dz/h, -1.5, 1.5)[:, None]*n['visee']
    c = P[:, 3:].astype(float); m = p.mean(0); return n['nom'], n['centre'] + m, p - m, R, c, .75*(1 - np.exp(-2.2*c.max(1))), D, F, Q[:, 2], e
def pleiades(ciel, g):                              # voiles inventés autour des 7 plus vives (vraies places), brossés dans un même sens, comme sur les photos
    k = apercu.decoder_v3(apercu.lire(ciel)['v3']); p = k['p'].astype(float); m = k['k']; s = ((m >> 31) == 0) & (np.sqrt(((p - np.array([-121.5, 28.85, -54.19]))**2).sum(1)) < 6); M = (m & 0xFFFF)/1000. - 20.
    o = np.argsort(M[s])[:7]; p, M = p[s][o], M[s][o]; c0 = p.mean(0); f = 10**(-.16*(M - M[0])); i = g.choice(7, N, p=f/f.sum()); a = np.array([.35, .8, .45]); a /= np.linalg.norm(a)
    t = np.abs(g.standard_normal(N))*.55 + .08; q = p[i] + (g.standard_normal((N, 3))*.35 + a*g.standard_normal(N)[:, None])*t[:, None]; v = .05*np.exp(-t/.8)
    F = g.choice([0, 2, 3], N, p=[.45, .3, .25]); R = (.2 + .85*t)*np.choose(F, (1.25, .9, .9, .75)); D = a + .16*g.standard_normal((N, 3))
    return 'Pléiades', c0, q - c0, R, v[:, None]*np.array([.24, .48, 1.]), .75*v, D, F, np.choose(F, (1.4, 1., 2.6, 3.6)), 0.
def charbon(g):                                     # le Sac à Charbon : un vrai nuage sombre ; forme inventée : une marche au hasard en grappes
    p = np.zeros((N, 3)); r = np.zeros(N)
    for i in range(1, N): j = int(g.integers(0, i)); r[i] = 2.6*g.random()**1.5 + .5; p[i] = p[j] + g.standard_normal(3)*np.array([1.5, 1.5, 1.1])*(.35 + r[i]*.45); p[i] *= min(1, 9/np.linalg.norm(p[i]))
    F = np.where((r < 1.1) & (g.random(N) < .5), 1, 0); return 'Sac à Charbon', np.array([99.6, -154.7, 1.2]), p - p.mean(0), .6 + .65*r, np.full((N, 3), .0004)*[1.3, 1., .8], np.full(N, .16), g.standard_normal((N, 3)), F, g.uniform(1, 1.8, N), 0.
def _une(x): nebs, b, nb = apercu.lire_nebuleuses(x[0]); n = nebs[x[1]]; return une(n, b, np.random.default_rng(2027 + x[1])) if n['nom'] in ASPECT else None
def ecrire(fichier, ciel, sortie):
    from multiprocessing import Pool
    g = np.random.default_rng(2027)
    with Pool(2) as P: L = [pleiades(ciel, g), charbon(g)] + [l for l in P.map(_une, [(fichier, i) for i in range(18)], chunksize=1) if l]
    ok, j = cv2.imencode('.jpg', cv2.merge([textures()]*3), [cv2.IMWRITE_JPEG_QUALITY, 90]); e = t = b''
    for nom, c0, q, R, c, a, D, F, al, ec in L:
        Rn, lum = float(np.abs(q).max()), float(c.max()); o = np.argsort(-(np.maximum(c.max(1), .1*a)*R*R)); z = np.zeros(N, dtype=[('p', '<i2', 3), ('r', '<u2'), ('c', 'u1', 3), ('a', 'u1'), ('d', 'i1', 3), ('f', 'u1')])
        z['p'] = np.round(q[o]/Rn*32767); z['r'] = np.clip(np.round(R[o]/Rn*65535), 1, 65535); z['c'] = np.round(np.sqrt(c[o]/lum)*255); z['a'] = np.clip(np.round(a[o]*255), 0, 255)
        z['d'] = np.round(D[o]/(np.linalg.norm(D[o], axis=1)[:, None] + 1e-9)*127); z['f'] = F[o] + 4*np.clip(np.round((al[o] - 1)*63/4), 0, 63).astype(int)
        e += nom.encode()[:47].ljust(48, b'\0') + struct.pack('<5f', *c0, Rn, lum) + bytes(12); t += z.tobytes(); print('%-34s R %6.2f pc, écart %.3f ; %s' % (nom, Rn, ec, ', '.join('%s %d %%' % (FAMILLES[k], round(100*(F == k).mean())) for k in range(4))))
    pos = 32 + len(e) + len(t); open(sortie, 'wb').write(struct.pack('<4s5I', b'GVGZ', 2, len(L), N, pos, len(j)) + bytes(8) + e + t + j.tobytes()); print(sortie, pos + len(j), 'octets')
if __name__ == '__main__': ecrire(*sys.argv[1:4])
