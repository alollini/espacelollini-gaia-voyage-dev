#!/usr/bin/env python3
# GaiaVoyage — paquet de la sonde pour Mac OS 9 : « GaiaVoyage-sonde-<version>.sit », avec l'application (GaiaSonde.bin,
# MacBinary fait par Retro68) et LISEZMOI.txt (ASCII pur, retours chariot CR : lisible par SimpleText).
# Utilisé par le workflow « build » de GitHub (et à la main) :
#   python3 Outils/paquet_sonde.py GaiaSonde.bin Portable/mac9/LISEZMOI_sonde.txt 0.20 GaiaVoyage-sonde-0.20.sit
# 0.20 (règle d'Alex) : tout nom qui arrive sous Mac OS 9 (le .sit lui-même et ce qu'il contient) : 31 caractères au
# plus, extension comprise, ASCII pur, sans « : » ni « / » ni « * » ; sinon le paquet n'est pas fait.
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fairesit import ecrire_sit, date_mac
from macbin import lire_macbinary

binaire, lisez, version, sortie = sys.argv[1:5]


def nom_mac9(nom):
    if len(nom) > 31 or any(ord(c) < 32 or ord(c) > 126 or c in ':/*' for c in nom):
        sys.exit('nom refusé pour Mac OS 9 (31 caractères au plus, ASCII, sans : / *) : « %s » (%d)' % (nom, len(nom)))


for n in (os.path.basename(sortie), 'GaiaSonde ' + version, 'LISEZMOI.txt'):
    nom_mac9(n)
app = lire_macbinary(binaire)
texte = open(lisez, 'rb').read()
if any(c > 126 or (c < 32 and c not in (9, 10, 13)) for c in texte):
    sys.exit('LISEZMOI : ASCII pur attendu (accents interdits)')
texte = texte.replace(b'\r\n', b'\n').replace(b'\n', b'\r')
d = date_mac()
ecrire_sit(sortie, [
    dict(nom='GaiaSonde ' + version, type=app['type'], createur=app['createur'], drapeaux=0,
         data=app['data'], rsrc=app['rsrc'], cdate=d, mdate=d),
    dict(nom='LISEZMOI.txt', type=b'TEXT', createur=b'ttxt', drapeaux=0, data=texte, rsrc=b'', cdate=d, mdate=d)])
print('%s : %d octets' % (sortie, os.path.getsize(sortie)))
