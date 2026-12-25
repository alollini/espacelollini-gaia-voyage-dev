#!/usr/bin/env python3
"""mini_mac.py — essayer une application 68k de Mac sans Mac ni ROM : Unicorn (68020) exécute le vrai programme (le .bin de
Retro68) ; les traps dont il se sert sont refaits ici en Python (fenêtre, contrôles, fichiers, Gestalt : le strict
nécessaire de la Sonde 68k ; un trap inconnu arrête tout et se nomme). Rien n'est dessiné : les textes sont listés.
     pip install unicorn
     python3 Portable/sonde68k/essai/mini_mac.py Sonde68k.bin [cas68k.dat à la place de celui de l'application] [groupe]
   « groupe » : fait comme si ce groupe avait planté la dernière fois. Le journal va dans mini_mac.txt.
   Unicorn 2.1 (QEMU 5) se plante sur PACK et UNPK et n'a ni RTR ni CAS2 : lui donner un fichier de cas où PACK et UNPK
   sont remplacés par des NOP. Pour vérifier les cas eux-mêmes : essai/linux68k.c (qemu-m68k) et essai/nu68k.c."""
import struct,sys,time
from unicorn import *
from unicorn.m68k_const import *
RAM = 32 << 20
class Mac:
    def __init__(s,fichier,gestalt,volumes,evts,sortie=None,trace=False):
        s.u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN); s.u.ctl_set_cpu_model(UC_CPU_M68K_M68020)
        s.u.mem_map(0,RAM); s.g=gestalt; s.vol=volumes; s.evts=evts; s.trace=trace; s.journal=[]; s.fich={}; s.ouverts={}; s.nref=10; s.comptes={}
        s.libre=0x200000; s.tailles={}; s.patch={}; s.fini=False; s.dessins=[]; s.t0=time.time(); s.nrel=0
        d=open(fichier,'rb').read(); dl,rl=struct.unpack('>II',d[83:91]); r=d[128+((dl+127)&~127):][:rl]
        do,mo,dle,ml=struct.unpack('>IIII',r[:16]); m=r[mo:]; tl,=struct.unpack('>H',m[24:26]); n=struct.unpack('>H',m[tl:tl+2])[0]+1; s.res={}
        for i in range(n):
            t,c,o=struct.unpack('>4sHH',m[tl+2+8*i:tl+10+8*i])
            for k in range(c+1):
                rid,no,at=struct.unpack('>hhI',m[tl+o+12*k:tl+o+12*k+8]); of=at&0xffffff; ln,=struct.unpack('>I',r[do+of:do+of+4]); s.res[(t,rid)]=r[do+of+4:do+of+4+ln]
        s.hres={}; s.u.hook_add(UC_HOOK_INTR,s.intr); s.u.hook_add(UC_HOOK_MEM_UNMAPPED,s.mauvais)
    def mauvais(s,u,acc,ad,n,v,x): print('ACCES hors memoire',hex(ad),'pc',hex(s.pc())); return False
    def r32(s,a): return struct.unpack('>I',s.u.mem_read(a,4))[0]
    def r16(s,a): return struct.unpack('>H',s.u.mem_read(a,2))[0]
    def s16(s,a): return struct.unpack('>h',s.u.mem_read(a,2))[0]
    def r8(s,a): return s.u.mem_read(a,1)[0]
    def w32(s,a,v): s.u.mem_write(a,struct.pack('>I',v&0xffffffff))
    def w16(s,a,v): s.u.mem_write(a,struct.pack('>H',v&0xffff))
    def w8(s,a,v): s.u.mem_write(a,bytes([v&255]))
    def d(s,i): return s.u.reg_read(UC_M68K_REG_D0+i)
    def a(s,i): return s.u.reg_read(UC_M68K_REG_A0+i)
    def wd(s,i,v): s.u.reg_write(UC_M68K_REG_D0+i,v&0xffffffff)
    def wa(s,i,v): s.u.reg_write(UC_M68K_REG_A0+i,v&0xffffffff)
    def pc(s): return s.u.reg_read(UC_M68K_REG_PC)
    def wpc(s,v): s.u.reg_write(UC_M68K_REG_PC,v)
    def pstr(s,a): n=s.r8(a); return bytes(s.u.mem_read(a+1,n)).decode('mac_roman')
    def alloue(s,n):
        p=(s.libre+15)&~15; s.libre=p+n+16; assert s.libre<RAM-0x400000,'memoire'; s.tailles[p]=n; return p
    def poignee(s,donnees):
        p=s.alloue(len(donnees)); s.u.mem_write(p,bytes(donnees)); h=s.alloue(4); s.w32(h,p); s.tailles[h]=len(donnees); return h
    def ressource(s,t,i):
        if (t,i) not in s.res: return 0
        if (t,i) not in s.hres: s.hres[(t,i)]=s.poignee(s.res[(t,i)])
        return s.hres[(t,i)]
    def lancer(s,maxs=60):
        c0=s.res[(b'CODE',0)]; haut,bas,tj,oj=struct.unpack('>IIII',c0[:16])
        a5=(RAM-0x10000-haut)&~15; s.a5=a5
        s.u.mem_write(a5+oj,c0[16:16+tj]); sp=a5-bas-16
        s.w32(0x904,a5); s.w32(0x908,sp); s.w32(0x130,sp-0x40000); s.w32(0x108,RAM); s.w32(0x10c,a5+haut); s.w32(0x110,sp-0x100)
        s.w32(0x2aa,0x1f0000); s.w32(0x20c,2082844800+int(time.time())); s.w16(0x900,2); s.w32(0x28,0); s.w8(0x12f,4); s.w8(0xcb2,1); s.w16(0x28e,0x3fff)
        s.qdg=0
        s.u.reg_write(UC_M68K_REG_SR,0x2000); s.wa(5,a5); s.wa(7,sp)
        # comme Launch : on entre par la première case de la table des sauts
        s.wpc(a5+oj+2); s.dep=a5+oj
        t=time.time()
        while not s.fini and time.time()-t<maxs:
            try: s.u.emu_start(s.pc(),0xfffffff0)
            except UcError as e: print('ERREUR',e,'pc',hex(s.pc()),'sp',hex(s.a(7)),'d0',hex(s.d(0)),'a0',hex(s.a(0))); print(s.journal[-12:]); return 1
        if not s.fini: print('temps ecoule, pc',hex(s.pc()),s.journal[-8:]); return 2
        return 0
    def intr(s,u,no,x):
        pc=s.pc(); op=s.r16(pc)
        if no in (4,5,6,7) and s.r32(4*no):                    # nos vecteurs : le cadre, puis le saut
            sr=u.reg_read(UC_M68K_REG_SR); sp=s.a(7)-(8 if no==4 else 12); s.wa(7,sp); s.w16(sp,sr); s.w32(sp+2,pc); s.w16(sp+6,(0 if no==4 else 0x2000)|4*no)
            if no!=4: s.w32(sp+8,pc)
            s.exc=getattr(s,'exc',{}); s.exc[no]=s.exc.get(no,0)+1; s.wpc(s.r32(4*no)); return
        if no==256:                                             # RTE
            sp=s.a(7); f=s.r16(sp+6)>>12; u.reg_write(UC_M68K_REG_SR,s.r16(sp)); s.wpc(s.r32(sp+2)); s.wa(7,sp+(12 if f==2 else 8)); return
        if no==4 and op in (0x4e77,0x4e74): s.wpc(pc+2 if op==0x4e77 else pc+4); return   # QEMU 5 n'a pas RTR
        if no!=10 or op>>12!=10:
            print('EXCEPTION',no,'pc',hex(pc),'mot',hex(op),s.journal[-8:]); s.fini=True; u.emu_stop(); return
        s.trap(op,pc)
    def trap(s,op,pc):
        s.comptes[op]=s.comptes.get(op,0)+1
        outil=op&0x800; num=op&(0xfbff if outil else 0xf0ff)
        if num in s.patch:                                     # trap remplacé par le programme : on y saute
            sp=s.a(7)
            if outil and not (op&0x400): s.wa(7,sp-4); s.w32(sp-4,pc+2)
            elif not outil: s.wa(7,sp-4); s.w32(sp-4,pc+2)
            s.wpc(s.patch[num]); return
        s.op=op; s.suite=pc+2
        f=getattr(s,'t_%04x'%num,None)
        if f is None: print('TRAP INCONNU %04x (%04x) pc %x d0=%x a0=%x pile %s'%(op,num,pc,s.d(0),s.a(0),bytes(s.u.mem_read(s.a(7),24)).hex())); s.fini=True; s.u.emu_stop(); return
        if s.trace and num not in (0xa055,): s.journal.append('%04x'%op)
        f(); s.wpc(s.suite)
        if s.fini: s.u.emu_stop()
    # arguments Pascal : 'l','w','b' de gauche à droite ; résultat 0, 2 ou 4 octets
    def args(s,f,res=0,v=None):
        sp=s.a(7); r=[]
        for c in reversed(f):
            if c=='l': r.insert(0,s.r32(sp)); sp+=4
            elif c=='w': r.insert(0,s.s16(sp)); sp+=2
            else: r.insert(0,s.r8(sp)); sp+=2
        s.wa(7,sp); s.pres=sp; return r
    def ret4(s,v): s.w32(s.pres,v)
    def ret2(s,v): s.w16(s.pres,v)
    def retb(s,v): s.w16(s.pres,(1 if v else 0)<<8)
    # ---- système
    def t_a9f0(s):                                             # LoadSeg
        n,=s.args('w'); p=s.r32(s.ressource(b'CODE',n)); t=s.res[(b'CODE',n)]; e=s.suite-8
        if t[:2]==b'\xff\xff': raise Exception('segment lointain sans LoadSeg de Retro68')
        of,nb=struct.unpack('>HH',t[:4])
        for i in range(nb):
            j=s.dep+of+8*i; o=s.r16(j); s.w16(j,n); s.w16(j+2,0x4ef9); s.w32(j+4,p+4+o); s.u.ctl_remove_cache(j&~1,j+8)
        s.suite=s.dep+of+2 if False else e+2
    def t_a9f4(s): s.fini=True
    def t_a055(s): pass
    def t_a063(s): pass
    def t_a0bd(s): s.u.ctl_flush_tb()
    def t_a098(s): s.dernier98=(s.d(0),s.a(0),s.a(1)); s.wd(0,0)
    def t_a01e(s): n=s.d(0); p=s.alloue(n); s.u.mem_write(p,b'\0'*n if s.op&0x200 else b'\xAA'*n); s.wa(0,p); s.wd(0,0)
    def t_a01f(s): s.wd(0,0)
    def t_a025(s): s.wd(0,s.tailles[s.a(0)])
    def t_a029(s): s.wd(0,0)
    t_a02a=t_a04a=t_a049=t_a064=t_a029
    def t_a02e(s): n=s.d(0); s.u.mem_write(s.a(1),bytes(s.u.mem_read(s.a(0),n))) if n else None; s.wd(0,0)
    def t_a046(s): s.wa(0,s.patch.get(s.cle(),0x100000 if s.cle() in s.connus() else 0x100010)); s.wd(0,0)
    def t_a047(s): s.patch[s.cle()]=s.a(0) if s.a(0)!=0x100000 else None; s.patch={k:v for k,v in s.patch.items() if v}
    def cle(s): n=s.d(0)&0xffff; return (0xa800|n&0x3ff) if s.op&0x400 else (0xa000|n&0xff)
    def connus(s): return [int(k[2:],16) for k in dir(s) if k.startswith('t_a')]
    def t_a0ad(s):
        v=s.g.get(struct.pack('>I',s.d(0)))
        if v is None: s.wd(0,-5551)
        else: s.wa(0,v if isinstance(v,int) else s.chaine(v)); s.wd(0,0)
    def chaine(s,v): p=s.alloue(len(v)+1); s.u.mem_write(p,v+b'\0'); return p
    def t_a093(s): t=int((time.time()-s.t0)*1e6)+5; s.wa(0,t>>32); s.wd(0,t)
    def t_a039(s): s.wd(0,0)
    # ---- ressources
    def t_a9a0(s): t,i=s.args('lw'); s.ret4(s.ressource(struct.pack('>I',t),i))
    def t_a81f(s): t,i=s.args('lw'); s.ret4(s.ressource(struct.pack('>I',t),i))
    def t_a9a3(s): s.args('l')
    def t_a9b9(s): s.args('l')
    t_a992=t_a9a3
    # ---- dessin : rien que des traces
    def rien(f):
        def g(s): s.args(f)
        return g
    t_a850=t_a8fe=t_a912=t_a930=t_a9cc=t_a89e=rien(''); t_a97b=rien('l'); t_a873=rien('l'); t_a887=t_a88a=t_a888=rien('w')
    t_a893=t_a89b=rien('ww'); t_a8a3=rien('l'); t_a8b0=rien('lww'); t_a928=rien('l'); t_a969=rien('l'); t_a871=rien('l'); t_a9b3=rien('ll'); t_a925=rien('lll')
    def t_a86e(s): p,=s.args('l'); s.u.mem_write(p-0x74+0,b'\0'*8); s.u.mem_write(p-116,struct.pack('>hhhh',0,0,600,800))
    def t_a884(s): p,=s.args('l'); s.dessins.append(s.pstr(p))
    def rect(s,p): return list(struct.unpack('>hhhh',s.u.mem_read(p,8)))
    def wrect(s,p,r): s.u.mem_write(p,struct.pack('>hhhh',*r))
    def t_a8a7(s): p,g,h,dr,b=s.args('lwwww'); s.wrect(p,[h,g,b,dr])
    def t_a8a8(s): p,dh,dv=s.args('lww'); r=s.rect(p); s.wrect(p,[r[0]+dv,r[1]+dh,r[2]+dv,r[3]+dh])
    def t_a8a9(s): p,dh,dv=s.args('lww'); r=s.rect(p); s.wrect(p,[r[0]+dv,r[1]+dh,r[2]-dv,r[3]-dh])
    def t_a913(s):
        st,r,titre,vis,proc,der,go,rc=s.args('lllbwlbl'); w=s.alloue(200); s.u.mem_write(w,b'\0'*200); q=s.rect(r); s.wrect(w+16,[0,0,q[2]-q[0],q[3]-q[1]]); s.fen=w; s.dessins.append('FENETRE %s %s'%(s.pstr(titre),q)); s.ret4(w)
    def t_a922(s): s.args('l')
    t_a923=t_a922
    def t_a954(s):
        w,r,t,vis,v,mi,ma,proc,rc=s.args('lllbwwwwl'); h=s.poignee(b'\0'*300); p=s.r32(h); s.wrect(p+8,s.rect(r)); s.w8(p+16,255 if vis else 0); s.dessins.append('BOUTON %s %s'%(s.pstr(t),s.rect(r))); s.ret4(h)
    def t_a958(s): h,=s.args('l'); s.w8(s.r32(h)+16,0)
    def t_a95f(s): h,t=s.args('ll'); s.dessins.append('BOUTON DEVIENT '+s.pstr(t))
    def t_a860(s):
        m,ev,at,rg=s.args('wlll'); e=s.evts(s) if s.evts else (0,0,0)
        s.u.mem_write(ev,struct.pack('>HIIhhH',e[0],e[1],0,0,0,e[2])); s.retb(e[0]!=0)
    # ---- fichiers : tout est dans s.fich[nom]
    def t_a001(s): s.w16(s.a(0)+16,0); s.wd(0,0)
    def pb(s,o): return s.a(0)+o
    def t_a003(s):
        ref=s.s16(s.pb(24)); n=s.r32(s.pb(36)); b=bytes(s.u.mem_read(s.r32(s.pb(32)),n)); mode=s.r16(s.pb(44)); of=s.r32(s.pb(46)); f=s.ouverts[ref]
        if mode&3==1: f[1]=of
        elif mode&3==2: f[1]=len(s.fich[f[0]])+of
        c=s.fich[f[0]]; p=f[1]; c[p:p+n]=b; f[1]=p+n; s.w32(s.pb(40),n); s.w32(s.pb(46),f[1]); s.w16(s.pb(16),0); s.wd(0,0)
    def t_a002(s):
        ref=s.s16(s.pb(24)); n=s.r32(s.pb(36)); f=s.ouverts[ref]; c=s.fich[f[0]]; p=f[1]; b=bytes(c[p:p+n]); s.u.mem_write(s.r32(s.pb(32)),b) if b else None; f[1]=p+len(b); s.w32(s.pb(40),len(b)); e=0 if len(b)==n else -39; s.w16(s.pb(16),e); s.wd(0,e)
    def t_a011(s): f=s.ouverts[s.s16(s.pb(24))]; s.w32(s.pb(28),len(s.fich[f[0]])); s.w16(s.pb(16),0); s.wd(0,0)
    def t_a012(s): f=s.ouverts[s.s16(s.pb(24))]; n=s.r32(s.pb(28)); c=s.fich[f[0]]; del c[n:]; c.extend(b'\0'*(n-len(c))); s.w16(s.pb(16),0); s.wd(0,0)
    def t_a013(s): s.w16(s.pb(16),0); s.wd(0,0)
    def t_a044(s):
        f=s.ouverts[s.s16(s.pb(24))]; m=s.r16(s.pb(44))&3; of=struct.unpack('>i',s.u.mem_read(s.pb(46),4))[0]; f[1]={0:f[1],1:of,2:len(s.fich[f[0]])+of,3:f[1]+of}[m]; s.w32(s.pb(46),f[1]); s.w16(s.pb(16),0); s.wd(0,0)
    def t_a007(s):                                             # PBHGetVInfo
        i=s.s16(s.pb(28)); 
        if i<1 or i>len(s.vol): s.w16(s.pb(16),-35); s.wd(0,-35); return
        n=s.vol[i-1]; p=s.r32(s.pb(18)); s.u.mem_write(p,bytes([len(n)])+n.encode()); s.w16(s.pb(22),-i); s.w16(s.pb(16),0); s.wd(0,0)
    def t_a060(s):                                             # FSDispatch
        k=s.d(0)&0xffff
        if k==9:                                               # GetCatInfo : un dossier « debug » dans Unix
            idx=s.s16(s.pb(28)); v=s.s16(s.pb(22)); p=s.r32(s.pb(18)); nom=s.pstr(p) if p else ''
            if idx==0 and nom.lower() in ('debug',':debug',':debug:') and s.vol[-v-1]=='Unix': s.w8(s.pb(30),0x10); s.w32(s.pb(48),77); e=0
            elif idx==0 and not nom: s.w8(s.pb(30),0x10); e=0
            else: e=-43
            s.w16(s.pb(16),e); s.wd(0,e)
        elif k==6: s.w32(s.pb(48),77); s.w16(s.pb(16),0); s.wd(0,0)
        else: print('HFSDispatch',k); s.fini=True
    def nomcomplet(s,sp): return '%d:%d:%s'%(s.s16(sp),s.r32(sp+2),s.pstr(sp+6))
    def t_aa52(s):                                             # HighLevelFSDispatch, sélecteur dans D0
        k=s.d(0)&0xff
        if k==1:                                               # FSMakeFSSpec(vol,dir,nom,spec)
            v,di,nom,sp=s.args('wlll'); n=s.pstr(nom); s.w16(sp,v); s.w32(sp+2,di); s.u.mem_write(sp+6,bytes([len(n)])+n.encode('mac_roman')); s.ret2(0 if s.nomcomplet(sp) in s.fich else -43)
        elif k==2:                                             # FSpOpenDF(spec,perm,ref)
            sp,pe,r=s.args('lbl'); n=s.nomcomplet(sp)
            if n not in s.fich: s.ret2(-43); return
            s.nref+=1; s.ouverts[s.nref]=[n,0]; s.w16(r,s.nref); s.ret2(0)
        elif k==4: sp,cr,ty,sc=s.args('lllw'); n=s.nomcomplet(sp); e=-48 if n in s.fich else 0; s.fich.setdefault(n,bytearray()); s.ret2(e)
        elif k==6: sp,=s.args('l'); n=s.nomcomplet(sp); s.ret2(0 if s.fich.pop(n,None) is not None else -43)
        else: print('HLFS',k); s.fini=True
    def t_a88f(s):                                             # OSDispatch : sélecteur mot en haut de pile
        k,=s.args('w')
        if k==0x3a: q,i=s.args('ll'); sp=s.r32(i+56); s.u.mem_write(sp,struct.pack('>hI',-1,50)+b'\x03App') if sp else None; s.ret2(0)
        elif k==0x37: p,=s.args('l'); s.w32(p,0); s.w32(p+4,2); s.ret2(0)
        else: print('OSDispatch',hex(k)); s.fini=True
    def t_a9c6(s): sec,p=s.d(0),s.a(0); t=time.gmtime(sec-2082844800); s.u.mem_write(p,struct.pack('>hhhhhhh',t.tm_year,t.tm_mon,t.tm_mday,t.tm_hour,t.tm_min,t.tm_sec,t.tm_wday+1))
    def t_aa2a(s): s.args(''); s.ret4(0)
    def t_a975(s): s.args(''); s.ret4(int((time.time()-s.t0)*60.15))
    def t_abff(s): p,=s.args('l'); print('DebugStr',s.pstr(p)); s.fini=True
    def t_a879(s): s.args('l')


if __name__ == '__main__':
    G = {b'proc': 5, b'cput': 4, b'sysa': 1, b'mach': 20, b'sysv': 0x0761, b'mmu ': 4, b'ram ': RAM, b'qd  ': 0,
         b'SSSi': b'ShapeShiftShaver r80 ; mini_mac.py ; machine essai'}
    etape = [0]
    def evenements(m):                                         # la fenêtre se dessine, Entrée ; à la fin : Commande-Q
        etape[0] += 1
        if etape[0] == 1: return (6, m.fen, 0)
        if etape[0] == 3: return (3, 0x0d, 0)
        if any('Fini' in x or 'Il faut' in x for x in m.dessins[-6:]): return (3, ord('q'), 0x100)
        return (0, 0, 0)
    m = Mac(sys.argv[1], G, ['Disque', 'Unix'], evenements, trace=True)
    if len(sys.argv) > 2 and sys.argv[2] != '-': m.res[(b'GV68', 128)] = open(sys.argv[2], 'rb').read()
    if len(sys.argv) > 3: m.fich['-2:77:Sonde68k etat.txt'] = bytearray(sys.argv[3].encode() + b'\r')
    print('fin :', m.lancer(300), '; exceptions', getattr(m, 'exc', None))
    for n, c in m.fich.items():
        print(n, len(c), 'octets')
        if ':68k' in n: open('mini_mac.txt', 'wb').write(bytes(c))
    print('textes :', [x for i, x in enumerate(m.dessins) if x and x not in m.dessins[:i] and 'Groupe' not in x])
