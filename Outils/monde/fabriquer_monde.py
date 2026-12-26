#!/usr/bin/env python3
# Gaia r32 — fabrique Portable/Monde.bin : les mesures dont monde.c tire le monde calculé (docs/manual.txt § 12).
# Usage : python3 Outils/monde/fabriquer_monde.py Donnees/ciel.bin Portable/GaiaPetit.bin amas.tsv Portable/Monde.bin
#   ciel.bin : les étoiles de Gaia DR4 (jeu MEDIUM) ; GaiaPetit.bin : la carte de l'ESA (1024 x 512) et la table des couleurs ;
#   amas.tsv : catalogue d'amas de Hunt et Reffert 2024 (A&A 686, A42), par VizieR :
#   curl -L -o amas.tsv "https://vizier.cfa.harvard.edu/viz-bin/asu-tsv?-source=J/A%2BA/686/A42/clusters&-out.max=unlimited&-out=Type,N,CMDCl50,dist50,r50pc,logAge50,MassJ"
# Contenu (petit-boutiste) : « GVMD », version, taille, CRC-32 de la suite, largeur et hauteur du guide, étoiles vraies, bulles, réservé
#   (64 octets), dont les 6 empreintes attendues (étoiles et carte, monde entier puis petit ; nébuleuses, entier puis petit), nombre de nébuleuses, de taches ; couleurs 256 x 3 flottants ; densités cumulées 3 x 51 flottants ; couleurs 3 x 50 x 8 octets ; quantiles des amas
#   5 x 9 flottants ; bulles (x, y, z, rayon, magnitude absolue) ; guide ; étoiles (longitude, latitude, distance, M, couleur : 8 octets) ;
#   nébuleuses (nebules.py : centre et rayon, 4 flottants, puis les taches de 8 octets).
import sys, os, struct, ctypes, subprocess, tempfile, zlib
import numpy as np, cv2
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI)); P = os.path.join(ICI, '..', '..', 'Portable')
import apercu, nebules
MAG_VRAIES = 6.0
BULLES = [  # lieux du voyage de Gaia Mac OS 9 : rayon (pc), magnitude absolue jusqu'à laquelle les vraies étoiles y sont toutes
    ('Soleil', (0, 0, 0), 12.0, 11.0), ('Pleiades', (-121.5, 28.85, -54.19), 12.0, 7.0), ('Hyades', (-43.5, 0.0, -17.9), 12.0, 8.0),
    ("nebuleuse d'Orion", (-333.0, -200.0, -137.0), 25.0, 4.0)]
ciel, petit, tsv, sortie = sys.argv[1:5]; volumes = os.path.join(os.path.dirname(ciel), 'nebuleuses.bin')

# ---- les étoiles de DR4
k = apercu.decoder_v3(apercu.lire(ciel)['v3']); p = k['p'].astype(np.float64); k = k['k']; ok = (k >> 31) == 0
p = p[ok]; k = k[ok]; M = (k & 0xFFFF)/1000. - 20.; code = ((k >> 16) & 0xFF).astype(int); bv = code/255*2.4 - 0.4
r = np.hypot(p[:, 0], p[:, 1]); az = np.abs(p[:, 2]); d = np.sqrt(r*r + az*az)
bords = np.arange(-8, 17.01, .5); nb = len(bords) - 1
jeune = (bv < 0.30) & (M < 3.0) & (M > -9) | (M < -3.5)
def densite(s):                                     # cylindres où le catalogue est complet
    o = np.zeros(nb)
    for i in range(nb):
        m = bords[i]; R, Z = (500., 60.) if m < 3.5 else (200., 60.) if m < 6 else (80., 50.) if m < 8.5 else (35., 30.) if m < 11 else (18., 15.)
        o[i] = (s & (M >= m) & (M < m + .5) & (r < R) & (az < Z)).sum()/(np.pi*R*R*2*Z)
    return o
dj, dv = densite(jeune), densite(~jeune)
PHI = [(8, .0035), (9, .0042), (10, .0065), (11, .0085), (12, .0095), (13, .0085), (14, .0070), (15, .0060), (17, .0045)]   # naines rouges : littérature (r23)
for i in range(nb):
    m = bords[i] + .25
    if m > 8: dv[i] = max(dv[i], np.interp(m, [a for a, _ in PHI], [b for _, b in PHI])*.5)
    if dj[i] == 0 and m < -5: dj[i] = 2e-9*10**(.25*(m + 8))
de = dv*.06*np.where(bords[:-1] < 3.2, .35, 1)      # épaisse : vieille, 6 %, tournant vers M = 3,5
def couleurs(s):
    q = np.zeros((nb, 8), np.uint8)
    for i in range(nb):
        t = s & (M >= bords[i]) & (M < bords[i] + .5)
        if t.sum() >= 8: q[i] = np.clip(np.percentile(code[t], np.arange(6.25, 100, 12.5)), 0, 255)
        elif i: q[i] = q[i-1]
    for i in range(nb-2, -1, -1):
        if not q[i].any(): q[i] = q[i+1]
    return q
pres = d < 600
tables = np.concatenate([np.concatenate([[0], np.cumsum(x)]) for x in (dj, dv, de)]).astype('<f4').tobytes()
tables += couleurs(jeune & pres).tobytes() + couleurs(~jeune & pres).tobytes() + couleurs((az > 900) & (r < 900) & (M < 9)).tobytes()

# ---- les amas
L = [l.rstrip('\n').split('\t') for l in open(tsv) if not l.startswith('#') and l.strip()]; T = {n.strip(): i for i, n in enumerate(L[0])}; L = L[3:]
col = lambda n: np.array([float(l[T[n]]) if l[T[n]].strip() else np.nan for l in L])
ty = np.array([l[T['Type']].strip() for l in L]); bon = col('CMDCl50') > .5; da = col('dist50')
ouv, grp = (ty == 'o') & bon & (da < 1500), (ty == 'm') & bon & (da < 600)
q9 = lambda n, s: np.nanpercentile(col(n)[s], np.r_[2, np.arange(12.5, 90, 12.5), 98]).astype('<f4')
tables += b''.join(x.tobytes() for x in (q9('logAge50', ouv), q9('r50pc', ouv), q9('MassJ', ouv), q9('r50pc', grp), q9('MassJ', grp)))
print('amas : âge', q9('logAge50', ouv).round(2), 'rayon', q9('r50pc', ouv).round(1), 'masse', q9('MassJ', ouv).round(0))

# ---- les vraies
ma = M + 5*np.log10(np.maximum(d, 1e-3)/10); g = ma <= MAG_VRAIES
for nom, c, R, Ml in BULLES:
    s = (np.sqrt(((p - np.array(c))**2).sum(1)) < R) & (M <= Ml); print(f'{nom} : {int((s & ~g).sum())} étoiles de plus'); g |= s
i = np.where(g)[0]; i = i[np.argsort(ma[i])]; q = p[i]; dd = np.maximum(d[i], 1e-9)
v = np.zeros(len(i), dtype=[('l', '<u2'), ('b', '<u2'), ('d', '<u2'), ('m', 'u1'), ('c', 'u1')])
v['l'] = np.round(np.arctan2(q[:, 1], q[:, 0])*65536/(2*np.pi)).astype(int) & 65535
v['b'] = np.clip(np.round((np.arcsin(np.clip(q[:, 2]/dd, -1, 1))/np.pi + .5)*65535), 0, 65535)
v['d'] = np.where(d[i] < .13, 0, np.clip(np.round((np.log2(dd) + 3)*3640), 1, 65535)); v['m'] = np.clip(np.round((M[i] + 14)*8), 0, 255); v['c'] = code[i]
print(len(v), 'étoiles vraies')
s = (np.sqrt(((p - np.array(BULLES[1][1]))**2).sum(1)) < 6) & (M < 0.5); NEB = nebules.toutes(volumes, (p[s], M[s]))      # r33
for nom, c, R, b, e in NEB: print(f'{nom} : centre {np.round(c, 1)}, rayon {R:.2f} pc, écart {e:.3f}')
gp = open(petit, 'rb').read(); lut, oc = gp[struct.unpack_from('<I', gp, 20)[0]:][:3072], struct.unpack_from('<I', gp, 32)[0]
vrai = (np.frombuffer(gp, 'u1', 1024*512*3, oc).reshape(512, 1024, 3)/255.).astype(np.float32)**4
bulles = b''.join(struct.pack('<5f', *c, R, Ml) for _, c, R, Ml in BULLES)
def fichier(guide, emp=(0,)*6):
    gh, gw = guide.shape; s = struct.pack('<HHII8I', gw, gh, len(v), len(BULLES), *emp, len(NEB), nebules.N).ljust(48, b'\0') + lut + tables + bulles + guide.tobytes() + v.tobytes() + nebules.octets(NEB)
    return struct.pack('<4sIII', b'GVMD', 2, len(s) + 16, zlib.crc32(s)) + s

# ---- le guide : rapport entre la vraie carte et la carte calculée (sans guide), adouci, 24 pas par octave
t = tempfile.mkdtemp()
subprocess.check_call(['gcc', '-O2', '-ffp-contract=off', '-shared', '-fPIC', '-I' + P, ICI + '/pont.c', P + '/monde.c', P + '/maths.c', '-o', t + '/monde.so'])
so = ctypes.CDLL(t + '/monde.so')
def carte(b):
    o = np.zeros((512, 1024, 3), np.uint8); emp = (ctypes.c_uint32*6)(); e = so.pont_carte(b, ctypes.c_long(len(b)), o.ctypes.data_as(ctypes.c_void_p), emp); assert e == 0, e
    return (o/255.).astype(np.float32)**4, tuple(emp)
vide = np.zeros((0, 0), np.uint8); pur = carte(fichier(vide))[0]
doux = lambda a: cv2.GaussianBlur(np.concatenate([a[:, -64:], a, a[:, :64]], 1), (0, 0), 1.7)[:, 64:-64]
r2 = np.log2(doux(vrai[..., 1]) + 2e-4) - np.log2(doux(pur[..., 1]) + 2e-4)
guide = np.clip(np.round(128 + 24*cv2.resize(r2, (256, 128), interpolation=cv2.INTER_AREA)), 0, 255).astype('u1')
fin, emp = carte(fichier(guide)); b = fichier(guide, emp); open(sortie, 'wb').write(b); assert carte(b)[1] == emp
print('empreintes', ' '.join('%08x' % x for x in emp))
print(f'{sortie} : {len(b)} octets ({len(zlib.compress(b, 9))} une fois comprimés)')
if len(sys.argv) > 5: cv2.imwrite(sys.argv[5], np.concatenate([(x[130:382, :, ::-1]**.25*255).astype('u1') for x in (vrai, pur, fin)]))
