#!/usr/bin/env python3
# GaiaVoyage — paquet de « Gaia rNN » pour Mac OS 9 (avant r23 : « GaiaVoyage sonde ») : « Gaia-rNN.sit », avec
# l'application « Gaia rNN » (GaiaSonde.bin, MacBinary fait par Retro68), LISEZMOI.txt (ASCII pur, retours chariot CR :
# lisible par SimpleText) et, r23, le jeu de données TEST.dataset (l'application le lit à côté d'elle).
# Utilisé par le workflow « build » de GitHub (et à la main) :
#   python3 Outils/paquet_sonde.py GaiaSonde.bin Portable/mac9/LISEZMOI_sonde.txt r23 Gaia-r23.sit [jeux/TEST.dataset]
#   python3 Outils/paquet_sonde.py Theiere.bin Portable/mac9/LISEZMOI_theiere.txt 1 Theiere-1.sit - Theiere
#   python3 Outils/paquet_sonde.py GaiaSonde.bin - r27 Gaia_r27.bin        (r27 : un seul fichier MacBinary)
#   python3 Outils/paquet_sonde.py Sonde68k.bin Portable/sonde68k/LISEZMOI_sonde68k.txt 1 Sonde68k-1.sit - "Sonde 68k"
# 0.20 (règle d'Alex) : tout nom qui arrive sous Mac OS 9 (le .sit lui-même et ce qu'il contient) : 31 caractères au
# plus, extension comprise, ASCII pur, sans « : » ni « / » ni « * » ; sinon le paquet n'est pas fait.
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fairesit import ecrire_sit, date_mac
from macbin import lire_macbinary

binaire, lisez, version, sortie = sys.argv[1:5]
jeu = sys.argv[5] if len(sys.argv) > 5 and sys.argv[5] != '-' else None
nom_app = sys.argv[6] if len(sys.argv) > 6 else 'Gaia ' + version   # la Théière (ORCHESTRE 004) : « - Theiere »


def nom_mac9(nom):
    if len(nom) > 31 or any(ord(c) < 32 or ord(c) > 126 or c in ':/*' for c in nom):
        sys.exit('nom refusé pour Mac OS 9 (31 caractères au plus, ASCII, sans : / *) : « %s » (%d)' % (nom, len(nom)))


def corriger_pef(data, chemin_xcoff):
    """0.22 — défaut de MakePEF (Retro68) : il donne à la section de données du programme la taille .data + .bss,
    sans le vide d'alignement que l'éditeur de liens laisse parfois entre les deux (début de .bss à un multiple de
    32). Les derniers octets de .bss sont alors hors de la mémoire que Mac OS prépare (et met à zéro) pour le
    programme. Dans la sonde 0.20, la dernière variable de .bss était __stdio_exit_handler (newlib), que exit()
    appelle si elle n'est pas nulle : d'où le saut vers une adresse quelconque à la fin du programme, relevé sous
    Windows par le fil ShapeShiftShaver (demande 5). Ici : la taille est comparée au fichier .xcoff du même
    programme, et corrigée dans le conteneur PEF s'il le faut."""
    x = open(chemin_xcoff, 'rb').read()
    nsections, = struct.unpack('>H', x[2:4])
    entete2, = struct.unpack('>H', x[16:18])
    fin = 0
    for i in range(nsections):
        o = 20 + entete2 + 40 * i
        if x[o:o + 8].rstrip(b'\0') in (b'.data', b'.bss'):
            adresse, taille = struct.unpack('>II', x[o + 12:o + 20])
            fin = max(fin, adresse + taille)
    if data[:8] != b'Joy!peff' or not fin:
        sys.exit('conteneur PEF ou fichier .xcoff inattendu : paquet pas fait')
    fin = (fin + 15) & ~15
    n, = struct.unpack('>H', data[32:34])
    for i in range(n):
        o = 40 + 28 * i
        total, depaquete = struct.unpack('>II', data[o + 8:o + 16])
        if data[o + 24] in (1, 2):                      # section de données
            if total < fin:
                print('section de données : %d octets annoncés, %d nécessaires (fin de .bss) : corrigé' % (total, fin))
                return data[:o + 8] + struct.pack('>I', fin) + data[o + 12:]
            print('section de données : %d octets, fin de .bss à %d : rien à corriger' % (total, fin))
            return data
    sys.exit('pas de section de données dans le conteneur PEF : paquet pas fait')


for n in (os.path.basename(sortie), nom_app, 'LISEZMOI.txt', 'TEST.dataset'):   # (un .bin : mêmes règles de nom)
    nom_mac9(n)
app = lire_macbinary(binaire)
if not app['data'] and b'CODE' in app['rsrc']:          # r29 : application 68k (Sonde 68k) : tout est en ressources, pas de PEF
    print('application 68k')
else:
    xcoff = os.path.splitext(binaire)[0] + '.xcoff'     # à côté du .bin, dans le dossier de construction
    if not os.path.exists(xcoff):
        sys.exit('%s introuvable : la taille des données ne peut pas être vérifiée, paquet pas fait' % xcoff)
    app['data'] = corriger_pef(app['data'], xcoff)
if sortie.endswith('.bin'):                             # r27 : un seul fichier, MacBinary II, sans lisez-moi ni .sit
    def crc16(b):
        c = 0
        for o in b:
            c ^= o << 8
            for _ in range(8):
                c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
        return c
    nom = nom_app.encode('ascii')
    d = date_mac()
    h = bytearray(128)
    h[1] = len(nom); h[2:2 + len(nom)] = nom
    h[65:69] = app['type']; h[69:73] = app['createur']
    h[83:91] = struct.pack('>II', len(app['data']), len(app['rsrc']))
    h[91:99] = struct.pack('>II', d, d)
    h[122] = 129; h[123] = 129
    h[124:126] = struct.pack('>H', crc16(bytes(h[:124])))
    def bourre(b):
        return b + bytes((-len(b)) % 128)
    open(sortie, 'wb').write(bytes(h) + bourre(app['data']) + bourre(app['rsrc']))
    print('%s : %d octets (MacBinary, application « %s »)' % (sortie, os.path.getsize(sortie), nom_app))
    sys.exit(0)
texte = open(lisez, 'rb').read()
if any(c > 126 or (c < 32 and c not in (9, 10, 13)) for c in texte):
    sys.exit('LISEZMOI : ASCII pur attendu (accents interdits)')
texte = texte.replace(b'\r\n', b'\n').replace(b'\n', b'\r')
d = date_mac()
fichiers = [
    dict(nom=nom_app, type=app['type'], createur=app['createur'], drapeaux=0,
         data=app['data'], rsrc=app['rsrc'], cdate=d, mdate=d),
    dict(nom='LISEZMOI.txt', type=b'TEXT', createur=b'ttxt', drapeaux=0, data=texte, rsrc=b'', cdate=d, mdate=d)]
if jeu:                                                 # r23 : le jeu de données, tel quel (contrôlé : GVDS, taille)
    j = open(jeu, 'rb').read()
    if j[:4] != b'GVDS' or struct.unpack('<Q', j[48:56])[0] != len(j):
        sys.exit('%s : pas un jeu de données entier : paquet pas fait' % jeu)
    fichiers.append(dict(nom='TEST.dataset', type=b'GVds', createur=app['createur'], drapeaux=0, data=j, rsrc=b'',
                         cdate=d, mdate=d))
ecrire_sit(sortie, fichiers)
print('%s : %d octets' % (sortie, os.path.getsize(sortie)))
