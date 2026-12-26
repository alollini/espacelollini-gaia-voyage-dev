# Monde calculé (prototype) : la carte du ciel calculée (monde_ciel.c) comparée à la vraie (GaiaPetit.bin), échelle par échelle.
# Usage : python3 Outils/monde/ciel.py Portable/GaiaPetit.bin DOSSIER   (gcc ; numpy, opencv) -> DOSSIER/ciel.png, carte.raw
# Rangées : vraie, calculée, calculée et guidée par une table de 64 x 32 octets, puis de 256 x 128 (16 Ko une fois comprimée).
import sys, os, struct, ctypes, subprocess
import numpy as np, cv2
ICI = os.path.dirname(os.path.abspath(__file__)); P = os.path.join(ICI, '..', '..', 'Portable'); S = sys.argv[2]
subprocess.check_call(['gcc', '-O2', '-fopenmp', '-ffp-contract=off', '-w', '-shared', '-fPIC', '-I' + P, ICI + '/monde_ciel.c', P + '/maths.c', '-o', S + '/ciel.so', '-lm'])
L = ctypes.CDLL(S + '/ciel.so'); F = ctypes.POINTER(ctypes.c_float)
def carte(q, W, H, g=1):
    q = np.asarray(q, np.float32); o = np.zeros((H, W, 3), np.float32)
    L.monde_carte(q.ctypes.data_as(F), W, H, g, None, 0, 0, o.ctypes.data_as(F)); return o
b = open(sys.argv[1], 'rb').read(); R = (np.frombuffer(b, 'u1', 1024*512*3, struct.unpack_from('<I', b, 32)[0]).reshape(512, 1024, 3)/255.).astype(np.float32)**4
def stats(lin,nom):
    g=np.log(np.maximum(lin[...,1],1e-6)); lat=90-180*(np.arange(512)+.5)/512
    out=[]
    for lo,hi in ((0,5),(5,12),(12,25),(25,60)):
        m=(abs(lat)>=lo)&(abs(lat)<hi); a=g.copy(); bandes=[]
        for s in (1,2,4,8,16,32):
            f=cv2.GaussianBlur(np.concatenate([a[:,-128:],a,a[:,:128]],1),(0,0),s)[:,128:-128]; d=(a-f)[m]; bandes.append(d.std()); a=f
        out.append(bandes); print('%s |b| %2d-%2d  log moyen %.2f  bandes (0,35 0,7 1,4 2,8 5,6 11 deg) %s'%(nom,lo,hi,g[m].mean(),np.round(bandes,3)))
    return np.array(out)
def guide(m,gw,gh,sig):
    # rapport reel / calcule, lisse, en octets : g = 128 + 24 log2(rapport)
    f=lambda a:cv2.GaussianBlur(np.concatenate([a[:,-64:],a,a[:,:64]],1),(0,0),sig)[:,64:-64]
    r=np.log2(f(R[...,1])+2e-4)-np.log2(f(m[...,1])+2e-4)
    r2=[np.log2(f(R[...,c])+2e-4)-np.log2(f(m[...,c])+2e-4)-r for c in (0,2)]
    g=np.clip(np.round(128+24*cv2.resize(r,(gw,gh),interpolation=cv2.INTER_AREA)),0,255).astype('u1')
    return g
def appliquer(m,g,kr=.92,kb=1.04):
    h=(g.astype(np.float32)-128)/24; W=1024; gw=g.shape[1]
    h=np.concatenate([h[:,-2:],h,h[:,:2]],1); H=cv2.resize(h,(W*(gw+4)//gw,512),interpolation=cv2.INTER_CUBIC)[:,2*W//gw:2*W//gw+W]
    return m*np.stack([2**(H*kr),2**H,2**(H*kb)],-1)
m = carte([float(x) for x in open(ICI + '/reglages_ciel.txt').read().split()], 1024, 512); stats(R, 'vraie'); stats(m, 'calculée'); ims = [R, m]
for gw, gh, sig in ((64, 32, 6), (256, 128, 1.7)): ims.append(appliquer(m, guide(m, gw, gh, sig))); stats(ims[-1], 'guidée %d x %d' % (gw, gh))
cv2.imwrite(S + '/ciel.png', np.concatenate([(np.clip(x, 0, 1)[130:382, :, ::-1]**.25*255).astype('u1') for x in ims]))
np.clip(np.round(np.clip(ims[-1], 0, 1)**.25*255), 0, 255).astype('u1').tofile(S + '/carte.raw')
