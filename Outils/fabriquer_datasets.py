#!/usr/bin/env python3
# GaiaVoyage — fabrique les trois jeux publiés : TEST.dataset, MINIMAL.dataset, MEDIUM.dataset (format GVDS, voir
# faire_dataset.py). MEDIUM reprend les fichiers de Donnees/ ; MINIMAL = catalogue réduit par reduire_ciel.py + cartes
# du ciel à demi-définition ; TEST = GaiaPetit.bin (lu par GaiaBench, Mac OS 9) + un très petit catalogue et un ciel au quart (pour que
# GaiaVoyage l'accepte aussi sur une machine très lente).
# Usage : python3 -I fabriquer_datasets.py Donnees destinations.txt Portable/GaiaPetit.bin SORTIE [--revision N]
#
# Révision 2 (r23) : chaque jeu porte ses règles (entrée « regles », texte ASCII « cle = valeur ») :
#   cadence_max            plafond d'images par seconde (0 = pas de plafond) ; r40 : encore écrit (les jeux ne changent pas), mais les programmes ne le suivent plus
#   halo_bv, halo_absolue, halo_mag
#                          une étoile a ses halos si elle est plus bleue que halo_bv (indice B-V), OU plus lumineuse
#                          que halo_absolue (magnitude absolue), OU plus brillante à l'écran que halo_mag (magnitude
#                          vue de la caméra) ; l'étoile visée les garde toujours
#   complement             densité du complément procédural (1 = la densité réelle)
#   complement_mag, complement_soleil_pc, complement_absolue, complement_bulle_pc, bulle = x y z (pc, galactique)
#                          ce que le catalogue du jeu a gardé de Gaia DR4 (règles de reduire_ciel.py) : le complément
#                          ne recrée pas ces étoiles-là, il comble le reste
# et la table de luminosité du complément est celle de preparer_donnees.fonction_luminosite_r23 (étoiles de toutes
# les couleurs, géantes comprises) : dans MEDIUM, ciel.bin est repris tel quel à cette table et à la densité près.
# Contrôle à la fin : CRC de chaque entrée ; MEDIUM : ciel identique à ciel.bin hors table, nebuleuses identique.
import sys, os, subprocess, argparse, tempfile, filecmp, shutil, struct
ici = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, ici)
fd = os.path.join(ici, 'faire_dataset.py')

REGLES = {
    'TEST':    dict(cadence_max=0, halo_bv=-9, halo_absolue=-99, halo_mag=-99, complement=0.3,
                    complement_mag=6.5, complement_soleil_pc=20, complement_absolue=-5, complement_bulle_pc=8),
    'MINIMAL': dict(cadence_max=60, halo_bv=0.15, halo_absolue=-99, halo_mag=3, complement=0.5,
                    complement_mag=9, complement_soleil_pc=60, complement_absolue=-4, complement_bulle_pc=25),
    'MEDIUM':  dict(cadence_max=30, halo_bv=0.85, halo_absolue=-99, halo_mag=3, complement=1,
                    complement_mag=99, complement_soleil_pc=0, complement_absolue=-99, complement_bulle_pc=0),
    # ENORME : fabriqué à part (Outils/enorme.sh, sur la machine d'Alex), pas par ce script
    'ENORME':  dict(cadence_max=30, halo_bv=1.4, halo_absolue=7, halo_mag=3, complement=1,
                    complement_mag=99, complement_soleil_pc=0, complement_absolue=-99, complement_bulle_pc=0),
}

def lancer(*a): subprocess.run([sys.executable, '-I', *a], check=True)

def ecrire_regles(chemin, nom, bulles):
    r = REGLES[nom]
    with open(chemin, 'w', encoding='ascii', newline='\n') as f:
        f.write(f'# GaiaVoyage - regles du jeu de donnees {nom} (cle = valeur ; voir Outils/fabriquer_datasets.py)\n')
        for k, v in r.items(): f.write(f'{k} = {v:g}\n')
        if r['complement_bulle_pc'] > 0:
            for _, q in bulles: f.write('bulle = %.2f %.2f %.2f\n' % tuple(q))

def reduire(D, dest, sortie, nom):
    r = REGLES[nom]
    lancer(os.path.join(ici, 'reduire_ciel.py'), f'{D}/ciel.bin', dest, sortie, '--mag', str(r['complement_mag']),
           '--soleil', str(r['complement_soleil_pc']), '--absolue', str(r['complement_absolue']),
           '--bulle', str(r['complement_bulle_pc']))

def table_r23(src, dst):                 # ciel.bin tel quel, avec la table de luminosité r23 et sa densité
    import preparer_donnees as pd
    fdl, rho, f_nb = pd.fonction_luminosite_r23()
    shutil.copyfile(src, dst)
    with open(dst, 'r+b') as f:
        e = f.read(128); o_fdl = struct.unpack_from('<I', e, 28)[0]
        assert e[:4] == b'GVOY' and struct.unpack_from('<I', e, 4)[0] == 5
        f.seek(32); f.write(struct.pack('<ff', rho, f_nb))
        f.seek(o_fdl); f.write(fdl.tobytes())
    return o_fdl

def carte(D, t, diviseur):
    from PIL import Image; Image.MAX_IMAGE_PIXELS = None
    im = Image.open(f'{D}/voie_lactee.png').convert('RGB')
    im = im.resize((im.width // diviseur, im.height // diviseur), Image.LANCZOS)
    im.save(f'{t}/vl.webp', quality=90, method=6); im.save(f'{t}/vl.png')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('donnees'); ap.add_argument('destinations'); ap.add_argument('petit'); ap.add_argument('sortie')
    ap.add_argument('--revision', type=int, default=2)
    a = ap.parse_args(); D = a.donnees; os.makedirs(a.sortie, exist_ok=True)
    r = str(a.revision)
    import reduire_ciel
    bulles = reduire_ciel.destinations(a.destinations)
    ciel_et_cartes = lambda cielbin, sky_webp, sky_png, regles: [
        f'regles=texte={regles}', f'ciel=ciel-5={cielbin}', f'voie_lactee=webp={sky_webp}', f'voie_lactee_png=png={sky_png}']
    reste = [f'nebuleuses=neb-3={D}/nebuleuses.bin', f'halpha=png={D}/halpha.png',
             f'centre_galactique=jpeg={D}/centre_galactique.jpg', f'centre_galactique_txt=texte={D}/centre_galactique.txt']
    med = os.path.join(a.sortie, 'MEDIUM.dataset'); mini = os.path.join(a.sortie, 'MINIMAL.dataset')
    test = os.path.join(a.sortie, 'TEST.dataset')
    with tempfile.TemporaryDirectory() as t:
        # MEDIUM
        o_fdl = table_r23(f'{D}/ciel.bin', f'{t}/ciel.bin'); ecrire_regles(f'{t}/regles.txt', 'MEDIUM', bulles)
        lancer(fd, 'faire', med, '--nom', 'MEDIUM', '--revision', r,
               *ciel_et_cartes(f'{t}/ciel.bin', f'{D}/voie_lactee.webp', f'{D}/voie_lactee.png', f'{t}/regles.txt'), *reste)
        # MINIMAL
        # r28 : le ciel de MEDIUM (4 000 x 2 000), au lieu de la moitié (« moutonné » à 1 080 lignes) : la carte est lue une fois par
        # pixel quelle que soit sa taille, donc sans effet sur la vitesse ; + 5,7 Mo. La version « donnees-2 » garde l'ancien.
        reduire(D, a.destinations, f'{t}/ciel.bin', 'MINIMAL'); ecrire_regles(f'{t}/regles.txt', 'MINIMAL', bulles)
        lancer(fd, 'faire', mini, '--nom', 'MINIMAL', '--revision', r,
               *ciel_et_cartes(f'{t}/ciel.bin', f'{D}/voie_lactee.webp', f'{D}/voie_lactee.png', f'{t}/regles.txt'), *reste)
        # TEST : « petit » d'abord (GaiaBench, sous Mac OS 9, ne lit que lui)
        reduire(D, a.destinations, f'{t}/ciel.bin', 'TEST'); carte(D, t, 4); ecrire_regles(f'{t}/regles.txt', 'TEST', bulles)
        lancer(fd, 'faire', test, '--nom', 'TEST', '--revision', r, f'petit=petit-1={a.petit}',
               *ciel_et_cartes(f'{t}/ciel.bin', f'{t}/vl.webp', f'{t}/vl.png', f'{t}/regles.txt'))
        # contrôles
        for f in (test, mini, med): lancer(fd, 'lister', f, '--verifier')
        lancer(fd, 'extraire', med, 'ciel', f'{t}/c'); lancer(fd, 'extraire', med, 'nebuleuses', f'{t}/n')
        x = bytearray(open(f'{t}/c', 'rb').read()); y = bytearray(open(f'{D}/ciel.bin', 'rb').read())
        for b in (x, y): b[32:40] = bytes(8); b[o_fdl:o_fdl + 1024] = bytes(1024)
        assert x == y, 'MEDIUM : ciel différent de ciel.bin hors table de luminosité'
        assert filecmp.cmp(f'{t}/n', f'{D}/nebuleuses.bin', shallow=False), 'MEDIUM : nebuleuses différent'
        lancer(fd, 'extraire', test, 'petit', f'{t}/petit')
        assert filecmp.cmp(f'{t}/petit', a.petit, shallow=False), 'TEST : petit différent'
    print('contrôles ok : MEDIUM (hors table de luminosité) et TEST (petit) reprennent les fichiers octet pour octet')

if __name__ == '__main__': main()
