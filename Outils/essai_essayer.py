#!/usr/bin/env python3
"""essai_essayer.py — Portable/mac9/essayer.c (attraper un plantage sous Mac OS 9) essayé sans Mac.
   Le code compilé par Retro68 (le même compilateur, les mêmes vecteurs de transition et la même bibliothèque C que Gaia)
   tourne sur un PowerPC simulé (Unicorn). Les fautes sont vraies ; ce script tient le rôle de l'Exception Manager : il
   remplit la structure des registres, appelle la fonction installée, puis reprend avec les registres qu'elle a changés.
     pip install unicorn
     python3 Outils/essai_essayer.py <Retro68-build>/toolchain       (LD_LIBRARY_PATH comme pour compiler Gaia)"""
import os
import re
import struct
import subprocess
import sys
import tempfile
from unicorn import *
from unicorn.ppc_const import *

R = sys.argv[1]
ici = os.path.dirname(os.path.abspath(__file__))
tmp = tempfile.mkdtemp()
x = os.path.join(tmp, 'essai.xcoff')
gcc = os.path.join(R, 'bin/powerpc-apple-macos-')
subprocess.run([gcc + 'gcc', '-O2', '-Wall', '-Wno-multichar', '-Wno-pointer-sign', '-nostartfiles', '-Wl,-e,essai', '-o', x,
                os.path.join(ici, 'essai_essayer.c'), os.path.join(ici, '../Portable/mac9/essayer.c')], check=True)
CODE, DONNEES = 0x10000000, 0x20000000      # le lien laisse code et données à l'adresse 0 : placés ici, comme CFM le fait
symb = {}
for l in subprocess.run([gcc + 'nm', x], capture_output=True, text=True, check=True).stdout.split('\n'):
    m = re.match(r'([0-9a-f]+) (\w) (\S+)', l)
    if m and m[2] in 'DdBb' and not m[3].startswith('.'):
        symb[m[3]] = DONNEES + int(m[1], 16)
d = open(x, 'rb').read()
nsec, = struct.unpack('>H', d[2:4])
opt, = struct.unpack('>H', d[16:18])
u = Uc(UC_ARCH_PPC, UC_MODE_PPC32 | UC_MODE_BIG_ENDIAN)
u.ctl_set_cpu_model(UC_CPU_PPC32_7447A_V1_2)
u.reg_write(UC_PPC_REG_MSR, 0x2000 | u.reg_read(UC_PPC_REG_MSR))     # FP
pages = set()
def carte(a, n):
    for p in range(a & ~0xfff, a + n, 0x1000):
        if p not in pages:
            u.mem_map(p, 0x1000); pages.add(p)
for i in range(nsec):
    e = d[20 + opt + 40 * i:][:40]
    nom = e[:8].rstrip(b'\0').decode(); pa, va, tai, off = struct.unpack('>IIII', e[8:24])
    if nom in ('.text', '.data', '.bss') and tai:
        va += CODE if nom == '.text' else DONNEES
        carte(va, tai)
        if nom != '.bss':
            u.mem_write(va, d[off:off + tai])
    if nom == '.loader':
        ld = d[off:off + tai]
nsym, nrel = struct.unpack('>II', ld[4:12])
for i in range(nrel):
    va, sy, ty, se = struct.unpack('>IIHH', ld[32 + 24 * nsym + 12 * i:][:12])
    if sy > 2:
        sys.exit('import inattendu : %r' % ld[32 + 24 * (sy - 3):][:8])
    va += CODE if se == 1 else DONNEES
    v, = struct.unpack('>I', u.mem_read(va, 4))
    u.mem_write(va, struct.pack('>I', v + (CODE if sy == 0 else DONNEES)))
PILE, STRUCT, STOP = 0x70000000, 0x71000000, 0x72000000
carte(PILE, 0x40000); carte(STRUCT, 0x1000); carte(STOP, 0x1000)
r32 = lambda a: struct.unpack('>I', u.mem_read(a, 4))[0]
w32 = lambda a, *v: u.mem_write(a, struct.pack('>%dI' % len(v), *[k & 0xffffffff for k in v]))
GPR = [globals()['UC_PPC_REG_%d' % i] for i in range(32)]
faute = {}
def memoire(uc, acces, ad, n, v, _):
    faute.update(genre=4, ad=ad); return False
def interruption(uc, no, _):
    faute.update(genre=1 if no in (6, 96) else 3, ad=0, no=no); uc.emu_stop()
u.hook_add(UC_HOOK_MEM_UNMAPPED, memoire)
u.hook_add(UC_HOOK_INTR, interruption)
dans_attrape = False
def courir(tv, args, jusque):
    """appelle un vecteur de transition ; rend r3 ; les fautes passent par la fonction installée"""
    u.reg_write(UC_PPC_REG_PC, r32(tv)); u.reg_write(GPR[2], r32(tv + 4)); u.reg_write(UC_PPC_REG_LR, jusque)
    for k, a in enumerate(args):
        u.reg_write(GPR[3 + k], a)
    pc = r32(tv)
    for _ in range(100):
        faute.clear()
        try:
            u.emu_start(pc, jusque, timeout=20 * 1000000)
        except UcError as e:
            if not faute:
                sys.exit('erreur de la simulation : %s, PC %x' % (e, u.reg_read(UC_PPC_REG_PC)))
        if not faute:
            return u.reg_read(GPR[3])
        pc = u.reg_read(UC_PPC_REG_PC)
        if '-v' in sys.argv:
            print('faute %r a %x' % (faute, pc))
        if dans_attrape:
            sys.exit('faute %r DANS la fonction installée, à %x' % (faute, pc))
        if faute.get('genre') == 1 and r32(pc) != 0 and r32(pc - 4) == 0:
            pc -= 4
        pc = attrape(pc)
    sys.exit('trop de fautes')
def attrape(pc):
    global dans_attrape
    h = r32(symb['installe'])
    if not h:
        sys.exit('faute à %x (adresse %x), personne pour la recevoir' % (pc, faute['ad']))
    regs = [u.reg_read(g) for g in GPR]; lr, ctr = u.reg_read(UC_PPC_REG_LR), u.reg_read(UC_PPC_REG_CTR)
    M, G, A = STRUCT + 0x100, STRUCT + 0x200, STRUCT + 0x400
    w32(STRUCT, faute['genre'], M, G, 0, A, 0)
    w32(M, 0, ctr, 0, lr, 0, pc, 0, 0, 0, 0, faute['genre'], 0, faute['ad'], 0)
    for i, v in enumerate(regs):
        w32(G + 8 * i, 0, v)
    w32(A, 0, faute['ad'], 0, 0)
    g = dict(faute)
    u.reg_write(GPR[1], PILE + 0x3000)                                            # (l'Exception Manager a sa pile à lui, ici)
    dans_attrape = True
    refus = courir(h, [STRUCT], STOP + 0x40)
    dans_attrape = False
    if refus:
        sys.exit('la fonction installée a refusé la faute %r' % g)
    for i, r in enumerate(GPR):
        u.reg_write(r, r32(G + 8 * i + 4))
    u.reg_write(UC_PPC_REG_LR, r32(M + 12)); u.reg_write(UC_PPC_REG_CTR, r32(M + 4))
    return r32(M + 20)
u.reg_write(GPR[1], PILE + 0x3ff00)
r = courir(symb['essai'], [], STOP)
print(bytes(u.mem_read(symb['sortie'], 8192)).split(b'\0')[0].decode())
print('rend', r, '; codes', [r32(symb['resultats'] + 4 * i) for i in range(7)], '; valeurs', [r32(symb['valeurs'] + 4 * i) for i in range(7)])
ok = r == 107
print('BON' if ok else 'FAUX')
sys.exit(0 if ok else 1)
