#!/usr/bin/env python3
# GaiaVoyage — fabrique les trois jeux publiés : TEST.dataset, MINIMAL.dataset, MEDIUM.dataset (format GVDS, voir
# faire_dataset.py). Rien n'est reconverti : MEDIUM reprend les fichiers de Donnees/ tels quels ; MINIMAL = catalogue
# réduit par reduire_ciel.py + cartes du ciel à demi-définition ; TEST = GaiaPetit.bin (Mac OS 9).
# Usage : python3 -I fabriquer_datasets.py Donnees destinations.txt Portable/GaiaPetit.bin SORTIE [--revision N]
# Contrôle à la fin : CRC de chaque entrée, et ciel/nebuleuses de MEDIUM identiques octet pour octet aux fichiers.
import sys, os, subprocess, argparse, tempfile, filecmp
from PIL import Image
Image.MAX_IMAGE_PIXELS = None
ici = os.path.dirname(os.path.abspath(__file__))
fd = os.path.join(ici, 'faire_dataset.py')

def lancer(*a): subprocess.run([sys.executable, '-I', *a], check=True)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('donnees'); ap.add_argument('destinations'); ap.add_argument('petit'); ap.add_argument('sortie')
    ap.add_argument('--revision', type=int, default=1)
    a = ap.parse_args(); D = a.donnees; os.makedirs(a.sortie, exist_ok=True)
    r = str(a.revision)
    communs = lambda d, cielbin, sky_webp, sky_png: [
        f'ciel=ciel-5={cielbin}', f'nebuleuses=neb-3={d}/nebuleuses.bin', f'voie_lactee=webp={sky_webp}',
        f'voie_lactee_png=png={sky_png}', f'halpha=png={d}/halpha.png', f'centre_galactique=jpeg={d}/centre_galactique.jpg',
        f'centre_galactique_txt=texte={d}/centre_galactique.txt']
    # MEDIUM
    med = os.path.join(a.sortie, 'MEDIUM.dataset')
    lancer(fd, 'faire', med, '--nom', 'MEDIUM', '--revision', r,
           *communs(D, f'{D}/ciel.bin', f'{D}/voie_lactee.webp', f'{D}/voie_lactee.png'))
    # MINIMAL
    with tempfile.TemporaryDirectory() as t:
        lancer(os.path.join(ici, 'reduire_ciel.py'), f'{D}/ciel.bin', a.destinations, f'{t}/ciel.bin')
        im = Image.open(f'{D}/voie_lactee.png').convert('RGB')
        im = im.resize((im.width // 2, im.height // 2), Image.LANCZOS)
        im.save(f'{t}/vl.webp', quality=90, method=6); im.save(f'{t}/vl.png')
        mini = os.path.join(a.sortie, 'MINIMAL.dataset')
        lancer(fd, 'faire', mini, '--nom', 'MINIMAL', '--revision', r, *communs(D, f'{t}/ciel.bin', f'{t}/vl.webp', f'{t}/vl.png'))
    # TEST
    test = os.path.join(a.sortie, 'TEST.dataset')
    lancer(fd, 'faire', test, '--nom', 'TEST', '--revision', r, f'petit=petit-1={a.petit}')
    # contrôles
    for f in (test, mini, med): lancer(fd, 'lister', f, '--verifier')
    with tempfile.TemporaryDirectory() as t:
        for e, src in (('ciel', 'ciel.bin'), ('nebuleuses', 'nebuleuses.bin')):
            lancer(fd, 'extraire', med, e, f'{t}/{e}')
            assert filecmp.cmp(f'{t}/{e}', f'{D}/{src}', shallow=False), f'MEDIUM : {e} différent de {src}'
        lancer(fd, 'extraire', test, 'petit', f'{t}/petit')
        assert filecmp.cmp(f'{t}/petit', a.petit, shallow=False), 'TEST : petit différent'
    print('contrôles ok : MEDIUM et TEST reprennent les fichiers octet pour octet')

if __name__ == '__main__': main()
