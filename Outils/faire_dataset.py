#!/usr/bin/env python3
# GaiaVoyage — conteneur « NOM.dataset » (GVDS, version 1), le même pour toutes les plateformes.
#
# Usage :
#   faire_dataset.py faire SORTIE.dataset --nom MEDIUM --revision 1 nom=format=chemin [nom=format=chemin ...]
#   faire_dataset.py lister FICHIER.dataset [--verifier]       (--verifier : recalcule les CRC32 de toutes les entrées)
#   faire_dataset.py extraire FICHIER.dataset NOM SORTIE       (une entrée, octet pour octet)
#
# Le conteneur ne change RIEN aux données : chaque entrée est un fichier existant, copié tel quel (ciel.bin version 5,
# nebuleuses.bin version 3, images WebP/PNG/JPEG, catalogue « petit » de Mac OS 9...). Le programme qui le lit trouve
# l'entrée par son nom, vérifie son format, et lit ses octets à la position indiquée.
#
# Disposition (petit-boutiste ; lue octet par octet, donc aussi sur PowerPC) :
#   en-tête, 64 octets :  0 « GVDS »  4 version du conteneur (1)  8 nombre d'entrées  12 révision des données
#     16 nom du jeu (32 octets, ASCII, complété par des zéros)  48 taille totale du fichier (64 bits)
#     56 CRC32 de l'en-tête et de la table (cet emplacement lu comme 0)  60 réservé (0)
#   table, 64 octets par entrée :  0 nom (24 octets, ASCII)  24 format (12 octets, ASCII : ciel-5, neb-3, webp, png,
#     jpeg, texte, petit-1)  36 réservé (4)  40 position (64 bits)  48 taille (64 bits)  56 CRC32 de l'entrée  60 réservé
#   données : chaque entrée commence à un multiple de 16 octets.
# Noms : lettres, chiffres, _ et - seulement ; le nom du jeu a 31 caractères au plus avec « .dataset » (Mac OS 9).
import sys, struct, zlib, os, argparse, re

ENTETE, ENTREE = 64, 64

def crc32_fichier(f, pos, taille):
    f.seek(pos); c = 0
    while taille > 0:
        b = f.read(min(taille, 1 << 22)); 
        if not b: raise SystemExit('fichier tronqué')
        c = zlib.crc32(b, c); taille -= len(b)
    return c & 0xFFFFFFFF

def ascii_nom(s, n):
    if not re.fullmatch(r'[A-Za-z0-9_-]+', s) or len(s) >= n: raise SystemExit(f'nom invalide : {s!r}')
    return s.encode().ljust(n, b'\0')

def faire(sortie, nom, revision, entrees):
    if len(os.path.basename(sortie)) > 31: raise SystemExit('nom de fichier de plus de 31 caractères')
    n = len(entrees)
    table = bytearray(ENTREE * n)
    pos = (ENTETE + ENTREE * n + 15) & ~15
    pos0 = pos
    for i, (en, fmt, chemin) in enumerate(entrees):
        t = os.path.getsize(chemin)
        with open(chemin, 'rb') as f: crc = crc32_fichier(f, 0, t)
        struct.pack_into('<24s12s4sQQII', table, ENTREE * i, ascii_nom(en, 24), ascii_nom(fmt, 12), b'', pos, t, crc, 0)
        pos = (pos + t + 15) & ~15
    taille = pos
    ent = bytearray(ENTETE)
    struct.pack_into('<4sIII32sQII', ent, 0, b'GVDS', 1, n, revision, ascii_nom(nom, 32), taille, 0, 0)
    struct.pack_into('<I', ent, 56, zlib.crc32(bytes(ent) + bytes(table)) & 0xFFFFFFFF)
    with open(sortie, 'wb') as o:
        o.write(ent); o.write(table); o.write(b'\0' * (pos0 - ENTETE - len(table)))
        for (en, fmt, chemin), i in zip(entrees, range(n)):
            p, t = struct.unpack_from('<QQ', table, ENTREE * i + 40)
            assert o.tell() == p
            with open(chemin, 'rb') as f:
                while True:
                    b = f.read(1 << 22)
                    if not b: break
                    o.write(b)
            o.write(b'\0' * (((p + t + 15) & ~15) - p - t))
    return taille

def lire(chemin):
    with open(chemin, 'rb') as f:
        e = f.read(ENTETE)
        if len(e) < ENTETE or e[:4] != b'GVDS': raise SystemExit('pas un fichier GVDS')
        _, ver, n, rev, nom, taille, _, _ = struct.unpack('<4sIII32sQII', e)
        if ver != 1: raise SystemExit(f'version de conteneur {ver} inconnue')
        table = f.read(ENTREE * n)
        crc = struct.unpack_from('<I', e, 56)[0]
        e0 = bytearray(e); e0[56:60] = b'\0\0\0\0'
        if len(table) < ENTREE * n or zlib.crc32(bytes(e0) + table) & 0xFFFFFFFF != crc:
            raise SystemExit('en-tête ou table abîmés (CRC)')
        if os.path.getsize(chemin) != taille: raise SystemExit('taille du fichier différente de celle annoncée')
        ents = []
        for i in range(n):
            en, fmt, _, p, t, c, _ = struct.unpack_from('<24s12s4sQQII', table, ENTREE * i)
            if p + t > taille: raise SystemExit('entrée hors du fichier')
            ents.append((en.rstrip(b'\0').decode(), fmt.rstrip(b'\0').decode(), p, t, c))
        return nom.rstrip(b'\0').decode(), rev, taille, ents

def main():
    ap = argparse.ArgumentParser(); sp = ap.add_subparsers(dest='cmd', required=True)
    a = sp.add_parser('faire'); a.add_argument('sortie'); a.add_argument('--nom', required=True)
    a.add_argument('--revision', type=int, default=1); a.add_argument('entrees', nargs='+')
    l = sp.add_parser('lister'); l.add_argument('fichier'); l.add_argument('--verifier', action='store_true')
    x = sp.add_parser('extraire'); x.add_argument('fichier'); x.add_argument('entree'); x.add_argument('sortie')
    r = ap.parse_args()
    if r.cmd == 'faire':
        ents = []
        for s in r.entrees:
            en, fmt, chemin = s.split('=', 2); ents.append((en, fmt, chemin))
        print(f'{r.sortie} : {faire(r.sortie, r.nom, r.revision, ents)} octets')
    elif r.cmd == 'lister':
        nom, rev, taille, ents = lire(r.fichier)
        print(f'{nom}, révision {rev}, {taille} octets, {len(ents)} entrées')
        with open(r.fichier, 'rb') as f:
            for en, fmt, p, t, c in ents:
                ok = ''
                if r.verifier: ok = '  CRC ok' if crc32_fichier(f, p, t) == c else '  CRC FAUX'
                print(f'  {en:<22}{fmt:<10}{p:>12}{t:>12}{ok}')
    else:
        nom, rev, taille, ents = lire(r.fichier)
        for en, fmt, p, t, c in ents:
            if en == r.entree:
                with open(r.fichier, 'rb') as f, open(r.sortie, 'wb') as o:
                    f.seek(p); o.write(f.read(t))
                return
        raise SystemExit(f'entrée {r.entree} absente')

if __name__ == '__main__': main()
