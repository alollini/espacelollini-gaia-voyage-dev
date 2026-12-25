#!/usr/bin/env python3
# Sonde 68k : aucune instruction du coprocesseur (mots 0xF...) dans le programme, sauf
# dans s68_courir_fpu, s68_capture_fpu et les fonctions de fpu68k.c, appelées seulement si le coprocesseur est utilisable.
#   python3 essai/sans_fpu.py <m68k-apple-macos-objdump> Sonde68k.code.bin.gdb        code 1 : il en reste, compilation refusée
import re
import subprocess
import sys
texte = subprocess.run([sys.argv[1], '-d', sys.argv[2]], capture_output=True, text=True, check=True).stdout
ou, mauvais, lignes = '?', [], 0
for l in texte.split('\n'):
    m = re.match(r'[0-9a-f]+ <(.+)>:$', l)
    if m:
        ou = m[1]
    m = re.match(r'\s+[0-9a-f]+:\t[0-9a-f ]+\t(\w+)', l)              # (les mots de suite n'ont pas de nom d'instruction)
    if m:
        lignes += 1
        if m[1][0] == 'f' and not re.match(r's68_(courir|capture)_fpu$|f68_|v_f(add|mul|div|sqrt|sin)$|v_produit$|empreinte$', ou):
            mauvais.append('%s : %s' % (ou, l.strip()))
if lignes < 1000:
    sys.exit('sans_fpu.py : desassemblage vide (%d lignes)' % lignes)
if mauvais:
    sys.exit('INSTRUCTIONS DU COPROCESSEUR (%d) : le programme ne tournerait sur aucun Power Mac\n  %s' % (len(mauvais), '\n  '.join(mauvais[:12])))
print('sans_fpu.py : %d instructions, aucune du coprocesseur hors de fpu68k.c' % lignes)
