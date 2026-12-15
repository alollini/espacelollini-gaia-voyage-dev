#!/usr/bin/env python3
# GaiaVoyage (Windows, Linux) — met les shaders (PC/shaders) dans le programme : shaders_gen.h, trois chaînes C.
# Les commentaires // sont retirés (le texte restant doit être en ASCII pur : certains compilateurs de shaders
# n'acceptent rien d'autre) ; les lignes restent à leur place, pour que les numéros des messages d'erreur
# correspondent aux fichiers.
import os
import sys

ici = os.path.dirname(os.path.abspath(__file__))
sortie = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ici, 'shaders_gen.h')
morceaux = ['/* Fait par PC/embarquer.py à partir de PC/shaders : ne pas modifier à la main. */\n']
for nom, fichier in (('SRC_COMMUN', 'commun.inc'), ('SRC_GLSL', 'glsl.inc'), ('SRC_HLSL', 'hlsl.inc')):
    with open(os.path.join(ici, 'shaders', fichier), encoding='utf-8') as f:
        lignes = f.read().split('\n')
    morceaux.append('static const char %s[] =\n' % nom)
    for n, l in enumerate(lignes, 1):
        i = l.find('//')
        if i >= 0:
            l = l[:i]
        l = l.rstrip()
        if any(ord(c) > 126 or (ord(c) < 32 and c != '\t') for c in l):
            sys.exit('%s, ligne %d : caractère hors ASCII en dehors d\'un commentaire' % (fichier, n))
        morceaux.append('    "%s\\n"\n' % l.replace('\\', '\\\\').replace('"', '\\"'))
    morceaux.append('    ;\n')
with open(sortie, 'w', encoding='utf-8') as f:
    f.write(''.join(morceaux))
