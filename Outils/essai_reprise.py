#!/usr/bin/env python3
"""essai_reprise.py — sous Linux : après un plantage, Gaia pour Mac OS 9 reprend-il sans rien faire décocher ? (r30)
   Compile la fin de Portable/mac9/main_sonde_mac9.c (fenêtre, « Gaia etat.txt », journal, enchaînement) avec de faux
   essais (essai_reprise.c), et joue des suites de lancements : arrêt brutal ou exception, au choix.
     python3 Outils/essai_reprise.py [-v]            finit par « BON » ou s'arrête à la première erreur"""
import os
import re
import subprocess
import sys
import tempfile
ici = os.path.dirname(os.path.abspath(__file__))
P = os.path.join(ici, '../Portable')
bavard = '-v' in sys.argv
tmp = tempfile.mkdtemp()
s = open(os.path.join(P, 'mac9/main_sonde_mac9.c'), encoding='utf-8').read()
s = re.sub(r'\\p', '', s[s.index("static int catalogue = 0;"):])            # « \p » : chaîne Pascal, refaite ici
s = re.sub(r'(NewControl\(w, &r, )((?:reprise == 1 \? )?"[^,]*)(, true)', r'\1PAS(\2)\3', s)
s = 'static unsigned char *PAS(const char *t) { static Str255 p[4]; static int k; k = (k + 1) & 3; pascal_mac(t, p[k]); return p[k]; }\n' + s
open(os.path.join(tmp, 'extrait.inc'), 'w', encoding='utf-8').write(s)
subprocess.run(['gcc', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-w', '-I' + tmp, '-I' + P,
                os.path.join(ici, 'essai_reprise.c'), P + '/noyau.c', P + '/maths.c', '-o', tmp + '/r', '-lm'], check=True)
TOUS = ['MONDE', 'NIVEAU', 'THEIERE', 'RAVECHECK', 'ANIMATION', 'BANC COMPLET', 'BANC GRAPHIQUE', 'SONDE SSS', 'RAVEOGL', 'VISUEL']
class Suite:
    def __init__(s, nom):
        s.nom = nom; s.d = tempfile.mkdtemp(dir=tmp); s.n = 0
        print('--', nom)
    def lancer(s, **o):
        a = [x for k, v in o.items() for x in (k[0], v)]
        r = subprocess.run([tmp + '/r'] + a, cwd=s.d, capture_output=True, text=True, env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
        s.n += 1; s.sortie = r.stdout
        if bavard or r.returncode:
            print('lancement', s.n, o); print(r.stdout, r.stderr[:3000])
        s.dire(r.returncode == 0, 'code %d' % r.returncode)
        return s
    def dire(s, ok, quoi):
        if not ok:
            sys.exit('FAUX : %s, lancement %d : %s\n%s' % (s.nom, s.n, quoi, s.sortie))
    def coches(s, *attendus):
        c = [bool(m[1].strip()) for m in re.finditer(r'^  \[(.)\] ', s.sortie, re.M)]
        t = TOUS if len(c) == 10 else [x for x in TOUS if x != 'RAVEOGL']
        vu = [x for x, y in zip(t, c) if y]
        s.dire(vu == list(attendus), 'coches : %s, attendu %s' % (vu, list(attendus)))
        return s
    def fichiers(s, *attendus):
        s.dire(sorted(os.listdir(s.d)) == sorted(attendus), 'fichiers : %s' % sorted(os.listdir(s.d)))
        return s
    def resume(s, journal, **attendu):
        t = open(os.path.join(s.d, journal), 'rb').read().decode().replace('\r', '\n')
        bloc = t[t.index('RESUME :'):].split('\n')[1:11]
        if bavard: print('\n'.join(x.rstrip() for x in bloc))
        for k, v in attendu.items():
            k = k.replace('_', ' ')
            l = [x for x in bloc if x.startswith(k.ljust(15) + ': ')]
            s.dire(len(l) == 1 and re.search(v, l[0]) and len(l[0]) == 118, 'resume %s : %r, attendu %r' % (k, l, v))
        s.journal = t
        return s
SSS = [x for x in TOUS if x != 'RAVEOGL']
s = Suite('tout va bien sous SSS')
s.lancer().coches(*SSS).fichiers('J1.txt').resume('J1.txt', NIVEAU='fait en', SONDE_SSS='fait en', VISUEL='lance a')
s = Suite('Classic, une exception rattrapée : un seul lancement')
s.lancer(c='1', e='raveogl').coches(*TOUS).fichiers('J1.txt').resume('J1.txt', NIVEAU='fait en', MONDE='fait en', RAVEOGL='PLANTE : RAVE, RAVEOGL ; exception 4', VISUEL='lance a')
s.dire('sans RAVEOGL' in s.sortie and 'PLANTE, rattrape' in s.journal and '(registres)' in s.journal, 'journal')
s = Suite('arrêt brutal dans la théière, puis Entrée')
s.lancer(c='1', p='theiere').coches(*TOUS).fichiers('J1.txt', 'Gaia etat.txt')
s.lancer(c='1').coches(*TOUS[3:]).fichiers('J1.txt').resume('J1.txt', NIVEAU='fait en', THEIERE=r'PLANTE \(arret brutal\) ; THEIERE, RAVE, Apple', RAVECHECK='fait en', VISUEL='lance a')
s.dire(s.journal.count('REPRISE a') == 1 and '> theiere' not in s.sortie and '> niveau' not in s.sortie, 'reprise')
s = Suite('trois arrêts brutaux de suite : ils se cumulent')
s.lancer(c='1', p='niveau').lancer(c='1', p='theiere').coches(*TOUS[2:]).lancer(c='1', p='ravecheck').coches(*TOUS[3:])
s.lancer(c='1').coches(*TOUS[4:]).fichiers('J1.txt').resume('J1.txt', NIVEAU='PLANTE', THEIERE='PLANTE', RAVECHECK='PLANTE', ANIMATION='fait en')
s = Suite('arrêt brutal dans un banc : il est refait sans son étape fautive')
s.lancer(c='1', p='gfx.gl.ouverture').fichiers('J1.txt', 'Gaia etat.txt', 'GaiaVoyage banc etat.txt')
s.lancer(c='1').coches(*TOUS[6:]).fichiers('J1.txt').resume('J1.txt', BANC_COMPLET='fait en', BANC_GRAPHIQUE='fait en', SONDE_SSS='fait en')
s.dire('SAUTE par le banc' in s.sortie and 'sans gfx.gl.ouverture' in s.sortie, 'étape sautée')
s = Suite('« Niveau seul », puis arrêt brutal : les autres restent décochés')
s.lancer(b='Niveau seul (30 s)', p='niveau').lancer().coches().resume('J1.txt', NIVEAU='PLANTE', THEIERE='decoche')
s = Suite('« Tout recommencer »')
s.lancer(p='animation').lancer(b='Tout recommencer').fichiers('J1.txt', 'J2.txt').resume('J2.txt', NIVEAU='fait en', ANIMATION='fait en')
s = Suite('journal enlevé entre les deux')
s.lancer(p='animation'); os.remove(s.d + '/J1.txt')
s.lancer().coches(*SSS[5:]).fichiers('J1.txt').resume('J1.txt', NIVEAU='fait au lancement precedent', ANIMATION='PLANTE au lancement precedent', BANC_COMPLET='fait en')
s = Suite("état laissé par une autre version")
s.lancer(p='gfx.gl.ouverture')
e = s.d + '/Gaia etat.txt'; b = open(e, 'rb').read(); open(e, 'wb').write(re.sub(rb'Gaia r\d+', b'Gaia r1', b, count=1))
s.lancer().coches(*SSS).fichiers('J1.txt', 'J2.txt').resume('J2.txt', BANC_GRAPHIQUE='fait en')
s.dire('SAUTE par le banc' not in s.sortie and 'ARRET BRUTAL au lancement precedent' in s.journal, 'rien à sauter')
s = Suite("état laissé par un autre émulateur, dans le même dossier partagé")
s.lancer(p='gfx.gl.ouverture')
s.lancer(c='1').coches(*TOUS).fichiers('J1.txt', 'J2.txt').resume('J2.txt', NIVEAU='fait en', BANC_GRAPHIQUE='fait en')
s.dire('SAUTE par le banc' not in s.sortie and 'ARRET BRUTAL' not in s.journal, "l'arrêt d'un autre n'est pas le nôtre")
print('BON')
