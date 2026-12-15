#!/usr/bin/env python3
# GaiaVoyage — paquet de la sonde pour Mac OS 9 : « GaiaVoyage sonde <version>.sit », avec l'application (GaiaSonde.bin,
# MacBinary fait par Retro68) et LISEZMOI.txt (ASCII pur, retours chariot CR : lisible par SimpleText).
# Utilisé par le workflow « build » de GitHub (et à la main) :
#   python3 Outils/paquet_sonde.py GaiaSonde.bin Portable/mac9/LISEZMOI_sonde.txt 0.19 "GaiaVoyage sonde 0.19.sit"
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fairesit import ecrire_sit, date_mac
from macbin import lire_macbinary

binaire, lisez, version, sortie = sys.argv[1:5]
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
