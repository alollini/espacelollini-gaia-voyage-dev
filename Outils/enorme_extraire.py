#!/usr/bin/env python3
# GaiaVoyage — ENORME, étape 1 : extraire du catalogue Gaia DR4 de l'ESA (gaia_source, 2 milliards de sources,
# 2 813 fichiers Parquet, 581 Go) les étoiles à distance fiable, SANS télécharger les fichiers entiers : on ne lit
# par HTTP que les 10 colonnes utiles (environ 80 Go transférés) et on ne garde sur le disque que les étoiles dont la
# parallaxe vaut au moins 5 fois son erreur (environ 13 Go).
#
# Usage : python3 -I enorme_extraire.py DOSSIER [--fils 6] [--essai N]
#   DOSSIER/liste.txt            la liste des fichiers de l'ESA (nom, taille)
#   DOSSIER/extraits/NOM.npy     une table par fichier : ad, dec (degrés), plx (mas), poe (parallaxe/erreur),
#                                g (magnitude G), bprp (couleur BP-RP), ruwe (qualité de l'astrométrie), teff
#                                (température, K), ag (extinction en G), douteux (1 : astrométrie signalée peu sûre
#                                par l'ESA) ; nan = valeur absente
# Repris là où il s'est arrêté : un fichier déjà extrait n'est pas relu. --essai N : N fichiers seulement.
# Dépendances : numpy, pyarrow (lecture de Parquet), certifi (certificats, sur Mac).
import sys, os, io, time, argparse, ssl, urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
import numpy as np
import pyarrow.parquet as pq

BASE = 'https://cdn.gea.esac.esa.int/Gaia/gdr4/GaiaSource/'
COLONNES = ['ra', 'dec', 'parallax', 'parallax_over_error', 'phot_g_mean_mag', 'bp_rp', 'ruwe', 'teff', 'ag',
            'unreliable_astrometry']
TYPE = np.dtype([('ad', '<f8'), ('dec', '<f8'), ('plx', '<f4'), ('poe', '<f4'), ('g', '<f4'), ('bprp', '<f4'),
                 ('ruwe', '<f4'), ('teff', '<f4'), ('ag', '<f4'), ('douteux', 'u1')])
POE_MIN = 5.0                                   # erreur de parallaxe de 20 % au plus (le tri fin se fait à l'étape 2)

def contexte():
    if os.environ.get('SSL_CERT_FILE'): return ssl.create_default_context()
    try:
        import certifi; return ssl.create_default_context(cafile=certifi.where())
    except ImportError: return ssl.create_default_context()
CTX = contexte()

def lire_url(url, debut=None, fin=None, essais=6):
    for i in range(essais):
        try:
            r = urllib.request.Request(url)
            if debut is not None: r.add_header('Range', f'bytes={debut}-{fin}')
            d = urllib.request.urlopen(r, timeout=120, context=CTX).read()
            if debut is not None and len(d) != fin - debut + 1: raise IOError('réponse tronquée')
            return d
        except Exception as e:
            if i == essais - 1: raise
            time.sleep(3*(i + 1))

class Distant(io.RawIOBase):                    # un fichier lointain lu par morceaux (requêtes HTTP « Range »)
    def __init__(s, url, taille): s.url, s.taille, s.pos, s.lus = url, taille, 0, 0
    def readable(s): return True
    def seekable(s): return True
    def tell(s): return s.pos
    def seek(s, o, d=0):
        s.pos = o if d == 0 else s.pos + o if d == 1 else s.taille + o
        return s.pos
    def read(s, n=-1):
        if n < 0: n = s.taille - s.pos
        n = min(n, s.taille - s.pos)
        if n <= 0: return b''
        d = lire_url(s.url, s.pos, s.pos + n - 1); s.pos += n; s.lus += n
        return d
    def readinto(s, b):
        d = s.read(len(b)); b[:len(d)] = d; return len(d)

def extraire(chemin, taille, sortie):
    f = Distant(BASE + chemin, taille)
    p = pq.ParquetFile(f, pre_buffer=True)
    t = p.read(columns=COLONNES)
    if t.num_rows != p.metadata.num_rows: raise IOError('lignes manquantes')
    c = {k: t[k].to_numpy(zero_copy_only=False) for k in COLONNES[:-1]}
    c[COLONNES[-1]] = t[COLONNES[-1]].fill_null(False).to_numpy(zero_copy_only=False)
    ok = np.isfinite(c['parallax_over_error']) & (c['parallax_over_error'] >= POE_MIN) & (c['parallax'] > 0) \
         & np.isfinite(c['phot_g_mean_mag'])
    e = np.empty(int(ok.sum()), TYPE)
    for nom, col in zip(TYPE.names, COLONNES): e[nom] = c[col][ok]
    np.save(sortie + '.tmp.npy', e); os.replace(sortie + '.tmp.npy', sortie)       # jamais de fichier à moitié écrit
    return t.num_rows, len(e), f.lus

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('dossier'); ap.add_argument('--fils', type=int, default=6); ap.add_argument('--essai', type=int, default=0)
    a = ap.parse_args()
    ex = os.path.join(a.dossier, 'extraits'); os.makedirs(ex, exist_ok=True)
    liste = os.path.join(a.dossier, 'liste.txt')
    if not os.path.exists(liste):
        open(liste, 'wb').write(lire_url(BASE + '_data_file_sizes.txt'))
    fichiers = [(l.split()[0][2:], int(l.split()[1])) for l in open(liste) if l.strip().endswith(tuple('0123456789'))
                and '.parquet' in l]
    total = sum(t for _, t in fichiers)
    print(f'{len(fichiers)} fichiers chez l\'ESA, {total/1e9:.0f} Go (on n\'en lit que les colonnes utiles)', flush=True)
    if a.essai: fichiers = fichiers[::max(1, len(fichiers)//a.essai)][:a.essai]
    reste = [(c, t) for c, t in fichiers if not os.path.exists(os.path.join(ex, os.path.basename(c)[:-8] + '.npy'))]
    print(f'déjà extraits : {len(fichiers) - len(reste)} ; à faire : {len(reste)}', flush=True)
    t0 = time.time(); lignes = gardees = lus = faits = 0; rates = []
    with ThreadPoolExecutor(a.fils) as pool:
        taches = {pool.submit(extraire, c, t, os.path.join(ex, os.path.basename(c)[:-8] + '.npy')): c for c, t in reste}
        for tache in as_completed(taches):
            try:
                n, g, l = tache.result(); lignes += n; gardees += g; lus += l; faits += 1
            except Exception as e:
                rates.append(taches[tache]); print(f'  échec {taches[tache]} : {e}', flush=True); continue
            if faits % 20 == 0 or faits == len(reste):
                dt = time.time() - t0
                print(f'  {faits}/{len(reste)} fichiers ; {lignes/1e6:.0f} M de sources lues, {gardees/1e6:.1f} M gardées ; '
                      f'{lus/1e9:.1f} Go transférés ; {dt/60:.0f} min, reste environ {dt/faits*(len(reste) - faits)/60:.0f} min',
                      flush=True)
    if rates:
        print(f'{len(rates)} fichiers en échec : relancer la même commande (seuls les manquants seront relus).'); sys.exit(1)
    n = len([x for x in os.listdir(ex) if x.endswith('.npy') and '.tmp' not in x])
    print(f'terminé : {n} extraits dans {ex}' + ('' if a.essai or n == len(fichiers) else ' (INCOMPLET)'))

if __name__ == '__main__': main()
