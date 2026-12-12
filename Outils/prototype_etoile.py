# GaiaVoyage 0.8 — essai, sur processeur, de l'étoile vue de près (même calcul que fsDisque) : lance le prototype C
# (gcc -O3 -o disque2 prototype_etoile.c -lm, dans le dossier courant) pour quelques étoiles et assemble les images.
import sys, numpy as np, subprocess, importlib.util
import os
spec = importlib.util.spec_from_file_location('pd', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'preparer_donnees.py'))
pd = importlib.util.module_from_spec(spec); spec.loader.exec_module(pd)
def surface(bv, sat=1.6, rougeur=0.5):
    i = int(np.clip(round((bv + 0.4)/2.4*255), 0, 255))
    c = np.array(pd.couleur_T(pd.bv_vers_T(-0.4 + 2.4*i/255.0)), float)[:3]
    x = np.clip((i - 170)/85, 0, 1); x = x*x*(3-2*x); s = sat*(1 + rougeur*x)*1.2
    lum = np.array([0.2126, 0.7152, 0.0722]); l = c @ lum
    d = np.maximum(l + s*(c - l), 0)
    r = min(max(rougeur*2, 0), 1)*x
    d[1] *= 1 - 0.55*r; d[2] *= 1 - 0.7*r
    return d/(d @ lum)
def masse_frac(m): return min(max(0.10*m**0.3986, 0.05), 0.40)
def etoile(nom, bv, masse, rayon, t, W=960, H=540, fond=0.3):
    col = surface(bv)
    taches = 1 if (0.45 < bv < 1.05 and rayon < 2.5) else 0
    rouge = float(np.clip((bv - 1.25)/0.45, 0, 1))
    palette = 0
    if taches: rouge, palette = 0.85, 1
    bleu = float(np.clip((0.55 - bv)/0.55, 0, 1))
    k = 1.8 if rayon > 300 else (4 if rayon > 15 else 12)
    limbe = 0.62 if bv > 1.0 else 0.45
    irr = 0.07 if rayon > 300 else (0.02 if rayon > 15 else 0)
    eclat = 2.0 if bv < 0.3 else (0.9 if bv > 1.6 else (1.0 if bv > 1.3 else (1.15 if taches else 1.6)))
    couronne = 1.0 if taches else (0.8 if rouge > 0 else (0.4 if bleu > 0.5 else 0.7))
    lueur = 1.0 + 0.6*bleu
    flare = 0.25 + 0.6*bleu
    args = ['./disque2', f'{nom}.ppm', str(W), str(H), str(masse_frac(masse)), str(t), str(taches), str(rouge), str(couronne),
            str(lueur), str(k), str(limbe), str(irr), *map(str, col), str(eclat), str(flare), str(bleu), '0.37', '2', str(fond), str(palette)]
    subprocess.run(args, check=True)
    return f'{nom}.ppm'
if __name__ == '__main__':
    from PIL import Image
    l = [etoile('soleil', 0.65, 1.0, 1.0, 12), etoile('betelgeuse', 1.85, 16.5, 764, 12), etoile('aldebaran', 1.54, 1.16, 44.1, 12),
         etoile('sirius', 0.0, 2.06, 1.71, 12), etoile('soleil_cme', 0.65, 1.0, 1.0, 1.5), etoile('rigel', -0.03, 21, 78.9, 30)]
    w = Image.new('RGB', (960*2, 540*3))
    for i, f in enumerate(l): w.paste(Image.open(f), ((i % 2)*960, (i//2)*540))
    w.save('/tmp/etoiles08.jpg', quality=88)
