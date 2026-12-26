# Gaia r33 — les nébuleuses du monde calculé : chaque photo en volume de Donnees/nebuleuses.bin (preparer_nebuleuses.py) résumée en N
# taches rondes placées dans l'espace, 8 octets chacune : x y z (signés, 127 = rayon R de la nébuleuse, axes galactiques), rayon de la
# tache (255 = R), rouge, vert, bleu (tons d'écran), opacité. Position sur le ciel, taille et couleur : ajustées à la photo (ajuster.c) ; profondeur : tirée du modèle de forme (cuvette ou coquille). Ajouter : les Pléiades, d'après leurs vraies étoiles.
# Essai : python3 Outils/monde/nebules.py Donnees/nebuleuses.bin planche.png
# r34, GaiaVoyage (Mac, Windows, Linux) : python3 Outils/monde/nebules.py --hd Donnees/nebuleuses.bin Donnees/ciel.bin Donnees/nebules.bin
#   640 taches de 12 octets (x y z signés sur 16 bits, 32 767 = R ; rayon, 65 535 = R ; racines du rouge, du vert, du bleu : 255 = lumière C ; opacité, impaire pour une tache lisse), en lumière et non
#   en tons d'écran ; 16 textures de gaz de 256 x 256 (JPEG, racine de la lumière). Petit-boutiste : « GVGZ », version, nombre, taches,
#   place et taille du JPEG, 8 octets nuls ; par nébuleuse : nom (48 octets), centre, R, C, 12 octets nuls ; taches ; JPEG.
import sys, os, struct, ctypes, subprocess, tempfile
import numpy as np, cv2
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))
import apercu
_so = tempfile.mkdtemp() + '/ajuster.so'; subprocess.check_call(['gcc', '-O3', '-march=native', '-ffast-math', '-w', '-shared', '-fPIC', ICI + '/ajuster.c', '-o', _so, '-lm'])
C = ctypes.CDLL(_so); C.ajuster.restype = ctypes.c_float
N, G = 184, 128                                     # taches par nébuleuse ; côté de la photo réduite
SANS = ('Sac à Charbon',)                           # nuage d'attente, inventé
GAMMA = .97**6                                      # luminosité ordinaire de l'application : niveau 6
SIGMA = 0.3536                                      # tache (1 - d²)^4 de rayon 1, dessinée par Gaia : écart type de la gaussienne voisine
def tons(im, k=7., haut=.62, gris=.16):             # lumière -> ton d'écran : étirement des photos du ciel, un peu moins criard qu'elles
    t = np.clip(np.arcsinh(k*im/np.quantile(im.max(-1), .997))/np.arcsinh(k), 0, 1); return haut*(t*(1 - gris) + gris*t.mean(-1, keepdims=True)*1.3)
def ajuster(U, g, n=N, tours=900, smin=3., smax=26., e0=0., voile=0):          # U : (G, G, 3), à approcher par une somme de gaussiennes ; positions en pixels
    G = len(U); m = U.max(-1); p = m.ravel()**.75 + 1e-6; p /= p.sum(); i = g.choice(G*G, n, p=p)
    s0 = np.sqrt((m > .08*(1 if e0 == 0 else .3)).sum()/np.pi)*np.sqrt(192/n)**.7; ls = np.log(np.clip(s0*g.choice([.09, .14, .22, .34], n, p=[.35, .35, .2, .1]), smin, smax))
    x, y = (i % G) + g.random(n), (i // G) + g.random(n); c = np.log(np.expm1(np.maximum(U.reshape(-1, 3)[i]*.35, .004))); c[:, 0] = c.max(1)
    P = np.stack([x, y, ls, *c.T], 1).astype(np.float32).copy(); P[:, 4] = np.log(smin*(1 if e0 == 0 else np.exp(g.uniform(-.3, .55, n)))); P[:voile, 4] = np.log(smin*g.uniform(*GRAND, voile)); P[:, 2] = np.maximum(P[:, 2], P[:, 4]); f = lambda a: a.astype(np.float32).copy(order='C'); u, h = f(U), f(cv2.GaussianBlur(U, (0, 0), 2.5)); e = C.ajuster(u.ctypes.data_as(ctypes.c_void_p), h.ctypes.data_as(ctypes.c_void_p), G, n,
        P.ctypes.data_as(ctypes.c_void_p), tours, ctypes.c_float(np.log(smax)), ctypes.c_float(e0))
    return P[:, 0], P[:, 1], np.exp(P[:, 2]), P[:, 3:], e
def profondeur(n, bruit, x, y, g):                  # z (vers le fond) d'une tache vue en x, y (pc) : le modèle de forme de la nébuleuse
    z0, rho, zmin, tau0, tau1, taumax, mod, relief = n['forme']; cx, cy, cz, Q11, Q22, Q33, Q12, Q13, Q23, a = n['ell']; kb = n['kb']; r = np.hypot(x, y)
    if n['type'] == 0: z = np.maximum(z0 - r*r/(2*rho), zmin); tau = np.minimum(tau0 + tau1*r, taumax)
    else:
        dx, dy = x - cx, y - cy; B = Q13*dx + Q23*dy; D = B*B - Q33*(Q11*dx*dx + 2*Q12*dx*dy + Q22*dy*dy - 1); h = np.sqrt(np.maximum(D, 0))/Q33
        z = cz - B/Q33 + h*np.where(g.random(len(x)) < .5, -1, 1)*np.minimum(1, 1.15 - .45*np.abs(g.standard_normal(len(x)))); tau = np.full(len(x), tau0)
    q = np.stack([x, y, z], 1)*(.05*kb); return z + relief*1.6*apercu.gauss3(bruit, q, np.full(len(x), 1.)) + tau*g.standard_normal(len(x))
def coder(p, R, c, a):                              # p (n, 3) en pc autour du centre, R : rayon des taches ; les plus lumineuses d'abord
    Rn = float((np.abs(p).max(1)).max()); o = np.argsort(-(c.max(1)*R*R)); p, R, c, a = p[o], R[o], c[o], a[o]
    b = np.zeros((len(p), 8), np.uint8); b[:, :3] = np.round(p/Rn*127).astype(np.int8).view(np.uint8)
    b[:, 3] = np.clip(np.round(R/Rn*255), 2, 255); b[:, 4:7] = np.clip(np.round(c*255), 0, 255); b[:, 7] = np.clip(np.round(a*255), 0, 255); return Rn, b
def une(n, bruit, g, hd=False):
    G = 256 if hd else 128
    im = n['mips'][0]; T = tons(im); m = T.max(-1); j, i = np.where(cv2.blur(m, (9, 9)) > .06); L = max(np.ptp(i), np.ptp(j))/2 + 12   # la partie utile
    ci, cj = (i.min() + i.max())/2, (j.min() + j.max())/2; A = np.float32([[G/(2*L), 0, G/2 - ci*G/(2*L)], [0, G/(2*L), G/2 - cj*G/(2*L)]])
    f = max(1, int(2*L/G)) | 1; V = np.clip(cv2.warpAffine(cv2.blur(T, (f, f)), A, (G, G), flags=cv2.INTER_LINEAR), 0, .95)
    if hd: V = np.where(V <= .04045, V/12.92, ((V + .055)/1.055)**2.4)            # ton sRGB -> 1 - e^-lumière : la courbe de l'application, à l'envers
    U = -np.log(1 - V)
    if hd: U = U*(np.maximum(U @ [.2126, .7152, .0722], 1e-5)**(1/GAMMA - 1))[..., None]                 # gamma_lum, à l'envers, à la luminosité ordinaire
    x, y, s, u, e = ajuster(U, g, 640, 700, FIN.get(n['nom'], float(np.clip(.088*np.sqrt((V.max(-1) > .12).sum()/np.pi), 3., 9.))), 60., .002, VOILE) if hd else ajuster(U, g); w = n['bmax'][:2] - n['bmin'][:2]; k = 2*L/G/im.shape[0]
    X = n['bmin'][0] + ((ci - L)/im.shape[1] + x*k)*w[0]; Y = n['bmin'][1] + ((cj - L)/im.shape[0] + y*k)*w[1]; R = s*k*w[0]/SIGMA
    z = profondeur(n, bruit, X, Y, g); p = X[:, None]*n['est'] + Y[:, None]*n['nord'] + z[:, None]*n['visee']; c = u if hd else 1 - np.exp(-u)
    m = p.mean(0); return (n['nom'], n['centre'] + m, p - m, R, c, .75*(1 - np.exp(-2.2*c.max(1))), e, np.arange(640) < VOILE) if hd else (n['nom'], n['centre'] + m, *coder(p - m, R, c, .6*c.max(1)), e)
def pleiades(etoiles, g, N=N):                           # etoiles : (positions pc, magnitudes absolues) de l'amas ; voiles bleus autour des 7 plus vives, étirés
    p, M = etoiles; o = np.argsort(M)[:7]; p, M = p[o], M[o]; c0 = p.mean(0); f = 10**(-.16*(M - M[0])); f /= f.sum(); i = g.choice(7, N, p=f)
    a = np.array([.35, .8, .45]); a /= np.linalg.norm(a); t = np.abs(g.standard_normal(N))*.55 + .08; d = g.standard_normal((N, 3))*.35 + a*g.standard_normal(N)[:, None]
    q = p[i] + d*t[:, None]; R = .25 + 1.1*t; v = .13*np.exp(-t/.8); c = v[:, None]*np.array([.42, .66, 1.])
    if N > 192: v = v*.17; c = v[:, None]*np.array([.24, .48, 1.]); return 'Pléiades', c0, q - c0, R*.8, c, .8*v, 0., t > .8
    return 'Pléiades', c0, *coder(q - c0, R, c, .35*v), 0.
def toutes(fichier, etoiles):
    nebs, bruit, nb = apercu.lire_nebuleuses(fichier); g = np.random.default_rng(2027)
    return [pleiades(etoiles, g)] + [une(n, bruit, g) for n in nebs if n['nom'] not in SANS]
# ---- r34 : la version riche
VOILE, GRAND = 130, (1.6, 2.8)                       # les 150 premières taches : grandes et lisses (4 premières volutes), le gaz diffus ; les autres : le détail
FIN = {'Dentelles du Cygne': 2.6}                    # la plus petite tache (écart type, sur 256) ; ailleurs, selon la surface de la nébuleuse
def h32(x): x = x.astype(np.uint32); x ^= x >> 16; x *= np.uint32(0x7feb352d); x ^= x >> 15; x *= np.uint32(0x846ca68b); return x ^ x >> 16
def lisse(x, y, g):                                 # le bruit de visuel3d.inc (v3_bruit)
    i, j = np.floor(x), np.floor(y); fx, fy = x - i, y - j; fx, fy = fx*fx*(3 - 2*fx), fy*fy*(3 - 2*fy); i, j = i.astype(np.int64), j.astype(np.int64)
    c = [(h32((((i + a)*7919) & 0xffffffff) ^ h32((j + b + g) & 0xffffffff).astype(np.int64)) >> 16)/65536. for b in (0, 1) for a in (0, 1)]
    return (c[0] + (c[1] - c[0])*fx)*(1 - fy) + (c[2] + (c[3] - c[2])*fx)*fy
TEX = 4.                                            # lumière d'un texel blanc (GAZ_TEX dans gaz.c et Gaz.swift)
def textures(C=256):                                # 16 volutes, au bord déchiqueté : les 4 premières lisses (gaz diffus), 12 fouillées ; racine de la lumière
    t = (np.arange(C) + .5)*2/C - 1; x, y = np.meshgrid(t*1.02, t*1.02); L = []
    for q in range(16):
        g = 100*(q + 1); d = np.maximum(1 - x*x - y*y, 0); w = d**4
        u = x + 1.*(lisse(x*1.5, y*1.5, g) - .5) + .4*(lisse(x*3.7, y*3.7, g + 3) - .5); v = y + 1.*(lisse(x*1.5, y*1.5, g + 7) - .5) + .4*(lisse(x*3.7, y*3.7, g + 5) - .5)
        n, a, p, m = 0, .5, 1.9, 0
        for k in range(7): c = lisse(u*p, v*p, g + 20 + k); n = n + a*np.maximum(1 - 1.7*np.abs(2*c - 1), 0)**2; m = m + a*c*.62; a *= .62; p *= 2.03      # n : filaments ; m : masses
        b = np.maximum(1 - 1.05*(u*u + v*v), 0); r = np.clip((b*1.15 + 1.5*m - .95)/.75, 0, 1); r = r*r*(3 - 2*r)
        o = d*b**1.5*(r*(.38 + 1.05*n)**2 if q >= 4 else .45 + 1.2*n); o = o*w.sum()/o.sum(); L.append(np.sqrt(np.clip(o/TEX, 0, 1)))
    return (np.concatenate([np.concatenate(L[4*i:4*i + 4], 1) for i in range(4)])*255 + .5).astype(np.uint8)
def charbon(g):                                     # le Sac à Charbon : un vrai nuage sombre (r34) ; forme inventée : une marche au hasard en grappes
    p = np.zeros((640, 3)); r = np.zeros(640)
    for i in range(1, 640): j = int(g.integers(0, i)); r[i] = 2.6*g.random()**1.5 + .5; p[i] = p[j] + g.standard_normal(3)*np.array([1.5, 1.5, 1.1])*(.35 + r[i]*.45); p[i] *= min(1, 9/np.linalg.norm(p[i]))
    R = .7 + .75*r; return 'Sac à Charbon', np.array([99.6, -154.7, 1.2]), p - p.mean(0), R, np.full((640, 3), .0004)*[1.3, 1., .8], np.full(640, .16), 0., r > 1.6
def hd(fichier, ciel, sortie):
    from multiprocessing import Pool
    k = apercu.decoder_v3(apercu.lire(ciel)['v3']); p = k['p'].astype(float); m = k['k']; s = ((m >> 31) == 0) & (np.sqrt(((p - np.array([-121.5, 28.85, -54.19]))**2).sum(1)) < 6); M = (m & 0xFFFF)/1000. - 20.; s &= M < .5
    g = np.random.default_rng(2027); _, *P7 = pleiades((p[s], M[s]), g, 640)
    with Pool(2) as P: L = [('Pléiades', *P7), charbon(g)] + P.map(_hd, [(fichier, i) for i in range(18)], chunksize=1)
    L = [l for l in L if l]; ok, j = cv2.imencode('.jpg', cv2.merge([textures()]*3), [cv2.IMWRITE_JPEG_QUALITY, 90]); e = t = b''
    for nom, c0, q, R, c, a, ec, lisses in L:
        Rn, C = float(np.abs(q).max()), float(c.max()); o = np.argsort(-(np.maximum(c.max(1), .1*a)*R*R*(1 + 2*lisses))); z = np.zeros(640, dtype=[('p', '<i2', 3), ('r', '<u2'), ('c', 'u1', 3), ('a', 'u1')])
        z['p'] = np.round(q[o]/Rn*32767); z['r'] = np.clip(np.round(R[o]/Rn*65535), 1, 65535); z['c'] = np.round(np.sqrt(c[o]/C)*255); z['a'] = np.clip(np.round(a[o]*127), 0, 127)*2 + lisses[o]
        e += nom.encode()[:47].ljust(48, b'\0') + struct.pack('<5f', *c0, Rn, C) + bytes(12); t += z.tobytes(); print('%-34s R %6.2f pc, écart %.3f' % (nom, Rn, ec))
    pos = 32 + len(e) + len(t); open(sortie, 'wb').write(struct.pack('<4s5I', b'GVGZ', 1, len(L), 640, pos, len(j)) + bytes(8) + e + t + j.tobytes()); print(sortie, pos + len(j), 'octets')
def _hd(x):
    nebs, bruit, nb = apercu.lire_nebuleuses(x[0]); n = nebs[x[1]]; return None if n['nom'] in SANS else une(n, bruit, np.random.default_rng(2027 + x[1]), True)
def octets(l): return b''.join(struct.pack('<4f', *c, R) + b.tobytes() for _, c, R, b, _ in l)
if __name__ == '__main__' and sys.argv[1] == '--hd': hd(*sys.argv[2:5])
elif __name__ == '__main__':
    nebs, bruit, nb = apercu.lire_nebuleuses(sys.argv[1]); g = np.random.default_rng(2027); L = []
    for n in nebs:
        if n['nom'] in SANS: continue
        nom, c, R, b, e = une(n, bruit, g); print('%-34s R %6.2f pc, écart %.3f' % (nom, R, e)); v = []
        p = b[:, :3].view(np.int8)/127.; r = b[:, 3]/255.; t = np.linspace(-1.1, 1.1, 256)
        for ax in ((n['est'], n['nord']), (n['visee'], n['nord'])):                # de face, de côté
            x, y = p @ ax[0], p @ ax[1]; o = np.zeros((256, 256, 3))
            for i in np.argsort(-(p @ (n['visee'] if ax[0] is n['est'] else -n['est']))):
                d = ((t[None] - x[i])**2 + (t[:, None] - y[i])**2)/r[i]**2; k = np.maximum(1 - d, 0)**4; o = b[i, 4:7]/255.*k[..., None] + o*(1 - b[i, 7]/255.*k[..., None])
            v.append(o[::-1, ::-1])
        L.append(np.concatenate(v))
    while len(L) % 9: L.append(L[0]*0)
    cv2.imwrite(sys.argv[2], (np.clip(np.concatenate([np.concatenate(L[i:i+9], 1) for i in range(0, len(L), 9)]), 0, 1)[..., ::-1]*255).astype('u1'))
