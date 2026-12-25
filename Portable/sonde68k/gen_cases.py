#!/usr/bin/env python3
"""gen_cases.py — les cas d'essai de la Sonde 68k (ORCHESTRE 005, d'après tools/probe/gen_cases.py de ShapeShiftShaver).

Un cas : 1 à quelques instructions 68020 à 68040 (mode utilisateur), et ce qui change d'un état de départ fixe. Tout
vit dans un bloc de 64 Ko : le code (128 cases de 128 octets), 512 octets de données, une pile. Les adresses du
programme sont donc « base + décalage » : le même décalage sur toutes les machines (la base est un multiple de 64 Ko).
Écrit cas68k.dat (lu par l'application) et cases.json (lu par compare.py). Tirage toujours le même : pas de hasard.
« vague » : les drapeaux que le manuel de Motorola (M68000PM/AD) laisse indéfinis pour ce cas ; les notes qui
contiennent le mot « estimate » rangent le cas entier parmi les résultats permis (règle de compare.py)."""
import json, math, os, random, struct, sys, zlib

NCASES, CASE = 128, 128                       # le code : la case n° (id modulo 128), 128 octets chacune
DONNEES, NDON, PILE = 0x4000, 512, 0xF000     # décalages dans le bloc ; la pile descend à partir de 0xF000
AVANT = 8                                     # andi #0,ccr ; ori #x,ccr : avant l'instruction essayée
B, W, L = 1, 2, 4
X_, N_, Z_, V_, C_ = 16, 8, 4, 2, 1
SZ = {B: 0, W: 1, L: 2}                       # champ « taille » habituel
M32 = 0xffffffff
FOND_D = [(0x9E3779B9 * (i + 1)) & M32 for i in range(8)]
FOND_A = [DONNEES + 0x80 + 0x20 * i for i in range(7)] + [PILE]
SPECIAUX = {B: [0, 1, 0x7f, 0x80, 0xff, 0xfe, 0x55], W: [0, 1, 0x7fff, 0x8000, 0xffff, 0xfffe, 0x80, 0xff, 0x7f],
            L: [0, 1, 0x7fffffff, 0x80000000, 0xffffffff, 0xfffffffe, 0x7fff, 0x8000, 0xffff, 0x10000, 0xffff8000]}

MEM = ['(a)', '+', '-', 'd16', 'x', 'X', 'M', 'l', 's', 's+', 's16']                         # mémoire modifiable
ECRIT = MEM + ['s-']      # -(A7) : seulement pour écrire (lire sous la pile : une interruption a pu y passer)
CTRL_M = ['(a)', 'd16', 'x', 'X', 'M', 'l', 's', 's16']                                      # « control », modifiable
PCREL = ['pd', 'px', 'pX', 'pM']
CTRL = CTRL_M + PCREL
DONN = ['d'] + MEM + PCREL + ['#']                                                         # « data »
TOUS = ['a'] + DONN


class Cas:
    def __init__(c, G):
        c.G, c.R = G, G.R
        c.mots, c.d, c.a, c.am, c.dm, c.mem, c.ptr, c.rel = [], {}, {}, {}, {}, {}, {}, []
        c.ccr, c.vague, c.notes = c.R.getrandbits(5), 0, {}
        c.npile = 255                                                       # octets de pile à comparer sous PILE
        c.f, c.fpcr = {}, 0                                                  # registres du coprocesseur (12 octets chacun), FPCR
        c.trou = None                                                       # un octet de pile que l'instruction n'écrit pas (octet empilé : A7 bouge de 2)
        c.dpris, c.apris, c.occupe = [], [], set()
        c.code = (len(G.meta) % NCASES) * CASE + AVANT                       # où sera l'instruction (décalage)

    # ---- registres : une valeur, ou une adresse du bloc (décalage)
    def reg_d(c, val=None, t=L, alias=0.0):
        """un registre de données libre qui contient val (poids faible ; le reste : n'importe quoi)"""
        if c.dpris and c.R.random() < alias: return c.R.choice(c.dpris)
        r = c.R.choice([i for i in range(8) if i not in c.dpris])
        c.dpris.append(r)
        if val is not None:
            m = (1 << (8 * t)) - 1
            c.d[r] = (c.R.getrandbits(32) & ~m | val & m) & M32
        return r

    def reg_a(c, dec=None, val=None):
        r = c.R.choice([i for i in range(7) if i not in c.apris])
        c.apris.append(r)
        if dec is not None: c.am[r] = dec & M32
        if val is not None: c.a[r] = val & M32
        return r

    # ---- mémoire
    def ecrire(c, dec, octets):
        for i, o in enumerate(octets): c.mem[dec + i] = o; c.occupe.add(dec + i)

    def place(c, n, val=None, impair=0.12, octets=None):
        """n octets libres dans les données (alignés, parfois exprès à une adresse impaire) ; rend le décalage"""
        while True:
            t = c.R.randrange(0x60, NDON - 0x60 - n)
            if n > 1 and not (c.R.random() < impair): t &= ~1
            t += DONNEES
            if not any(i in c.occupe for i in range(t - 1, t + n + 1)): break
        if octets is not None: c.ecrire(t, octets)
        elif val is not None: c.ecrire(t, (val & ((1 << (8 * n)) - 1)).to_bytes(n, 'big'))
        else: c.occupe.update(range(t, t + n))
        return t

    def pointeur(c, cible):
        """un mot long en mémoire qui contient l'adresse « cible » (décalage) ; rend où il est"""
        p = c.place(4)
        c.ptr[p] = cible & M32
        return p

    def pos(c, k): return c.code + 2 * k                                     # adresse du k-ième mot du cas

    # ---- adresses effectives
    def index(c, petit=24):
        """un registre d'index : (bits D/A, registre, W/L, échelle), valeur déjà multipliée"""
        ech, wl = c.R.randrange(4), c.R.randrange(2)
        v = c.R.randint(-petit, petit)
        r = (c.R.getrandbits(16) << 16 | v & 0xffff) if not wl else v & M32
        if c.R.random() < 0.25: b = 0x8000 | c.reg_a(val=r) << 12
        else: b = c.reg_d(r, L) << 12
        return b | wl << 11 | ech << 9, v << ech

    def ea(c, m, t, k, val=None, cible=None, n=None):
        """prépare le mode m pour un opérande de t octets valant val (ou d'adresse « cible ») ; k : numéro du premier mot
        d'extension dans le cas. Rend (les 6 bits, [mots d'extension])."""
        R = c.R
        n = n or t
        if m == 'd': return c.reg_d(val, t), []
        if m == 'a': return 8 | c.reg_a(val=val if t == L else R.getrandbits(16) << 16 | val & 0xffff), []
        if m == '#': return 0x3c, [val & 0xff | R.choice([0, 0xff00 if val & 0x80 else 0])] if t == B else [val & 0xffff] if t == W else [val >> 16, val & 0xffff]
        if m[0] == 's' and cible is None:                                    # par A7
            if m == 's-':
                bas = PILE - 16
                c.am[7] = bas + (2 if t == B else n)
                if t == B: c.trou = bas + 1
                if val is not None: c.ecrire(bas, (val & ((1 << 8 * n) - 1)).to_bytes(n, 'big'))
                return 0x27, []
            c.am[7] = bas = PILE - 16
            dep = R.randrange(0, 40) & ~1 if m == 's16' else 0
            if val is not None: c.ecrire(bas + dep, (val & ((1 << 8 * n) - 1)).to_bytes(n, 'big'))
            return {'s': (0x17, []), 's+': (0x1f, []), 's16': (0x2f, [dep])}[m]
        T = cible if cible is not None else c.place(n, val)
        if m in ('(a)', 's'): return 0x10 | c.reg_a(T), []
        if m == '+': return 0x18 | c.reg_a(T), []
        if m == '-': return 0x20 | c.reg_a(T + t), []
        if m in ('d16', 's16'):
            e = R.choice([R.randint(-0x3000, 0x3000), R.randint(-64, 64), 0x7fff, -0x8000])
            return 0x28 | c.reg_a(T - e), [e & 0xffff]
        if m == 'w': return 0x38, [R.choice([0x7ffe, 0x8000, 0xfffe, 0x0100, R.getrandbits(16) & ~1])]
        if m == 'l': c.rel.append(k); return 0x39, [T >> 16 & 0xffff, T & 0xffff]
        if m == 'pd': return 0x3a, [(T - c.pos(k)) & 0xffff]
        if m == 'x':
            b, v = c.index()
            e = R.randint(-128, 127)
            return 0x30 | c.reg_a(T - e - v), [b | e & 0xff]
        if m == 'px':                                                        # d8(PC,Xn) : l'index fait le chemin
            ech, wl, e = R.randrange(4), R.randrange(2), R.randint(-128, 120)
            v = T - c.pos(k) - e
            e += v & ((1 << ech) - 1)
            v = (T - c.pos(k) - e) >> ech
            if e > 127: return c.ea('pd', t, k, val, T)
            r = c.reg_d(R.getrandbits(16) << 16 | v & 0xffff if not wl else v & M32, L)
            return 0x3b, [r << 12 | wl << 11 | ech << 9 | e & 0xff]
        # ---- extension complète (68020) : 'X' (bd,An,Xn), 'M' en mémoire ([bd,An,Xn],od) ; 'pX', 'pM' : par PC
        pc, indirect = m[0] == 'p', m[-1] == 'M'
        ecrit = 0x100
        v = 0
        sans_index = R.random() < 0.25
        if sans_index: ecrit |= 0x40 | R.randrange(8) << 12
        else:
            b, v = c.index()
            ecrit |= b
        sans_base = R.random() < 0.2
        base = 0
        if sans_base: ecrit |= 0x80
        elif pc: base = c.pos(k)
        apres = 0
        od = []
        if indirect:                                                         # l'adresse est lue en mémoire
            post = not sans_index and R.random() < 0.5
            f = R.choice([1, 2, 3])
            e = 0 if f == 1 else R.randint(-0x2000, 0x2000)
            od = [] if f == 1 else [e & 0xffff] if f == 2 else [e >> 16 & 0xffff, e & 0xffff]
            ecrit |= f | (4 if post else 0)
            p = c.pointeur(T - e - (v if post else 0))
            apres, T = (v if post else 0), p
            if post: v = 0
        reste = T - v                                                        # base + bd doit valoir ceci
        if sans_base:                                                        # bd absolu (adresse complète)
            ecrit |= 0x30; c.rel.append(k + 1)
            bd = [reste >> 16 & 0xffff, reste & 0xffff]
            a = R.randrange(7)
        elif pc:
            e = reste - base
            f = R.choice([2, 3]) if -0x8000 <= e < 0x8000 else 3
            ecrit |= f << 4
            bd = [e & 0xffff] if f == 2 else [e >> 16 & 0xffff, e & 0xffff]
        else:
            f = R.choice([1, 2, 3])
            e = 0 if f == 1 else R.randint(-0x3000, 0x3000)
            ecrit |= f << 4
            bd = [] if f == 1 else [e & 0xffff] if f == 2 else [e >> 16 & 0xffff, e & 0xffff]
            a = c.reg_a(reste - e)
        return (0x3b if pc else 0x30 | a), [ecrit] + bd + od


class Generateur:
    def __init__(G, nom, meta): G.R, G.meta, G.nom = random.Random(zlib.crc32(nom.encode())), meta, nom
    def val(G, t):
        return G.R.choice(SPECIAUX[t]) if G.R.random() < 0.5 else G.R.getrandbits(8 * t)
    def cas(G): return Cas(G)


def simple(G, ajoute, nom, code, modes, t, ecrit=False, n=1, val=None, vague=0):
    """instruction à un seul opérande en mémoire ou registre"""
    for m in modes:
        for _ in range(n):
            c = G.cas()
            c.vague = vague
            e, x = c.ea(m, t, 1, G.val(t) if val is None else val())
            c.mots = [code | e] + x
            ajoute(c, nom)


SUF = {B: '.b', W: '.w', L: '.l'}


# ------------------------------------------------------------------ déplacements
def g_move(G, ajoute):
    R = G.R
    for t, z in ((B, 1), (W, 3), (L, 2)):
        for s in TOUS:
            if s == 'a' and t == B: continue
            for d in ['d'] + ECRIT:
                if s[0] == 's' and d[0] == 's': continue                  # A7 des deux côtés : plus bas
                for _ in range(2):
                    c = G.cas()
                    es, xs = c.ea(s, t, 1, G.val(t))
                    if d == 'd': ed, xd = R.randrange(8), []
                    else: ed, xd = c.ea(d, t, 1 + len(xs))
                    c.mots = [z << 12 | (ed & 7) << 9 | (ed >> 3) << 6 | es] + xs + xd
                    ajoute(c, 'move' + SUF[t])
    for t, z in ((W, 3), (L, 2)):
        for s in TOUS:
            for _ in range(3):
                c = G.cas()
                es, xs = c.ea(s, t, 1, G.val(t))
                c.mots = [z << 12 | R.randrange(7) << 9 | 1 << 6 | es] + xs
                ajoute(c, 'movea' + SUF[t])
    for _ in range(60):
        c = G.cas(); c.mots = [0x7000 | R.randrange(8) << 9 | G.val(B)]; ajoute(c, 'moveq')
    # ---- le même registre des deux côtés, A7 et les octets : les pièges d'un traducteur
    def pareil(nom, mots, a={}, npile=255, trou=None):
        for _ in range(2):
            c = G.cas()
            c.npile, c.trou = npile, trou                                 # place prise sur la pile sans y écrire : pas comparée
            for r, v in a.items(): c.am[r] = v
            c.ecrire(DONNEES + 0x100, bytes(R.getrandbits(8) for _ in range(16)))
            c.ecrire(PILE - 8, bytes(R.getrandbits(8) for _ in range(16)))
            c.mots = list(mots); ajoute(c, nom)
    D = DONNEES + 0x104
    pareil('move.l', [0x20c8], a={0: D}); pareil('move.l', [0x2108], a={0: D}); pareil('move.l', [0x2088], a={0: D})      # a0,(a0)+ ; a0,-(a0) ; a0,(a0)
    pareil('move.w', [0x30c8], a={0: D}); pareil('move.w', [0x3108], a={0: D})
    pareil('move.l', [0x2148, 8], a={0: D}); pareil('move.l', [0x21a8, 4, 0x0000], a={0: D})
    pareil('move.l', [0x20d8], a={0: D}); pareil('move.l', [0x2120], a={0: D}); pareil('move.l', [0x2098], a={0: D})      # (a0)+,(a0)+ ; -(a0),-(a0) ; (a0)+,(a0)
    pareil('move.l', [0x20a0], a={0: D}); pareil('move.l', [0x2158, 4], a={0: D}); pareil('move.w', [0x3158, 4], a={0: D})
    pareil('move.b', [0x10d8], a={0: D}); pareil('move.b', [0x1120], a={0: D}); pareil('move.b', [0x1158, 5], a={0: D})
    pareil('movea.l', [0x2050], a={0: D}); pareil('movea.l', [0x2058], a={0: D}); pareil('movea.l', [0x2060], a={0: D})    # (a0),a0 ; (a0)+,a0 ; -(a0),a0
    pareil('movea.w', [0x3058], a={0: D}); pareil('movea.w', [0x3060], a={0: D}); pareil('movea.w', [0x3048])
    pareil('move.b', [0x1f00], a={7: PILE - 4}, trou=PILE - 5); pareil('move.b', [0x101f], a={7: PILE - 4}); pareil('move.b', [0x1ed8], a={7: PILE - 4, 0: D})
    pareil('move.b', [0x10df], a={7: PILE - 4, 0: D}); pareil('move.b', [0x1f1f], a={7: PILE - 4}); pareil('move.b', [0x1edf], a={7: PILE - 4})
    pareil('move.l', [0x2f0f], a={7: PILE - 4}); pareil('move.l', [0x2e8f], a={7: PILE - 4}); pareil('move.l', [0x2f1f], a={7: PILE - 4})
    pareil('move.l', [0x2edf], a={7: PILE - 8}); pareil('move.w', [0x3f1f], a={7: PILE - 4}); pareil('move.l', [0x2f57, 4], a={7: PILE - 8})
    pareil('move.l', [0x2f6f, 4, 0], a={7: PILE - 8}); pareil('move.l', [0x200f], a={7: PILE - 32}, npile=0); pareil('movea.l', [0x2e48], a={0: PILE - 64}, npile=0)
    pareil('addq.b', [0x521f], a={7: PILE - 4}); pareil('clr.b', [0x4227], a={7: PILE - 4}, trou=PILE - 5); pareil('tst.b', [0x4a1f], a={7: PILE - 4})
    pareil('addq.l', [0x508f], a={7: PILE - 32}, npile=0); pareil('subq.w', [0x514f], a={7: PILE - 32}, npile=0); pareil('lea', [0x4fef, 0xffe0], a={7: PILE - 32}, npile=0)
    pareil('adda.w', [0xdefc, 0x0010], a={7: PILE - 32}, npile=0); pareil('suba.l', [0x9ffc, 0, 0x20], a={7: PILE - 32}, npile=0)


def g_divers(G, ajoute):
    """EXG, SWAP, EXT, LEA, PEA, LINK, UNLK, MOVEM, MOVEP"""
    R = G.R
    for op in (0x08, 0x09, 0x11):
        for _ in range(20):
            c = G.cas(); x, y = R.randrange(8 if op != 0x09 else 7), R.randrange(7 if op != 0x08 else 8)
            c.mots = [0xc100 | x << 9 | op << 3 | y]
            for i in range(8): c.d[i] = G.val(L)
            for i in range(7): c.a[i] = G.val(L)
            ajoute(c, 'exg')
    for nom, code, t in (('swap', 0x4840, L), ('ext.w', 0x4880, B), ('ext.l', 0x48c0, W), ('extb.l', 0x49c0, B)):
        for _ in range(24):
            c = G.cas(); c.mots = [code | c.reg_d(G.val(t), t)]; ajoute(c, nom)
    for m in CTRL + ['w']:
        for _ in range(5):
            c = G.cas(); e, x = c.ea(m, L, 1); c.mots = [0x41c0 | R.randrange(7) << 9 | e] + x; ajoute(c, 'lea')
            c = G.cas(); e, x = c.ea(m, L, 1); c.mots = [0x4840 | e] + x; ajoute(c, 'pea')
    for _ in range(16):
        c = G.cas(); e = -2 * R.randrange(0, 100); c.npile = 4; c.mots = [0x4e50 | R.randrange(7), e & 0xffff]; ajoute(c, 'link.w')
        c = G.cas(); e = -2 * R.randrange(0, 100); c.npile = 4; c.mots = [0x4808 | R.randrange(7), e >> 16 & 0xffff, e & 0xffff]; ajoute(c, 'link.l')
        c = G.cas(); r = R.randrange(7); c.am[r] = PILE - 32 + 4 * R.randrange(8); c.am[7] = c.am[r] - 8 * R.randrange(5)
        c.ecrire(c.am[r], G.val(L).to_bytes(4, 'big')); c.mots = [0x4e58 | r]; ajoute(c, 'unlk')
    for t in (W, L):
        for m in ['(a)', '-', 'd16', 'x', 'X', 'M', 'l', 's-', 's16']:                    # registres vers mémoire
            for _ in range(6):
                c = G.cas(); liste = R.getrandbits(16) & (R.getrandbits(16) | 0x0101) or 1
                n = bin(liste).count('1') * t
                if m == '-': dep = c.place(max(n, 2), impair=0); r = c.reg_a(dep + n); e, x = 0x20 | r, []
                elif m == 's-': c.am[7] = PILE; e, x = 0x27, []
                else: e, x = c.ea(m, t, 2, n=max(n, t))
                masque = int('{:016b}'.format(liste)[::-1], 2) if e >> 3 == 4 else liste
                c.mots = [0x4880 | (t == L) << 6 | e, masque] + x; ajoute(c, 'movem' + SUF[t])
        for m in ['(a)', '+', 'd16', 'x', 'X', 'M', 'l', 's+', 's16'] + PCREL:            # mémoire vers registres
            for _ in range(6):
                c = G.cas(); liste = R.getrandbits(15) & (R.getrandbits(15) | 0x0101) or 1
                n = bin(liste).count('1') * t
                e, x = c.ea(m, t, 2, R.getrandbits(8 * n), n=n)
                c.mots = [0x4c80 | (t == L) << 6 | e, liste] + x; ajoute(c, 'movem' + SUF[t])
    for op, nom in ((4, 'movep.w'), (5, 'movep.l'), (6, 'movep.w'), (7, 'movep.l')):
        for _ in range(10):
            c = G.cas(); T = c.place(8, R.getrandbits(64), 0.5); e = R.randint(-0x3000, 0x3000)
            c.mots = [0x0108 | R.randrange(8) << 9 | (op - 4) << 6 | c.reg_a(T - e), e & 0xffff]; ajoute(c, nom)


# ------------------------------------------------------------------ calcul entier
def g_calcul(G, ajoute):
    R = G.R
    for nom, code in (('add', 0xd000), ('sub', 0x9000), ('cmp', 0xb000), ('and', 0xc000), ('or', 0x8000)):
        for t in (B, W, L):
            for m in TOUS if nom in ('add', 'sub', 'cmp') else DONN:
                if m == 'a' and t == B: continue
                for _ in range(3):
                    c = G.cas(); e, x = c.ea(m, t, 1, G.val(t)); r = c.reg_d(G.val(t), t, 0.1)
                    c.mots = [code | r << 9 | SZ[t] << 6 | e] + x; ajoute(c, nom + SUF[t])
            if nom != 'cmp':
                for m in MEM:
                    for _ in range(2):
                        c = G.cas(); e, x = c.ea(m, t, 1, G.val(t)); r = c.reg_d(G.val(t), t, 0.1)
                        c.mots = [code | r << 9 | 0x100 | SZ[t] << 6 | e] + x; ajoute(c, nom + SUF[t])
        if nom in ('add', 'sub', 'cmp'):
            for t in (W, L):
                for m in TOUS:
                    for _ in range(3):
                        c = G.cas(); e, x = c.ea(m, t, 1, G.val(t)); r = c.reg_a(val=G.val(L))
                        c.mots = [code | r << 9 | (t == L) << 8 | 0xc0 | e] + x; ajoute(c, nom + 'a' + SUF[t])
    for t in (B, W, L):
        for m in ['d'] + MEM:
            for _ in range(2):
                c = G.cas(); e, x = c.ea(m, t, 1, G.val(t)); r = c.reg_d(G.val(t), t, 0.1)
                c.mots = [0xb100 | r << 9 | SZ[t] << 6 | e] + x; ajoute(c, 'eor' + SUF[t])
            for nom, code in (('addi', 0x0600), ('subi', 0x0400), ('andi', 0x0200), ('ori', 0), ('eori', 0x0a00), ('cmpi', 0x0c00)):
                for mm in [m] + ([R.choice(PCREL)] if nom == 'cmpi' and m in MEM[:4] else []):
                    for _ in range(2):
                        c = G.cas(); imm = G.val(t); i = [imm >> 16, imm & 0xffff] if t == L else [imm]
                        e, x = c.ea(mm, t, 1 + len(i), G.val(t))
                        c.mots = [code | SZ[t] << 6 | e] + i + x; ajoute(c, nom + SUF[t])
            for nom, code in (('addq', 0x5000), ('subq', 0x5100)):
                for _ in range(2):
                    c = G.cas(); e, x = c.ea(m, t, 1, G.val(t)); c.mots = [code | R.randrange(8) << 9 | SZ[t] << 6 | e] + x; ajoute(c, nom + SUF[t])
        for nom, code in (('neg', 0x4400), ('negx', 0x4000), ('not', 0x4600), ('clr', 0x4200)):
            simple(G, ajoute, nom + SUF[t], code | SZ[t] << 6, ['d'] * 3 + (ECRIT if nom == 'clr' else MEM), t, n=2)
        simple(G, ajoute, 'tst' + SUF[t], 0x4a00 | SZ[t] << 6, (['a'] if t != B else []) + ['d'] * 3 + MEM + PCREL + ['#'], t, n=2)
        for nom, code in (('addx', 0xd100), ('subx', 0x9100)):
            for _ in range(24):
                c = G.cas(); y = c.reg_d(G.val(t), t); r = c.reg_d(G.val(t), t, 0.1); c.mots = [code | r << 9 | SZ[t] << 6 | y]; ajoute(c, nom + SUF[t])
            for _ in range(12):                                          # -(Ay),-(Ax)
                c = G.cas(); y = c.reg_a(c.place(t, G.val(t)) + t); r = c.reg_a(c.place(t, G.val(t)) + t)
                c.mots = [code | r << 9 | SZ[t] << 6 | 8 | y]; ajoute(c, nom + SUF[t])
        for _ in range(12):
            c = G.cas(); y = c.reg_a(c.place(t, G.val(t))); r = c.reg_a(c.place(t, G.val(t))); c.mots = [0xb108 | r << 9 | SZ[t] << 6 | y]; ajoute(c, 'cmpm' + SUF[t])
        if t != B:
            for nom, code in (('addq', 0x5008), ('subq', 0x5108)):         # sur An : 32 bits, sans drapeaux
                for _ in range(8):
                    c = G.cas(); c.mots = [code | R.randrange(8) << 9 | SZ[t] << 6 | c.reg_a(val=G.val(L))]; ajoute(c, nom + SUF[t])
    for t in (B, W, L):                                                   # même registre : zéro attendu, X gardé
        for code in (0xd000, 0x9000, 0xb000, 0xb100, 0xc000, 0x8000):
            c = G.cas(); r = c.reg_d(G.val(t), t); c.mots = [code | r << 9 | SZ[t] << 6 | r]; ajoute(c, {0xd000: 'add', 0x9000: 'sub', 0xb000: 'cmp', 0xb100: 'eor', 0xc000: 'and', 0x8000: 'or'}[code] + SUF[t])


def g_muldiv(G, ajoute):
    R = G.R
    for nom, code in (('mulu.w', 0xc0c0), ('muls.w', 0xc1c0)):
        for m in ['d'] * 6 + DONN * 2:
            c = G.cas(); e, x = c.ea(m, W, 1, G.val(W)); r = c.reg_d(G.val(W), W, 0.1); c.mots = [code | r << 9 | e] + x; ajoute(c, nom)
    for nom, code, signe in (('divu.w', 0x80c0, 0), ('divs.w', 0x81c0, 1)):
        for m in ['d'] * 12 + DONN * 3:
            c = G.cas(); s = G.val(W) or 3; e, x = c.ea(m, W, 1, s)
            v = G.val(L) if R.random() < 0.4 else R.getrandbits(32) >> R.randrange(0, 24)
            r = c.reg_d(v, L); c.mots = [code | r << 9 | e] + x
            a, b = (v - (v >> 31 << 32), s - (s >> 15 << 16)) if signe else (v, s)
            q = abs(a) // abs(b) * (1 if (a < 0) == (b < 0) else -1)
            if not (-0x8000 <= q <= 0x7fff if signe else q <= 0xffff): c.vague = N_ | Z_; c.notes['depassement'] = 'N et Z non definis'
            ajoute(c, nom)
    for signe in (0, 1):
        for m in ['d'] * 8 + DONN * 2:
            for q64 in (0, 1):
                c = G.cas(); e, x = c.ea(m, L, 2, G.val(L) if R.random() < 0.6 else R.getrandbits(32) >> R.randrange(31)); dl = c.reg_d(G.val(L) if R.random() < 0.6 else R.getrandbits(32) >> R.randrange(31)); dh = c.reg_d()
                c.mots = [0x4c00 | e, dl << 12 | signe << 11 | q64 << 10 | dh] + x; ajoute(c, ('muls' if signe else 'mulu') + '.l')
        for m in ['d'] * 8 + DONN * 3:
            for q64 in (0, 1, 2):                                         # 32/32 ; 64/32 ; 32/32 avec reste
                c = G.cas(); s = G.val(L) if R.random() < 0.5 else R.getrandbits(32) >> R.randrange(31)
                s = s or 5
                e, x = c.ea(m, L, 2, s); v = G.val(L); dq = c.reg_d(v)
                h = 0
                if q64 == 1:
                    h = R.choice([0, R.getrandbits(32) % s, G.val(L), M32 if v >> 31 else 0]); dr = c.reg_d(h)
                elif q64 == 2: dr = c.reg_d()
                else: dr = dq
                c.mots = [0x4c40 | e, dq << 12 | signe << 11 | (q64 == 1) << 10 | dr] + x
                n = h << 32 | v if q64 == 1 else v
                bits = 64 if q64 == 1 else 32
                a, b = (n - (n >> (bits - 1) << bits), s - (s >> 31 << 32)) if signe else (n, s)
                q = abs(a) // abs(b) * (1 if (a < 0) == (b < 0) else -1)
                if not (-0x80000000 <= q <= 0x7fffffff if signe else q <= M32): c.vague = N_ | Z_; c.notes['depassement'] = 'N et Z non definis'
                ajoute(c, ('divs' if signe else 'divu') + ('l' if q64 == 2 else '') + '.l')


def g_decalage(G, ajoute):
    R = G.R
    for ty, nom in enumerate(('as', 'ls', 'rox', 'ro')):
        for g in (0, 1):
            op = nom + 'rl'[g]
            for t in (B, W, L):
                for _ in range(16):
                    c = G.cas(); c.mots = [0xe000 | R.randrange(8) << 9 | g << 8 | SZ[t] << 6 | ty << 3 | c.reg_d(G.val(t), t)]; ajoute(c, op + SUF[t])
                for cpt in [0, 1, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64] + [R.getrandbits(6) for _ in range(9)]:
                    c = G.cas(); r = c.reg_d(G.val(t), t); k = c.reg_d(cpt | R.choice([0, 0x40, 0x80, 0xffffff00]), L, 0.04)
                    c.mots = [0xe020 | k << 9 | g << 8 | SZ[t] << 6 | ty << 3 | r]; ajoute(c, op + SUF[t])
            simple(G, ajoute, op + '.w', 0xe0c0 | ty << 9 | g << 8, MEM, W, n=2)


def g_bits(G, ajoute):
    R = G.R
    for o, nom in enumerate(('btst', 'bchg', 'bclr', 'bset')):
        for m in ['d'] * 6 + MEM + (PCREL if o == 0 else []):
            for stat in (0, 1):
                c = G.cas(); t = L if m == 'd' else B
                n = R.choice([R.randrange(8), R.randrange(32), R.getrandbits(8)])
                e, x = c.ea(m, t, 1 + stat, G.val(t))
                if stat: c.mots = [0x0800 | o << 6 | e, n] + x
                else: c.mots = [0x0100 | c.reg_d(n, B, 0.1) << 9 | o << 6 | e] + x
                ajoute(c, nom)
    c = G.cas(); e, x = c.ea('#', B, 1, 0xa5); c.mots = [0x0100 | c.reg_d(5, B) << 9 | e] + x; ajoute(c, 'btst')
    for cc in range(16):
        for f in range(16):                                               # toutes les conditions, tous les drapeaux
            c = G.cas(); c.ccr = f | R.randrange(2) << 4; e, x = c.ea(R.choice(['d', 'd'] + ECRIT), B, 1, G.val(B)); c.mots = [0x50c0 | cc << 8 | e] + x; ajoute(c, 'scc')
    simple(G, ajoute, 'tas', 0x4ac0, ['d'] * 6 + MEM, B, n=3)


def g_champs(G, ajoute):
    R = G.R
    noms = ('bftst', 'bfextu', 'bfchg', 'bfexts', 'bfclr', 'bfffo', 'bfset', 'bfins')
    for o, nom in enumerate(noms):
        lire = o in (0, 1, 3, 5)
        for m in ['d'] * 14 + (CTRL if lire else CTRL_M) * 2:
            c = G.cas()
            doff, dlar = R.random() < 0.5, R.random() < 0.5
            larg = R.choice([1, 8, 16, 31, 32, R.randint(1, 32)])
            if m == 'd':
                dec = R.choice([0, 1, 31, R.randrange(32)]) if not doff else R.choice([R.randrange(32), 32 + R.randrange(64), -R.randrange(1, 64)])
                e, x = c.ea('d', L, 2, R.choice([G.val(L), 0, 1 << R.randrange(32)]))
            else:
                dec = R.randrange(32) if not doff else R.randint(-200, 200)
                n = 24 if m[0] == 's' else 8
                T = None
                if m[0] == 's':
                    dec = R.randrange(32)
                    e, x = c.ea(m, L, 2, R.getrandbits(8 * n), n=n)
                else:
                    T = c.place(8, R.choice([R.getrandbits(64), 0, 1 << R.randrange(64)]), 0.4)
                    e, x = c.ea(m, L, 2, cible=T - (dec >> 3))
            ext = R.randrange(8) << 12 if o in (1, 3, 5) else 0
            if o == 7: ext = c.reg_d(G.val(L), L, 0.05) << 12
            ext |= (0x800 | c.reg_d(dec & M32) << 6) if doff else dec << 6
            ext |= (0x20 | c.reg_d(larg % 32 | R.getrandbits(26) << 5 & M32)) if dlar else larg % 32
            c.mots = [0xe8c0 | o << 8 | e, ext] + x
            ajoute(c, nom)


def g_bcd(G, ajoute):
    R = G.R
    bcd = lambda: R.randrange(10) << 4 | R.randrange(10)
    for nom, code in (('abcd', 0xc100), ('sbcd', 0x8100)):
        for _ in range(60):
            c = G.cas(); c.vague = N_ | V_; faux = R.random() < 0.12
            v = (lambda: R.getrandbits(8)) if faux else bcd
            if faux: c.notes['bcd'] = 'estimate: chiffres BCD invalides, resultat non defini'
            if R.random() < 0.6: y = c.reg_d(v(), B); c.mots = [code | c.reg_d(v(), B, 0.1) << 9 | y]
            else: y = c.reg_a(c.place(1, v()) + 1); c.mots = [code | c.reg_a(c.place(1, v()) + 1) << 9 | 8 | y]
            ajoute(c, nom)
    simple(G, ajoute, 'nbcd', 0x4800, ['d'] * 12 + MEM, B, n=2, val=bcd, vague=N_ | V_)
    for nom, code, ts, td in (('pack', 0x8140, W, B), ('unpk', 0x8180, B, W)):
        for _ in range(30):
            c = G.cas(); aj = R.choice([0, 0x3030, 0xcfd0, R.getrandbits(16)])
            if R.random() < 0.5: y = c.reg_d(G.val(ts), ts); c.mots = [code | c.reg_d(G.val(td), td, 0.1) << 9 | y, aj]
            else: y = c.reg_a(c.place(ts, G.val(ts)) + ts); c.mots = [code | c.reg_a(c.place(td) + td) << 9 | 8 | y, aj]
            ajoute(c, nom)


def g_ccr(G, ajoute):
    R = G.R
    for nom, code in (('andi.ccr', 0x023c), ('ori.ccr', 0x003c), ('eori.ccr', 0x0a3c)):
        for _ in range(32): c = G.cas(); c.mots = [code, R.getrandbits(5)]; ajoute(c, nom)
    for m in ['d'] * 12 + DONN * 2:                                       # bits 5 à 15 : ignorés
        c = G.cas(); e, x = c.ea(m, W, 1, R.getrandbits(16) if R.random() < 0.5 else R.getrandbits(5)); c.mots = [0x44c0 | e] + x; ajoute(c, 'move.to.ccr')
    for f in range(32): c = G.cas(); c.ccr = f; c.mots = [0x42c0 | c.reg_d(G.val(L))]; ajoute(c, 'move.from.ccr')
    for m in ECRIT * 2: c = G.cas(); e, x = c.ea(m, W, 1, G.val(W)); c.mots = [0x42c0 | e] + x; ajoute(c, 'move.from.ccr')


# ------------------------------------------------------------------ branchements
NOP, FIN = 0x4e71, None
def g_branche(G, ajoute):
    R = G.R
    def bouts(c, saut, taille):                                         # saut par-dessus « moveq #n,d7 » (ou non)
        n = R.randrange(1, 100)
        c.d[7] = 0
        c.mots = saut + [0x7e00 | n, NOP]
    for cc in range(16):
        if cc == 1: continue                                            # (BSR : plus bas)
        for f in range(16):
            c = G.cas(); c.ccr = f | R.randrange(2) << 4; t = R.randrange(3)
            s = [[0x6000 | cc << 8 | 2], [0x6000 | cc << 8, 4], [0x60ff | cc << 8, 0, 6]][t]
            bouts(c, s, t); ajoute(c, ('bra' if cc == 0 else 'bcc') + '.bwl'[0] + 'bwl'[t])
        for f in range(8):                                              # DBcc : boucle courte
            c = G.cas(); c.ccr = R.getrandbits(5); r = R.randrange(6); c.d[r] = R.getrandbits(16) << 16 | R.choice([0, 1, 2, 5, 9])
            c.d[7] = 0
            c.mots = [0x5287, 0x50c8 | cc << 8 | r, 0xfffc]               # addq.l #1,d7 ; dbcc dr,-4 (les drapeaux : ceux d'addq)
            ajoute(c, 'dbcc')
        for op, x in ((2, [0x1234]), (3, [0x1234, 0x5678]), (4, [])):     # TRAPcc dont la condition est fausse
            for f in range(16):
                n, z, v, k = f >> 3 & 1, f >> 2 & 1, f >> 1 & 1, f & 1
                vrai = [1, 0, not k and not z, k or z, not k, k, not z, z, not v, v, not n, n, n == v, n != v, n == v and not z, z or n != v][cc]
                if vrai or R.random() < 0.6: continue
                c = G.cas(); c.ccr = f | R.randrange(2) << 4; c.mots = [0x50f8 | cc << 8 | op] + x; ajoute(c, 'trapcc')
    for _ in range(16):                                                 # DBF : un tour de moins que le compte + 1
        c = G.cas(); r = R.randrange(6); c.d[r] = R.getrandbits(16) << 16 | R.randrange(20); c.d[7] = 0
        c.mots = [0x5287, 0x51c8 | r, 0xfffc]; ajoute(c, 'dbf')
    # ---- appels : l'appelé note l'adresse de retour dans d6 et compte dans d7
    def appel(c, saut):                                                 # saut ; addq.l #1,d7 ; bra.s fin ; nop ; [appelé] move.l (sp),d6 ; addq.l #2,d7 ; rts
        c.d[7] = 0
        c.mots = saut + [0x5287, 0x6008, NOP, 0x2c17, 0x5487, 0x4e75]
    for t in range(3):
        for _ in range(8):
            c = G.cas(); appel(c, [[0x6106], [0x6100, 8], [0x61ff, 0, 10]][t]); ajoute(c, 'bsr.' + 'bwl'[t])
    for m in CTRL:
        if m[0] == 's': continue
        for _ in range(6):
            etat, dep = R.getstate(), len(G.meta)                         # la cible dépend de la longueur : deux passes
            for lon in range(1, 9):
                R.setstate(etat)
                c = G.cas(); c.dpris = [6, 7]
                e, x = c.ea(m, L, 1, cible=c.pos(lon + 3))
                if len(x) + 1 == lon: break
            appel(c, [0x4e80 | e] + x); ajoute(c, 'jsr')
            etat = R.getstate()
            for lon in range(1, 9):
                R.setstate(etat)
                c = G.cas(); c.dpris = [6, 7]
                e, x = c.ea(m, L, 1, cible=c.pos(lon + 1))
                if len(x) + 1 == lon: break
            c.d[7] = 0; c.mots = [0x4ec0 | e] + x + [0x7e11, NOP]; ajoute(c, 'jmp')
    for _ in range(8):                                                  # retours : l'adresse est sur la pile
        for nom in ('rts', 'rtd', 'rtr'):
            c = G.cas(); c.d[7] = 0; dep = PILE - 16; c.am[7] = dep
            saut = {'rts': [0x4e75], 'rtd': [0x4e74, 2 * R.randrange(0, 8)], 'rtr': [0x4e77]}[nom]
            if nom == 'rtr': c.ecrire(dep, struct.pack('>H', R.getrandbits(16))); dep += 2
            c.ptr[dep] = c.pos(len(saut) + 1)
            c.mots = saut + [0x7e22, NOP]; ajoute(c, nom)
    c = G.cas(); c.mots = [NOP]; ajoute(c, 'nop')


def g_multi(G, ajoute):
    """CAS, CAS2, CMP2, CHK2 et CHK dans les bornes"""
    R = G.R
    for t, z in ((B, 1), (W, 2), (L, 3)):
        for m in MEM * 3:
            c = G.cas(); v = G.val(t); e, x = c.ea(m, t, 2, v); du = c.reg_d(G.val(t), t); dc = c.reg_d(v if R.random() < 0.5 else G.val(t), t)
            c.mots = [0x08c0 | z << 9 | e, du << 6 | dc] + x; ajoute(c, 'cas' + SUF[t])
        if t != B:
            for _ in range(24):
                c = G.cas(); v = [G.val(t), G.val(t)]; T = [c.place(t, v[0], 0), c.place(t, v[1], 0)]; q = R.random()
                r = [c.reg_a(T[0]), c.reg_a(T[1])]
                dc = [c.reg_d(v[0] if q < 0.7 else G.val(t), t), c.reg_d(v[1] if q < 0.4 or q > 0.7 else G.val(t), t)]; du = [c.reg_d(G.val(t), t), c.reg_d(G.val(t), t)]
                c.mots = [0x0cfc | (t == L) << 9] + [0x8000 | r[i] << 12 | du[i] << 6 | dc[i] for i in (0, 1)]; ajoute(c, 'cas2' + SUF[t])
        for nom, k in (('cmp2', 0), ('chk2', 0x800)):
            for m in CTRL * 2:
                c = G.cas(); c.vague = N_ | V_; mx = 1 << 8 * t; signe = R.random() < 0.5
                lim = sorted(R.choice(SPECIAUX[t] + [R.getrandbits(8 * t)] * 3) for _ in range(2)) if not signe else \
                    sorted((R.choice(SPECIAUX[t] + [R.getrandbits(8 * t)] * 3) for _ in range(2)), key=lambda q: q - (q >> (8 * t - 1)) * mx)
                bas, haut = lim
                n = (haut - bas) % mx
                dedans = nom == 'chk2' or R.random() < 0.5
                v = R.choice([bas, haut, (bas + (R.randrange(n + 1))) % mx]) if dedans else G.val(t)
                e, x = c.ea(m, t, 2, bas << 8 * t | haut, n=2 * t)
                if R.random() < 0.6: r = c.reg_d(v, t) << 12
                else:                                                   # An : bornes étendues à 32 bits, comparaison entière
                    ext = lambda q: (q - (q >> (8 * t - 1)) * mx) & M32
                    b2, h2 = ext(bas), ext(haut)
                    if b2 > h2 and b2 - (b2 >> 31 << 32) > h2 - (h2 >> 31 << 32): continue
                    r = 0x8000 | c.reg_a(val=R.choice([b2, h2]) if dedans else G.val(L)) << 12
                c.mots = [0x00c0 | {B: 0, W: 1, L: 2}[t] << 9 | e, r | k] + x; ajoute(c, nom + SUF[t])
    for t, code in ((W, 0x4180), (L, 0x4100)):
        for m in DONN * 2:
            c = G.cas(); c.vague = N_ | Z_ | V_ | C_; h = G.val(t) & ((1 << 8 * t - 1) - 1)
            e, x = c.ea(m, t, 1, h); r = c.reg_d(R.choice([0, h, R.randrange(h + 1)]), t); c.mots = [code | r << 9 | e] + x; ajoute(c, 'chk' + SUF[t])


# ------------------------------------------------------------------ suites d'instructions : les drapeaux qui traversent
def g_suites(G, ajoute):
    """4 à 9 instructions sur les registres : un traducteur calcule les drapeaux plus tard, ou pas du tout ; le X d'une
    addition doit survivre à ce qui ne le touche pas, et servir à l'ADDX, au ROXL ou au NEGX qui suit."""
    R = G.R
    def une(c):
        x, y, t = R.randrange(8), R.randrange(8), R.choice([B, W, L, L])
        z = SZ[t] << 6
        k = R.randrange(24)
        if k < 4: return [R.choice([0xd000, 0x9000, 0xc000, 0x8000]) | x << 9 | z | y]
        if k == 4: return [0xb000 | x << 9 | z | y]
        if k == 5: return [0xb100 | x << 9 | z | y]
        if k < 8: return [R.choice([0xd100, 0x9100]) | x << 9 | z | y]                     # addx, subx
        if k == 8: return [0x4000 | z | y]                                                 # negx
        if k == 9: return [R.choice([0x4400, 0x4600, 0x4200, 0x4a00]) | z | y]
        if k < 12: return [0xe000 | R.randrange(8) << 9 | R.randrange(2) << 8 | z | R.randrange(4) << 3 | y]
        if k == 12: return [0xe020 | x << 9 | R.randrange(2) << 8 | z | R.randrange(4) << 3 | y]
        if k == 13: return [0x7000 | x << 9 | R.getrandbits(8)]
        if k == 14: return [{B: 0x1000, W: 0x3000, L: 0x2000}[t] | x << 9 | y]
        if k == 15: return [0x50c0 | R.randrange(16) << 8 | y]                             # scc
        if k == 16: return [R.choice([0x4840, 0x4880, 0x48c0, 0x49c0]) | y]
        if k == 17: return [R.choice([0xc0c0, 0xc1c0]) | x << 9 | y]
        if k == 18: return [R.choice([0x5000, 0x5100]) | R.randrange(8) << 9 | z | y]
        if k == 19: return [0x2040 | R.randrange(7) << 9 | y]                             # movea.l : aucun drapeau
        if k == 20: return [0x6000 | R.randrange(2, 16) << 8 | 2, 0x5280 | y]              # bcc par-dessus un addq
        if k == 21: return [0x0100 | x << 9 | R.randrange(4) << 6 | y]                     # btst... : Z seul
        if k == 22: return [0xc100 | x << 9 | 0x40 | y]                                   # exg : aucun drapeau
        return [R.choice([0x0600, 0x0400, 0x0200, 0x0000, 0x0a00, 0x0c00]) | z | y] + ([G.val(L) >> 16, R.getrandbits(16)] if t == L else [G.val(t)])
    for _ in range(1800):
        c = G.cas()
        for i in range(8): c.d[i] = G.val(L)
        for _ in range(R.randint(4, 9)): c.mots += une(c)
        ajoute(c, 'suite')


# ------------------------------------------------------------------ exceptions : en dernier (vecteurs à nous, un par un)
def g_exceptions(G, ajoute):
    R = G.R
    for nom, code, t in (('divu.w', 0x80c0, W), ('divs.w', 0x81c0, W)):
        for m in ['d', 'd', '(a)', '+', 'd16', '#']:
            c = G.cas(); c.vague = N_ | Z_ | V_ | C_; e, x = c.ea(m, t, 1, 0); c.mots = [code | c.reg_d(G.val(L)) << 9 | e] + x; ajoute(c, nom + '/0')
    for signe in (0, 1):
        for m in ['d', '(a)', '+', '#']:
            c = G.cas(); c.vague = N_ | Z_ | V_ | C_; e, x = c.ea(m, L, 2, 0); dq = c.reg_d(G.val(L)); c.mots = [0x4c40 | e, dq << 12 | signe << 11 | dq] + x; ajoute(c, ('divs' if signe else 'divu') + '.l/0')
    for t, code in ((W, 0x4180), (L, 0x4100)):
        for m in ['d', 'd', '(a)', '+', 'd16', '#']:
            for neg in (0, 1):
                c = G.cas(); c.vague = Z_ | V_ | C_; h = R.randrange(1 << 8 * t - 2); e, x = c.ea(m, t, 1, h)
                r = c.reg_d(-R.randrange(1, 100) if neg else h + R.randrange(1, 100), t); c.mots = [code | r << 9 | e] + x; ajoute(c, 'chk' + SUF[t])
    for t in (B, W, L):
        for m in ['(a)', 'd16', 'l']:
            c = G.cas(); c.vague = N_ | V_; e, x = c.ea(m, t, 2, 0x10 << 8 * t | 0x20, n=2 * t); c.mots = [0x00c0 | {B: 0, W: 1, L: 2}[t] << 9 | e, c.reg_d(R.choice([0x21, 0x0f, 0x70]), t) << 12 | 0x800] + x; ajoute(c, 'chk2' + SUF[t])
    for f in range(4): c = G.cas(); c.ccr = f << 2 | V_; c.mots = [0x4e76]; ajoute(c, 'trapv')
    c = G.cas(); c.ccr = 0; c.mots = [0x4e76]; ajoute(c, 'trapv')
    for op, x in ((2, [0x1234]), (3, [0x1234, 0x5678]), (4, [])):
        for cc, f in ((0, 0), (7, Z_), (5, C_), (6, 0), (12, 0), (13, N_)):
            c = G.cas(); c.ccr = f; c.mots = [0x50f8 | cc << 8 | op] + x; ajoute(c, 'trapcc')
    c = G.cas(); c.mots = [0x4afc]; ajoute(c, 'illegal')


# ------------------------------------------------------------------ coprocesseur 68881 (Basilisk II, vrai 68k) : si Gestalt l'annonce
def etendu(x):
    """un nombre Python au format étendu du 68881 : signe et exposant, 16 bits nuls, mantisse de 64 bits"""
    b, = struct.unpack('>Q', struct.pack('>d', x))
    s, e, m = b >> 63, b >> 52 & 0x7ff, b & (1 << 52) - 1
    if e == 0x7ff: e, m = 0x7fff, (1 << 63 | m << 11 if m else 0)          # infini : mantisse nulle ; NaN silencieux
    elif e or m:
        assert e, 'denormalise'
        e, m = e + 0x3fff - 0x3ff, 1 << 63 | m << 11
    return struct.pack('>HHQ', s << 15 | e, 0, m)
REELS = [0.0, -0.0, 1.0, -1.0, 0.5, 2.0, 1.5, 3.0, 10.0, -7.25, 0.1, 1 / 3, math.pi, -math.e, 1e10, -1e-10, 1e100, -1e-100, 123456789.0, 65535.0,
         65536.5, 2147483647.0, -2147483648.0, 4294967296.0, 0.7071067811865476, 100.5, -101.5, float('inf'), float('-inf'), float('nan')]
F_L, F_S, F_X, F_W, F_D, F_B = 0, 1, 2, 4, 5, 6                         # formats en mémoire
FTAILLE = {F_L: 4, F_S: 4, F_X: 12, F_W: 2, F_D: 8, F_B: 1}
FNOM = {F_L: '.l', F_S: '.s', F_X: '.x', F_W: '.w', F_D: '.d', F_B: '.b'}
def g_fpu(G, ajoute):
    R = G.R
    def reel(): return R.choice(REELS) if R.random() < 0.6 else R.choice([1, -1]) * R.uniform(1, 2) * 2.0 ** R.randint(-40, 40)
    def fini(): 
        while True:
            x = reel()
            if math.isfinite(x): return x
    def memoire(f, x):
        if f == F_X: return etendu(x)
        if f == F_D: return struct.pack('>d', x)
        if f == F_S: return struct.pack('>f', x if not math.isfinite(x) or x == 0 or 1e-37 < abs(x) < 1e38 else 1.25)
        return int(x).to_bytes(FTAILLE[f], 'big', signed=True)
    def eaf(c, m, f, octets, k):                                         # comme ea(), pour 1 à 12 octets
        n = FTAILLE[f]
        if m == '#': b = octets if n > 1 else b'\0' + octets; return 0x3c, list(struct.unpack('>%dH' % (len(b) // 2), b))
        return c.ea(m, n, k, None if octets is None else int.from_bytes(octets, 'big'), n=n)
    def mode(c):                                                         # parfois : arrondi, précision
        if R.random() < 0.25: c.fpcr = R.randrange(4) << 4 | R.choice([0, 0, 1, 2]) << 6
    entier = lambda f: R.choice([0, 1, -1, 7, -100, (1 << 8 * FTAILLE[f] - 1) - 1, -(1 << 8 * FTAILLE[f] - 1)])
    for f in (F_B, F_W, F_L, F_S, F_D, F_X):
        for m in (['d', 'd'] if FTAILLE[f] <= 4 else []) + ['(a)', '+', '-', 'd16', 'x', 'l', 'pd', '#', 's16']:
            c = G.cas(); e, x = eaf(c, m, f, memoire(f, entier(f) if f in (F_B, F_W, F_L) else reel()), 2)     # vers FPn
            c.mots = [0xf200 | e, 0x4000 | f << 10 | R.randrange(8) << 7] + x; mode(c); ajoute(c, 'fmove' + FNOM[f])
        for m in (['d', 'd', 'd'] if FTAILLE[f] <= 4 else []) + ['(a)', '(a)', '+', '-', 'd16', 'x', 'l', 's16']:
            c = G.cas(); e, x = eaf(c, m, f, None, 2); r = R.randrange(8)                                     # FPn vers la mémoire
            c.f[r] = etendu(R.choice([fini(), R.uniform(-130, 130), R.uniform(-33000, 33000), reel()])); c.mots = [0xf200 | e, 0x6000 | f << 10 | r << 7] + x; mode(c); ajoute(c, 'fmove' + FNOM[f])
    DEUX = {'fadd': 0x22, 'fsub': 0x28, 'fmul': 0x23, 'fdiv': 0x20, 'fcmp': 0x38, 'fmod': 0x21, 'frem': 0x25, 'fscale': 0x26, 'fsgldiv': 0x24, 'fsglmul': 0x27}
    UN = {'fmove': 0, 'fint': 1, 'fintrz': 3, 'fsqrt': 4, 'fabs': 0x18, 'fneg': 0x1a, 'fgetexp': 0x1e, 'fgetman': 0x1f, 'ftst': 0x3a}
    TRANS = {'fsinh': 2, 'flognp1': 6, 'fetoxm1': 8, 'ftanh': 9, 'fatan': 0xa, 'fasin': 0xc, 'fatanh': 0xd, 'fsin': 0xe, 'ftan': 0xf, 'fetox': 0x10, 'ftwotox': 0x11,
             'ftentox': 0x12, 'flogn': 0x14, 'flog10': 0x15, 'flog2': 0x16, 'fcosh': 0x19, 'facos': 0x1c, 'fcos': 0x1d}
    for table, n in ((DEUX, 16), (UN, 14), (TRANS, 6)):
        for nom, op in table.items():
            for i in range(n):
                c = G.cas(); s, d = R.randrange(8), R.randrange(8)
                a = R.uniform(-0.95, 0.95) if table is TRANS and i < 4 else reel()
                if nom == 'fscale': a = float(R.randint(-30, 30))
                c.f[d] = etendu(reel()); c.f[s] = etendu(a)
                c.mots = [0xf200, s << 10 | d << 7 | op]
                if i % 4 == 3 and nom != 'fscale':                       # opérande en mémoire
                    f = R.choice([F_S, F_D, F_X]); e, x = eaf(c, R.choice(['(a)', '+', 'd16']), f, memoire(f, a), 2)
                    c.mots = [0xf200 | e, 0x4000 | f << 10 | d << 7 | op] + x
                if table is TRANS: c.notes['fpu'] = 'estimate: fonction transcendante, derniers bits selon la puce'
                mode(c); ajoute(c, nom)
    for i in range(12):                                                 # fsincos fpS,fpC:fpD
        c = G.cas(); s, k, d = R.sample(range(8), 3); c.f[s] = etendu(R.uniform(-3, 3)); c.mots = [0xf200, s << 10 | d << 7 | 0x30 | k]; c.notes['fpu'] = 'estimate: fonction transcendante, derniers bits selon la puce'; ajoute(c, 'fsincos')
    for p in range(32):                                                 # les 32 conditions, sur cinq sortes de nombres
        for x in (-2.5, 0.0, 3.5, float('nan'), float('-inf')):
            c = G.cas(); s = R.randrange(8); c.f[s] = etendu(x); c.mots = [0xf200, s << 10 | 0x3a, 0xf240 | R.randrange(8), p]; ajoute(c, 'fscc')
        for x in (R.choice([-1.0, 1.0]), R.choice([0.0, float('nan')])):
            c = G.cas(); s = R.randrange(8); c.f[s] = etendu(x); c.d[7] = 0; c.mots = [0xf200, s << 10 | 0x3a, 0xf280 | p, 4, 0x7e33, NOP]; ajoute(c, 'fbcc')
    for o in [0, 0xb, 0xc, 0xd, 0xe, 0xf] + list(range(0x30, 0x3c)) * 2:  # (10^512 et au-delà : Basilisk II ne les a pas)
        c = G.cas(); c.mots = [0xf200, 0x5c00 | R.randrange(8) << 7 | o]; mode(c); ajoute(c, 'fmovecr')
    for i in range(10):
        liste = R.randrange(1, 256); n = 12 * bin(liste).count('1')
        c = G.cas()
        for r in range(8): c.f[r] = etendu(fini())
        if i % 2: t = c.place(n, impair=0); c.mots = [0xf200 | 0x10 | c.reg_a(t), 0xf000 | liste]        # vers (An)
        else: t = c.place(n, impair=0); c.mots = [0xf200 | 0x20 | c.reg_a(t + n), 0xe000 | liste]        # vers -(An)
        ajoute(c, 'fmovem.x')
        c = G.cas(); t = c.place(n, impair=0, octets=b''.join(etendu(fini()) for _ in range(n // 12))); c.mots = [0xf200 | R.choice([0x10, 0x18]) | c.reg_a(t), 0xd000 | liste]; ajoute(c, 'fmovem.x')
    for i in range(8):                                                  # FPSR : écrit puis relu ; FPCR relu
        c = G.cas(); s = c.reg_d(R.getrandbits(32) & 0x0ffffff8); c.mots = [0xf200 | s, 0x8800, 0xf200 | c.reg_d(), 0xa800]; ajoute(c, 'fmove.fpsr')
        c = G.cas(); c.fpcr = R.randrange(4) << 4 | R.randrange(3) << 6; c.mots = [0xf200 | c.reg_d(), 0xb000]; ajoute(c, 'fmove.fpcr')


GROUPES = [('move', g_move, 0), ('divers', g_divers, 0), ('calcul', g_calcul, 0), ('muldiv', g_muldiv, 0), ('decalage', g_decalage, 0),
           ('bits', g_bits, 0), ('champs', g_champs, 0), ('bcd', g_bcd, 0), ('ccr', g_ccr, 0), ('branche', g_branche, 0),
           ('multi', g_multi, 0), ('suites', g_suites, 0), ('exceptions', g_exceptions, 2), ('fpu', g_fpu, 4)]
# (nos vecteurs d'exception sont en place pendant chaque cas : une exception à tort se note et ne plante rien) ; 2 : à risque, donc vers la fin ; 4 : seulement avec un coprocesseur


def coder(c):
    """un cas pour l'application (gros-boutiste) : nb de mots, nb de changements, CCR, drapeaux vagues, mots, changements"""
    ov = []
    for r, v in sorted(c.d.items()): ov.append(bytes([r]) + struct.pack('>I', v & M32))
    for r, v in sorted(c.a.items()): ov.append(bytes([0x08 + r]) + struct.pack('>I', v & M32))
    for r, v in sorted(c.am.items()): ov.append(bytes([0x10 + r]) + struct.pack('>I', v & M32))
    for k in c.rel: ov.append(bytes([0x22, k]))
    if c.npile != 255: ov.append(bytes([0x23, c.npile]))
    for r, b in sorted(c.f.items()): ov.append(bytes([0x28 + r]) + b)
    if c.fpcr: ov.append(bytes([0x25]) + struct.pack('>I', c.fpcr))
    if c.trou is not None: ov.append(bytes([0x24, c.trou - (PILE - 128)]))
    adr = sorted(c.mem)
    while adr:                                                          # octets voisins : un seul morceau
        n = 1
        while n < len(adr) and adr[n] == adr[0] + n and n < 250: n += 1
        ov.append(bytes([0x20]) + struct.pack('>H', adr[0]) + bytes([n]) + bytes(c.mem[adr[0] + i] for i in range(n)))
        adr = adr[n:]
    for p, t in sorted(c.ptr.items()): ov.append(bytes([0x21]) + struct.pack('>HI', p, t & M32))
    assert len(c.mots) * 2 + AVANT + 16 <= CASE and len(ov) < 256, (len(c.mots), len(ov))
    return bytes([len(c.mots), len(ov), c.ccr, c.vague]) + b''.join(struct.pack('>H', m & 0xffff) for m in c.mots) + b''.join(ov)


def main(dossier):
    meta, groupes, blob = [], [], bytearray()
    for nom, f, risque in GROUPES:
        G = Generateur(nom, meta)
        debut, n0 = len(blob), len(meta)
        def ajoute(c, op):
            blob.extend(coder(c))
            ov = [[0, r, v] for r, v in sorted(c.d.items())] + [[1, r, v] for r, v in sorted(c.a.items())] + \
                 [[2, r, v] for r, v in sorted(c.am.items())] + [[3, c.ccr, c.vague]] + [[4, p, v] for p, v in sorted(c.ptr.items())] + \
                 [[5, r, b.hex()] for r, b in sorted(c.f.items())] + ([[6, 0, c.fpcr]] if c.fpcr else [])
            meta.append({'id': len(meta), 'g': nom, 'op': op, 'insns': [m & 0xffff for m in c.mots], 'ov': ov, 'notes': c.notes})
        f(G, ajoute)
        groupes.append((nom, debut, len(meta) - n0, risque))
    # cas68k.dat : « GV68 », version, nb de cas, nb de groupes, crc ; groupes (nom sur 12 octets, début, nombre, risque) ; cas
    crc = zlib.crc32(bytes(blob))
    tete = struct.pack('>4sIIII', b'GV68', 1, len(meta), len(groupes), crc)
    for nom, debut, n, risque in groupes: tete += struct.pack('>12sIII', nom.encode(), debut, n, risque)
    open(os.path.join(dossier, 'cas68k.dat'), 'wb').write(tete + blob)
    json.dump({'groups': groupes, 'cases': meta}, open(os.path.join(dossier, 'cases.json'), 'w'))
    print('%d cas, %d octets, crc %08x' % (len(meta), len(blob), crc))
    return groupes, meta


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else '.')
