#!/usr/bin/env python3
# Gaia r29 — l'essai NIVEAU (ORCHESTRE 005) : deux journaux comparés, SSS et PP au même niveau ou non.
#   python3 Outils/niveau.py journal1.txt journal2.txt [> table.txt]
#   python3 Outils/niveau.py "PP p4=Classic12251535.txt" ...      (r30 : un nom pour celui qui ne se nomme pas)
# Chaque journal : celui de Gaia rNN (Mac OS 9, Classic ou vrai Mac), qui contient les lignes « NIVEAU nom nombre unité ».
# « égal » : le plus lent des deux fait au moins 90 % du plus rapide. Plus grand = plus rapide, partout.
import re
import sys

SEUIL = 0.90


def lire(chemin):
    nom, _, chemin = chemin.rpartition('=')
    texte = open(chemin, 'rb').read().decode('ascii', 'replace').replace('\r\n', '\n').replace('\r', '\n')
    sections = texte.split('# NIVEAU ')[1:]
    if not sections:
        sys.exit("%s : pas d'essai NIVEAU dans ce journal (Gaia r29 ou plus récent, case « Niveau »)" % chemin)
    j = {'fichier': re.split(r'[\\/]', chemin)[-1], 'mesures': {}, 'unites': {}, 'faux': set(), 'tete': {}, 'notes': [], 'fin': False}
    monde = list({l.split()[1]: l for l in texte.split('\n') if re.match(r'NIVEAU (monde|animation)\.', l)}.values())      # r32 : l'essai MONDE ; r36 : l'animation ; le dernier de chaque nom
    for l in monde + sections[-1].split('\n'):                         # s'il y en a plusieurs : le dernier
        m = re.match(r'NIVEAU (\S+) (?:absent|([0-9]+(?:[.,][0-9]+)?) (.+))$', l.rstrip())
        if m:
            j['mesures'][m[1]] = float(m[2].replace(',', '.')) if m[2] else None
            if m[3]:
                j['unites'][m[1]] = m[3]
            continue
        m = re.match(r'# (machine|systeme|emulateur|ecran|empreintes|horloges|rave\.moteur) : (.*)', l)
        if m:
            j['tete'][m[1]] = m[2]
        m = re.match(r'# (FAUX|FPSCR) : ([^,]+), (.*)', l)
        if m:
            j['notes'].append('%s : %s, %s' % (m[1], m[2], m[3]))
            if m[1] == 'FAUX':
                j['faux'].add(m[2])
        if l.startswith('# fin NIVEAU'):
            j['fin'] = 'ARRETE' not in l
            break
    e = j['tete'].get('emulateur', '')
    m = re.match(r'(ShapeShiftShaver|Ptolemy-Ports|Ptolemy) (\S+)', e)
    j['nom'] = {'ShapeShiftShaver': 'SSS ', 'Ptolemy-Ports': 'PP ', 'Ptolemy': 'Ptolemy '}[m[1]] + m[2] if m else 'Classic' if 'Classic' in e else 'vrai Mac'
    j['nom'] = nom or j['nom']
    h = [float(x.replace(',', '.')) for x in re.findall(r'([0-9]+,[0-9]+) s', j['tete'].get('horloges', ''))]
    if len(h) == 2 and h[0] > 1 and abs(h[1] / h[0] - 1) > 0.02:
        j['notes'].append('HORLOGES en désaccord (%s) : vitesses douteuses' % j['tete']['horloges'])
    if not j['fin']:
        j['notes'].append('essai INCOMPLET (arrêté par quelqu\'un, ou par un plantage)')
    return j


def nombre(v):
    return '-' if v is None else ('%.0f' % v if v >= 1000 else '%.1f' % v if v >= 10 else '%.2f' % v).replace('.', ',')


if len(sys.argv) != 3:
    sys.exit('usage : python3 Outils/niveau.py journal1.txt journal2.txt')
a, b = lire(sys.argv[1]), lire(sys.argv[2])
if a['nom'] == b['nom']:                                               # le même programme deux fois : on les distingue
    a['nom'] += ' (1)'
    b['nom'] += ' (2)'
print('NIVEAU : %s et %s (« égal » : le plus lent fait au moins %d %% du plus rapide)' % (a['nom'], b['nom'], round(SEUIL * 100)))
for j in (a, b):
    print('\n%s   (%s)' % (j['nom'], j['fichier']))
    for c in ('emulateur', 'machine', 'systeme', 'ecran', 'rave.moteur', 'empreintes'):
        if c in j['tete']:
            print('  %-11s : %s' % (c, j['tete'][c]))
    for n in j['notes']:
        print('  ! ' + n)
print('\n%-27s %-10s %11s %11s %8s   verdict' % ('mesure', 'unité', a['nom'][:11], b['nom'][:11], 'écart'))
egaux, ecarts, manque = 0, [], []
for nom in list(a['mesures']) + [n for n in b['mesures'] if n not in a['mesures']]:
    x, y = a['mesures'].get(nom), b['mesures'].get(nom)
    ecart, verdict = '', ''
    if nom in a['faux'] or nom in b['faux']:
        verdict = 'FAUX : ' + ' et '.join(j['nom'] for j in (a, b) if nom in j['faux'])
        ecarts.append((1e9, nom, verdict))
    elif x and y:
        rapport = max(x, y) / min(x, y)
        ecart = '%+.0f %%' % ((y / x - 1) * 100)
        if min(x, y) >= SEUIL * max(x, y):
            verdict = 'égal'
            egaux += 1
        else:
            verdict = '%s devant, %s fois plus vite' % (a['nom'] if x > y else b['nom'], ('%.1f' % rapport if rapport >= 1.15 else '%.2f' % rapport).replace('.', ','))
            ecarts.append((rapport, nom, verdict))
    else:
        verdict = 'absent : ' + ' et '.join(j['nom'] for j, v in ((a, x), (b, y)) if not v)
        manque.append(nom)
    print('%-27s %-10s %11s %11s %8s   %s' % (nom, a['unites'].get(nom) or b['unites'].get(nom, ''), nombre(x), nombre(y), ecart, verdict))
n = egaux + len(ecarts)
print('\n(écart : %s par rapport à %s)' % (b['nom'], a['nom']))
print('VERDICT : %d mesures égales sur %d%s.' % (egaux, n, ' ; %d absente%s' % (len(manque), 's' if len(manque) > 1 else '') if manque else ''), end='')
print(' Les deux sont au même niveau.' if not ecarts and not manque and n else '')
if ecarts:
    print('À reprendre, du plus grand écart au plus petit :')
    for r, nom, verdict in sorted(ecarts, reverse=True):
        print('  %-27s %s' % (nom, verdict))
