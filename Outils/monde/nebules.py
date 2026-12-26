# Gaia r33 — les nébuleuses du monde calculé : chaque photo en volume de Donnees/nebuleuses.bin (preparer_nebuleuses.py) résumée en N
# taches rondes placées dans l'espace, 8 octets chacune : x y z (signés, 127 = rayon R de la nébuleuse, axes galactiques), rayon de la
# tache (255 = R), rouge, vert, bleu (tons d'écran), opacité. Position sur le ciel, taille et couleur : ajustées à la photo (ajuster.c) ; profondeur : tirée du modèle de forme (cuvette ou coquille). Ajouter : les Pléiades, d'après leurs vraies étoiles.
# Essai : python3 Outils/monde/nebules.py Donnees/nebuleuses.bin planche.png
import sys, os, struct, ctypes, subprocess, tempfile
import numpy as np, cv2
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))
import apercu
_so = tempfile.mkdtemp() + '/ajuster.so'; subprocess.check_call(['gcc', '-O3', '-march=native', '-ffast-math', '-w', '-shared', '-fPIC', ICI + '/ajuster.c', '-o', _so, '-lm'])
C = ctypes.CDLL(_so); C.ajuster.restype = ctypes.c_float
N, G = 184, 128                                     # taches par nébuleuse ; côté de la photo réduite
SANS = ('Sac à Charbon',)                           # nuage d'attente, inventé
SIGMA = 0.3536                                      # tache (1 - d²)^4 de rayon 1, dessinée par Gaia : écart type de la gaussienne voisine
def tons(im, k=7., haut=.62, gris=.16):             # lumière -> ton d'écran : étirement des photos du ciel, un peu moins criard qu'elles
    t = np.clip(np.arcsinh(k*im/np.quantile(im.max(-1), .997))/np.arcsinh(k), 0, 1); return haut*(t*(1 - gris) + gris*t.mean(-1, keepdims=True)*1.3)
def ajuster(U, g, n=N, tours=900):                  # U : (G, G, 3), à approcher par une somme de gaussiennes ; positions en pixels
    m = U.max(-1); p = m.ravel()**.75 + 1e-6; p /= p.sum(); i = g.choice(G*G, n, p=p)
    s0 = np.sqrt((m > .08).sum()/np.pi)*np.sqrt(192/n)**.7; ls = np.log(np.clip(s0*g.choice([.09, .14, .22, .34], n, p=[.35, .35, .2, .1]), 3.0, 26))
    x, y = (i % G) + g.random(n), (i // G) + g.random(n); c = np.log(np.expm1(np.maximum(U.reshape(-1, 3)[i]*.35, .004))); c[:, 0] = c.max(1)
    P = np.stack([x, y, ls, *c.T], 1).astype(np.float32).copy(); f = lambda a: a.astype(np.float32).copy(order='C'); u, h = f(U), f(cv2.GaussianBlur(U, (0, 0), 2.5)); e = C.ajuster(u.ctypes.data_as(ctypes.c_void_p), h.ctypes.data_as(ctypes.c_void_p), G, n,
        P.ctypes.data_as(ctypes.c_void_p), tours, ctypes.c_float(np.log(3.0)), ctypes.c_float(np.log(26)))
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
def une(n, bruit, g):
    im = n['mips'][0]; T = tons(im); m = T.max(-1); j, i = np.where(cv2.blur(m, (9, 9)) > .06); L = max(np.ptp(i), np.ptp(j))/2 + 12   # la partie utile
    ci, cj = (i.min() + i.max())/2, (j.min() + j.max())/2; A = np.float32([[G/(2*L), 0, G/2 - ci*G/(2*L)], [0, G/(2*L), G/2 - cj*G/(2*L)]])
    f = max(1, int(2*L/G)) | 1; U = -np.log(1 - np.clip(cv2.warpAffine(cv2.blur(T, (f, f)), A, (G, G), flags=cv2.INTER_LINEAR), 0, .95))
    x, y, s, u, e = ajuster(U, g); w = n['bmax'][:2] - n['bmin'][:2]; k = 2*L/G/im.shape[0]
    X = n['bmin'][0] + ((ci - L)/im.shape[1] + x*k)*w[0]; Y = n['bmin'][1] + ((cj - L)/im.shape[0] + y*k)*w[1]; R = s*k*w[0]/SIGMA
    z = profondeur(n, bruit, X, Y, g); p = X[:, None]*n['est'] + Y[:, None]*n['nord'] + z[:, None]*n['visee']; c = 1 - np.exp(-u)
    m = p.mean(0); return n['nom'], n['centre'] + m, *coder(p - m, R, c, .6*c.max(1)), e
def pleiades(etoiles, g):                           # etoiles : (positions pc, magnitudes absolues) de l'amas ; voiles bleus autour des 7 plus vives, étirés
    p, M = etoiles; o = np.argsort(M)[:7]; p, M = p[o], M[o]; c0 = p.mean(0); f = 10**(-.16*(M - M[0])); f /= f.sum(); i = g.choice(7, N, p=f)
    a = np.array([.35, .8, .45]); a /= np.linalg.norm(a); t = np.abs(g.standard_normal(N))*.55 + .08; d = g.standard_normal((N, 3))*.35 + a*g.standard_normal(N)[:, None]
    q = p[i] + d*t[:, None]; R = .25 + 1.1*t; v = .13*np.exp(-t/.8); c = v[:, None]*np.array([.42, .66, 1.]); return 'Pléiades', c0, *coder(q - c0, R, c, .35*v), 0.
def toutes(fichier, etoiles):
    nebs, bruit, nb = apercu.lire_nebuleuses(fichier); g = np.random.default_rng(2027)
    return [pleiades(etoiles, g)] + [une(n, bruit, g) for n in nebs if n['nom'] not in SANS]
def octets(l): return b''.join(struct.pack('<4f', *c, R) + b.tobytes() for _, c, R, b, _ in l)
if __name__ == '__main__':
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
