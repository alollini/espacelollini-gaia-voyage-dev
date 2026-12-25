/* GaiaVoyage — sonde 0.15, Mac OS 9 (PowerPC) : banc d'instructions (demande du fil ShapeShiftShaver).
   Compilé avec -maltivec ; les essais AltiVec ne sont lancés que si le processeur l'a (Gestalt 'ppcf').
   Chaque essai : mtctr n, puis la même instruction 8 fois (ou une courte séquence 8 fois), bdnz. Les valeurs restent
   dans les registres ; la plupart des essais forment une chaîne (chaque résultat sert à l'instruction suivante) :
   on mesure donc la latence, comme le ferait un calcul réel qui dépend de lui-même. Variantes : opérandes normaux ou
   dénormaux ; AltiVec avec VSCR[NJ] = 1 (dénormaux mis à zéro) puis 0 (mode Java, dénormaux calculés).
   L'empreinte (CRC-32 du résultat et du FPSCR ou du VSCR) se calcule sur un nombre de tours fixe (banc_sss.c) :
   elle doit être la même sur le vrai G4 et sur l'émulateur. Registres nommés par leur numéro (pas de -mregnames). */
#include "instructions.h"

typedef unsigned long u32;
typedef __vector float vf;
typedef __vector unsigned char vu8;
typedef union { double d; u32 u[2]; } UD;
typedef union { float f; u32 u; } US;
typedef union { vf v; vu8 b; u32 u[4]; float f[4]; unsigned char c[16]; } UV;

int instr_altivec = 0;

/* ------------------------------------------------------------------ empreintes */
static u32 table[256];
static int table_ok = 0;
static u32 crc_mot(u32 c, u32 v) {
    int i;
    if (!table_ok) {
        u32 k, j, x;
        for (k = 0; k < 256; k++) { x = k; for (j = 0; j < 8; j++) x = (x & 1) ? 0xEDB88320u ^ (x >> 1) : x >> 1; table[k] = x; }
        table_ok = 1;
    }
    c = ~c;
    for (i = 24; i >= 0; i -= 8) c = table[(c ^ (v >> i)) & 0xFF] ^ (c >> 8);
    return ~c;
}
static u32 crc_d(u32 c, double d) { UD x; x.d = d; return crc_mot(crc_mot(c, x.u[0]), x.u[1]); }
static u32 crc_s(u32 c, float f) { US x; x.f = f; return crc_mot(c, x.u); }
static u32 crc_v(u32 c, vf v) { UV x; int i; x.v = v; for (i = 0; i < 4; i++) c = crc_mot(c, x.u[i]); return c; }
static u32 crc_b(u32 c, vu8 v) { UV x; int i; x.b = v; for (i = 0; i < 4; i++) c = crc_mot(c, x.u[i]); return c; }

static u32 fpscr(void) { UD x; __asm__ volatile ("mffs %0" : "=f"(x.d)); return x.u[1]; }
/* r29 : l'empreinte d'un calcul flottant contient le FPSCR. Pour dire si c'est le résultat ou seulement un drapeau qui
   diffère du vrai G4, l'essai NIVEAU refait le calcul avec « instr_etat » (le FPSCR du G4) à la place du FPSCR lu. */
unsigned long instr_etat = 0;
unsigned long instr_fpscr(void) { return fpscr(); }
static u32 etat(void) { return instr_etat ? (u32)instr_etat : fpscr(); }
static void ecrire_fpscr(u32 v) { UD x; x.u[0] = 0xFFF80000u; x.u[1] = v; __asm__ volatile ("mtfsf 255,%0" : : "f"(x.d)); }
static u32 vscr(void) { UV x; vu8 t; __asm__ volatile ("mfvscr %0" : "=v"(t)); x.b = t; return x.u[3]; }
static void ecrire_vscr(u32 w) { UV x; x.u[0] = x.u[1] = x.u[2] = 0; x.u[3] = w; __asm__ volatile ("mtvscr %0" : : "v"(x.b)); }

/* ------------------------------------------------------------------ opérandes */
static double Da, Db, Dc;              /* FPU double : a (chaîne), b (facteur proche de 1), c (terme additif) */
static float Sa, Sb, Sc;               /* FPU simple */
static UV Va, Vb, Vc;                  /* AltiVec flottant */
static UV Ua, Ub, Uc;                  /* AltiVec entier (et masque de vperm, vsel) */
static long Ia, Ib;                    /* entiers */
static u32 tampon[2048] __attribute__((aligned(32)));      /* 8 Ko, lignes de 32 octets */
static u32 fpscr0 = 0, vscr0 = 0x00010000u;                 /* état d'origine (NJ = 1 au lancement de Mac OS) */

static int sauve = 0;                                       /* 0.22 : rien à rendre tant que rien n'a été relevé */
void instr_sauver(void) {
    fpscr0 = fpscr();
    if (instr_altivec) vscr0 = vscr();
    sauve = 1;
}
void instr_finir(void) {
    if (!sauve) return;                                     /* choix 1 et 0 : FPSCR et VSCR laissés tels quels */
    ecrire_fpscr(fpscr0);
    if (instr_altivec) ecrire_vscr(vscr0);
}

void instr_preparer(const Instr *t) {
    int den = t->var & 1, i;
    ecrire_fpscr(0);                                          /* arrondi au plus près, aucun drapeau */
    if (!den) { Da = 1.5; Db = 0.99999994; Dc = 1.0e-7; Sa = 1.5f; Sb = 0.9999999f; Sc = 1.0e-7f; }
    else { Da = 4.0e-310; Db = 0.99999994; Dc = 1.0e-320; Sa = 4.0e-39f; Sb = 0.9999999f; Sc = 1.0e-44f; }
    for (i = 0; i < 4; i++) {
        Va.f[i] = den ? (float)(1.0e-39 * (i + 1)) : 1.5f + 0.25f * (float)i;
        Vb.f[i] = 0.99999f - 0.00001f * (float)i;
        Vc.f[i] = den ? (float)(1.0e-44 * (i + 1)) : 1.0e-7f * (float)(i + 1);
    }
    for (i = 0; i < 16; i++) {
        Ua.c[i] = (unsigned char)(i * 17 + 3);
        Ub.c[i] = (unsigned char)(255 - i * 13);
        Uc.c[i] = (unsigned char)((i * 7 + 5) & 31);          /* indices de vperm (0 à 31) ; masque de vsel */
    }
    Ia = t->ia; Ib = t->ib;
    for (i = 0; i < 2048; i++) tampon[i] = (u32)(i * 2654435761u);
    tampon[0] = (u32)&tampon[0];                              /* chaîne de pointeurs pour lwz */
    if (instr_altivec && t->fam >= 3) ecrire_vscr((t->var & 2) ? 0x00010000u : 0);
}

/* ------------------------------------------------------------------ boucles */
#define X8(s) s "\n\t" s "\n\t" s "\n\t" s "\n\t" s "\n\t" s "\n\t" s "\n\t" s "\n\t"
#define BOUCLE(corps) "mtctr %[n]\n1:\n\t" corps "bdnz 1b"

unsigned long instr_vide(long n) {
    __asm__ volatile ("mtctr %0\n1:\n\tbdnz 1b" : : "r"(n) : "ctr");
    return 0;
}

/* FPU double : a en chaîne ; b et c constants */
#define FPD(nom, ins) static u32 nom(long n) { double a = Da, b = Db, c = Dc; \
    __asm__ volatile (BOUCLE(X8(ins)) : [a] "+f"(a) : [b] "f"(b), [c] "f"(c), [n] "r"(n) : "ctr"); \
    return crc_d(crc_mot(0, etat()), a); }
FPD(d_fadd, "fadd %[a],%[a],%[c]")
FPD(d_fsub, "fsub %[a],%[a],%[c]")
FPD(d_fmul, "fmul %[a],%[a],%[b]")
FPD(d_fdiv, "fdiv %[a],%[a],%[b]")
FPD(d_fmadd, "fmadd %[a],%[a],%[b],%[c]")
FPD(d_fmsub, "fmsub %[a],%[a],%[b],%[c]")
FPD(d_fnmadd, "fnmadd %[a],%[a],%[b],%[c]")
FPD(d_fnmsub, "fnmsub %[a],%[a],%[b],%[c]")
FPD(d_fsel, "fsel %[a],%[a],%[b],%[c]")
FPD(d_fabs, "fabs %[a],%[a]")
FPD(d_fneg, "fneg %[a],%[a]")
FPD(d_fmr, "fmr %[a],%[a]")
FPD(d_frsp, "frsp %[a],%[a]")
FPD(d_fres, "fres %[a],%[a]")
FPD(d_frsqrte, "frsqrte %[a],%[a]")
FPD(d_mffs, "mffs %[a]")
FPD(d_mtfsfi, "mtfsfi 7,0")

/* fctiwz, rangé en mémoire (stfd), relu en entier (lwz), ajouté : la conversion d'un calcul en pixel */
static u32 d_fctiwz(long n) {
    double a = Da * 1000.0, t;
    long s = 0, x;
    __asm__ volatile (BOUCLE(X8("fctiwz %[t],%[a]\n\tstfd %[t],0(%[m])\n\tlwz %[x],4(%[m])\n\tadd %[s],%[s],%[x]"))
                      : [s] "+r"(s), [t] "=&f"(t), [x] "=&r"(x) : [a] "f"(a), [m] "b"(tampon + 16), [n] "r"(n)
                      : "ctr", "memory");
    return crc_mot(crc_mot(0, fpscr()), (u32)s);
}
/* entier -> flottant à l'ancienne : xoris, stw, lfd, fsub du nombre magique 2^52 + 2^31 */
static u32 d_i2f(long n) {
    double f, acc = 0.0, magique;
    UD k;
    long i = 12345, x;
    k.u[0] = 0x43300000u; k.u[1] = 0x80000000u; magique = k.d;
    tampon[32] = 0x43300000u;
    __asm__ volatile (BOUCLE(X8("xoris %[x],%[i],0x8000\n\tstw %[x],4(%[m])\n\tlfd %[f],0(%[m])\n\tfsub %[f],%[f],%[k]\n\t"
                                "fadd %[acc],%[acc],%[f]\n\taddi %[i],%[i],1"))
                      : [acc] "+f"(acc), [i] "+r"(i), [f] "=&f"(f), [x] "=&r"(x)
                      : [k] "f"(magique), [m] "b"(tampon + 32), [n] "r"(n) : "ctr", "memory");
    return crc_d(crc_mot(0, fpscr()), acc);
}

/* FPU simple */
#define FPS(nom, ins) static u32 nom(long n) { float a = Sa, b = Sb, c = Sc; \
    __asm__ volatile (BOUCLE(X8(ins)) : [a] "+f"(a) : [b] "f"(b), [c] "f"(c), [n] "r"(n) : "ctr"); \
    return crc_s(crc_mot(0, etat()), a); }
FPS(s_fadds, "fadds %[a],%[a],%[c]")
FPS(s_fsubs, "fsubs %[a],%[a],%[c]")
FPS(s_fmuls, "fmuls %[a],%[a],%[b]")
FPS(s_fdivs, "fdivs %[a],%[a],%[b]")
FPS(s_fmadds, "fmadds %[a],%[a],%[b],%[c]")
FPS(s_fnmsubs, "fnmsubs %[a],%[a],%[b],%[c]")

/* AltiVec flottant */
#define AVF(nom, ins) static u32 nom(long n) { vf a = Va.v, b = Vb.v, c = Vc.v; \
    __asm__ volatile (BOUCLE(X8(ins)) : [a] "+v"(a) : [b] "v"(b), [c] "v"(c), [n] "r"(n) : "ctr"); \
    return crc_v(crc_mot(0, vscr()), a); }
AVF(v_vmaddfp, "vmaddfp %[a],%[a],%[b],%[c]")
AVF(v_vnmsubfp, "vnmsubfp %[a],%[a],%[b],%[c]")
AVF(v_vaddfp, "vaddfp %[a],%[a],%[c]")
AVF(v_vsubfp, "vsubfp %[a],%[a],%[c]")
AVF(v_vrefp, "vrefp %[a],%[a]")
AVF(v_vrsqrtefp, "vrsqrtefp %[a],%[a]")
AVF(v_vexptefp, "vexptefp %[a],%[c]")                 /* (sans chaîne : 2^x part vite vers l'infini) */
AVF(v_vlogefp, "vlogefp %[a],%[b]")                   /* (sans chaîne : log d'un négatif) */
AVF(v_vctsxs, "vctsxs %[a],%[a],0\n\tvcfsx %[a],%[a],0")   /* aller (saturé) et retour : séquence */
AVF(v_vmaxfp, "vmaxfp %[a],%[a],%[b]")
AVF(v_vcmpgtfp, "vcmpgtfp %[a],%[a],%[b]")

/* AltiVec entier */
#define AVI(nom, ins) static u32 nom(long n) { vu8 a = Ua.b, b = Ub.b, c = Uc.b; \
    __asm__ volatile (BOUCLE(X8(ins)) : [a] "+v"(a) : [b] "v"(b), [c] "v"(c), [n] "r"(n) : "ctr", "cr6"); \
    return crc_b(crc_mot(0, vscr()), a); }
AVI(v_vperm, "vperm %[a],%[a],%[b],%[c]")
AVI(v_vsldoi, "vsldoi %[a],%[a],%[b],4")
AVI(v_vmsumubm, "vmsumubm %[a],%[b],%[c],%[a]")
AVI(v_vmsumshm, "vmsumshm %[a],%[b],%[c],%[a]")
AVI(v_vpkuhus, "vpkuhus %[a],%[a],%[b]")
AVI(v_vmrghb, "vmrghb %[a],%[a],%[b]")
AVI(v_vadduhs, "vadduhs %[a],%[a],%[b]")
AVI(v_vavgub, "vavgub %[a],%[a],%[b]")
AVI(v_vsel, "vsel %[a],%[a],%[b],%[c]")
AVI(v_vcmpequb, "vcmpequb. %[a],%[a],%[b]\n\tbc 12,24,2f\n2:")   /* forme « . » : CR6, puis un branchement dessus */

/* AltiVec mémoire */
static u32 v_lvx(long n) {
    vu8 a;
    __asm__ volatile (BOUCLE(X8("lvx %[a],0,%[m]")) : [a] "=v"(a) : [m] "b"(tampon + 64), [n] "r"(n) : "ctr", "memory");
    return crc_b(0, a);
}
static u32 v_stvx(long n) {
    vu8 a = Ua.b;
    __asm__ volatile (BOUCLE(X8("stvx %[a],0,%[m]")) : : [a] "v"(a), [m] "b"(tampon + 64), [n] "r"(n) : "ctr", "memory");
    return crc_mot(crc_mot(0, tampon[64]), tampon[67]);
}
static u32 v_lvx_desaligne(long n) {           /* lecture de 16 octets à une adresse quelconque : lvsl, 2 lvx, vperm */
    vu8 a, b, p;
    long seize = 16;
    __asm__ volatile (BOUCLE(X8("lvsl %[p],0,%[q]\n\tlvx %[a],0,%[q]\n\tlvx %[b],%[s],%[q]\n\tvperm %[a],%[a],%[b],%[p]"))
                      : [a] "=&v"(a), [b] "=&v"(b), [p] "=&v"(p)
                      : [q] "b"((char *)(tampon + 64) + 5), [s] "r"(seize), [n] "r"(n) : "ctr", "memory");
    return crc_b(0, a);
}
static u32 v_lvewx(long n) {
    vu8 a = Ua.b;
    __asm__ volatile (BOUCLE(X8("lvewx %[a],0,%[m]")) : [a] "+v"(a) : [m] "b"(tampon + 66), [n] "r"(n) : "ctr", "memory");
    return crc_b(0, a);
}
static u32 v_stvewx(long n) {
    vu8 a = Ua.b;
    __asm__ volatile (BOUCLE(X8("stvewx %[a],0,%[m]")) : : [a] "v"(a), [m] "b"(tampon + 66), [n] "r"(n) : "ctr", "memory");
    return crc_mot(0, tampon[66]);
}
static u32 v_dst(long n) {                     /* lecture anticipée (dst) et son arrêt (dss) */
    long ctl = (1L << 24) | (4L << 16) | 32;   /* blocs de 1 × 16 o, 4 blocs, pas de 32 o */
    __asm__ volatile (BOUCLE(X8("dst %[m],%[c],0\n\tdss 0")) : : [m] "b"(tampon + 128), [c] "r"(ctl), [n] "r"(n)
                      : "ctr", "memory");
    return 0x0D57u;
}

/* entiers : a en chaîne, b constant */
#define INT2(nom, ins) static u32 nom(long n) { long a = Ia, b = Ib; \
    __asm__ volatile (BOUCLE(X8(ins)) : [a] "+r"(a) : [b] "r"(b), [n] "r"(n) : "ctr", "xer", "cr0"); \
    return crc_mot(0, (u32)a); }
INT2(i_add, "add %[a],%[a],%[b]")
INT2(i_subf, "subf %[a],%[b],%[a]")
INT2(i_mullw, "mullw %[a],%[a],%[b]")
INT2(i_mulhw, "mulhw %[a],%[a],%[b]")
INT2(i_divw, "divw %[a],%[b],%[a]")                  /* a = b / a : deux valeurs qui alternent, jamais 0 */
INT2(i_divwu, "divwu %[a],%[b],%[a]")
INT2(i_rlwinm, "rlwinm %[a],%[a],7,0,31")
INT2(i_rlwimi, "rlwimi %[a],%[b],5,8,15")
INT2(i_slw, "slw %[a],%[a],%[b]")
INT2(i_sraw, "sraw %[a],%[a],%[b]")
INT2(i_cntlzw, "cntlzw %[a],%[a]")

static u32 i_addc_adde(long n) {               /* addition sur 64 bits : la retenue passe par XER[CA] */
    long a = Ia, c = Ib, b = 0x7FFFFFFF;
    __asm__ volatile (BOUCLE(X8("addc %[a],%[a],%[b]\n\tadde %[c],%[c],%[b]")) : [a] "+r"(a), [c] "+r"(c)
                      : [b] "r"(b), [n] "r"(n) : "ctr", "xer");
    return crc_mot(crc_mot(0, (u32)a), (u32)c);
}
static u32 b_beq_pris(long n) {                /* comparaison puis branchement pris (il saute un nop) */
    long a = Ia;
    __asm__ volatile (BOUCLE(X8("cmpw %[a],%[a]\n\tbeq 2f\n\tnop\n2:")) : : [a] "r"(a), [n] "r"(n) : "ctr", "cr0");
    return 0x0B0Bu;
}
static u32 b_beq_non_pris(long n) {            /* comparaison puis branchement non pris (le nop s'exécute) */
    long a = Ia, b = Ib;
    __asm__ volatile (BOUCLE(X8("cmpw %[a],%[b]\n\tbeq 2f\n\tnop\n2:")) : : [a] "r"(a), [b] "r"(b), [n] "r"(n)
                      : "ctr", "cr0");
    return 0x0B0Cu;
}
static u32 b_mfcr_mtcrf(long n) {
    long a;
    __asm__ volatile (BOUCLE(X8("mfcr %[a]\n\tmtcrf 255,%[a]")) : [a] "=&r"(a) : [n] "r"(n)
                      : "ctr", "cr0", "cr1", "cr2", "cr3", "cr4", "cr5", "cr6", "cr7");
    return 0x0CC0u;
}
static u32 b_bctr(long n) {                    /* saut par le registre CTR : addi, mtctr, bctr (vers la suite) */
    long base, a, k = n;
    __asm__ volatile ("bl 9f\n9:\tmflr %[base]\n\taddi %[base],%[base],3f-9b\n"
                      "1:\tmr %[a],%[base]\n3:\n\t"          /* chaque copie saute au début de la suivante */
                      X8("addi %[a],%[a],12\n\tmtctr %[a]\n\tbctr")
                      "addic. %[k],%[k],-1\n\tbne 1b"
                      : [base] "=&b"(base), [a] "=&b"(a), [k] "+r"(k) : : "ctr", "lr", "cr0");
    return 0x0BC7u;
}
static u32 b_bl_blr(long n) {                  /* appel (bl) et retour (blr) d'une fonction vide */
    __asm__ volatile ("b 6f\n7:\tblr\n6:\tmtctr %[n]\n1:\n\t" X8("bl 7b") "bdnz 1b" : : [n] "r"(n) : "ctr", "lr");
    return 0x0B1Bu;
}
static u32 b_mtctr(long n) {                   /* mtctr seul (la boucle compte dans un registre entier) */
    long a = Ia, k = n;
    __asm__ volatile ("1:\n\t" X8("mtctr %[a]") "addic. %[k],%[k],-1\n\tbne 1b" : [k] "+r"(k) : [a] "r"(a) : "ctr", "cr0");
    return 0x0C7Cu;
}

/* mémoire */
#define MEM1(nom, ins, off) static u32 nom(long n) { long a = 0; \
    __asm__ volatile (BOUCLE(X8(ins)) : [a] "+r"(a) : [m] "b"((char *)tampon + (off)), [n] "r"(n) : "ctr", "memory"); \
    return crc_mot(0, (u32)a); }
MEM1(m_lbz, "lbz %[a],0(%[m])", 256)
MEM1(m_lhz, "lhz %[a],0(%[m])", 256)
MEM1(m_lwz_1, "lwz %[a],0(%[m])", 1025)          /* lecture à cheval : adresse + 1 */
MEM1(m_lwz_2, "lwz %[a],0(%[m])", 1026)          /* adresse + 2 */
MEM1(m_lwbrx, "lwbrx %[a],0,%[m]", 256)
static u32 m_lwz(long n) {                     /* chaîne de pointeurs : chaque lecture donne l'adresse de la suivante */
    long a = (long)&tampon[0];
    __asm__ volatile (BOUCLE(X8("lwz %[a],0(%[a])")) : [a] "+b"(a) : [n] "r"(n) : "ctr", "memory");
    return a == (long)&tampon[0] ? 0x1A7Bu : 0xBAD0u;
}
static u32 m_stwbrx(long n) {
    long a = Ia;
    __asm__ volatile (BOUCLE(X8("stwbrx %[a],0,%[m]")) : : [a] "r"(a), [m] "b"(tampon + 72), [n] "r"(n) : "ctr", "memory");
    return crc_mot(0, tampon[72]);
}
#define MEMF(nom, ins, off) static u32 nom(long n) { double f = Da; \
    __asm__ volatile (BOUCLE(X8(ins)) : [f] "+f"(f) : [m] "b"((char *)tampon + (off)), [n] "r"(n) : "ctr", "memory"); \
    return crc_d(0, f); }
MEMF(m_lfd, "lfd %[f],0(%[m])", 512)
MEMF(m_stfd, "stfd %[f],0(%[m])", 520)
MEMF(m_stfd_lfd, "stfd %[f],0(%[m])\n\tlfd %[f],0(%[m])", 528)
MEMF(m_lfd_1, "lfd %[f],0(%[m])", 1537)          /* lecture flottante à cheval : + 1, + 2 */
MEMF(m_lfd_2, "lfd %[f],0(%[m])", 1538)
/* stmw r29 puis lmw r29 : r29 à r31. 0.17 : valeurs connues au départ, et rangées à part à la fin (lmw les a-t-il
   bien rendues ?). En 0.15, r29 à r31 gardaient ce que l'appelant y avait mis (des adresses) : l'empreinte
   changeait d'une machine et d'un passage à l'autre, sans erreur de personne. */
static u32 m_lmw_stmw(long n) {
    __asm__ volatile ("lis 29,0x1357\n\tori 29,29,0x2468\n\tlis 30,0x2bdf\n\tori 30,30,0x0246\n\t"
                      "lis 31,0x7531\n\tori 31,31,0x8642\n\t"
                      BOUCLE(X8("stmw 29,0(%[m])\n\tlmw 29,0(%[m])")) "\n\tstmw 29,16(%[m])"
                      : : [m] "b"(tampon + 80), [n] "r"(n) : "ctr", "r29", "r30", "r31", "memory");
    return crc_mot(crc_mot(crc_mot(0, tampon[84]), tampon[85]), tampon[86]);
}
static u32 m_lswi_stswi(long n) {              /* chaînes : 16 octets dans r5 à r8, puis rangés */
    __asm__ volatile (BOUCLE(X8("lswi 5,%[m],16\n\tstswi 5,%[m],16")) : : [m] "b"(tampon + 88), [n] "r"(n)
                      : "ctr", "r5", "r6", "r7", "r8", "memory");
    return crc_mot(crc_mot(0, tampon[88]), tampon[91]);
}
static u32 m_lwarx_stwcx(long n) {             /* réservation, + 1, rangement conditionnel (refait s'il échoue) */
    long a;
    tampon[96] = 0;
    __asm__ volatile (BOUCLE(X8("2:\tlwarx %[a],0,%[m]\n\taddi %[a],%[a],1\n\tstwcx. %[a],0,%[m]\n\tbne- 2b"))
                      : [a] "=&b"(a) : [m] "b"(tampon + 96), [n] "r"(n) : "ctr", "cr0", "memory");
    return crc_mot(0, tampon[96]);             /* 8 n si chaque rangement a fini par réussir */
}
/* dcbz : met à zéro la ligne de cache (32 octets sur G3 et G4) qui contient l'adresse. 0.17 : ligne alignée
   calculée ici (le chargeur de Mac OS n'aligne pas forcément le tampon sur 32 octets : en 0.15, la ligne mise à
   zéro dépendait de l'adresse du tampon, et l'empreinte du passage) ; les mots voisins, témoins, doivent rester */
static u32 m_dcbz(long n) {
    u32 *z = (u32 *)(((u32)(tampon + 1536) + 31) & ~31u);
    int i;
    for (i = -1; i <= 8; i++) z[i] = 0xA5A5A5A5u ^ (u32)(i + 2);
    __asm__ volatile (BOUCLE(X8("dcbz 0,%[m]")) : : [m] "b"(z), [n] "r"(n) : "ctr", "memory");
    return crc_mot(crc_mot(crc_mot(0, z[-1]), z[0] | z[1] | z[2] | z[3] | z[4] | z[5] | z[6] | z[7]), z[8]);
}
static u32 m_dcbst_icbi(long n) {              /* ce qu'on fait après avoir écrit du code : dcbst, sync, icbi, isync */
    __asm__ volatile (BOUCLE(X8("dcbst 0,%[m]\n\tsync\n\ticbi 0,%[m]\n\tisync")) : : [m] "b"(tampon + 112), [n] "r"(n)
                      : "ctr", "memory");
    return 0xDCB5u;
}

/* r29 (ORCHESTRE 005, essai NIVEAU) : la même instruction sur 8 registres, chacun sa chaîne : aucune n'attend le
   résultat de la précédente. On mesure ainsi le débit (combien par seconde) ; les essais ci-dessus mesurent la
   latence. Empreinte : les 8 résultats, sans le FPSCR. */
#define HUIT(op, fin) op " %0,%0," fin "\n\t" op " %1,%1," fin "\n\t" op " %2,%2," fin "\n\t" op " %3,%3," fin "\n\t" \
                      op " %4,%4," fin "\n\t" op " %5,%5," fin "\n\t" op " %6,%6," fin "\n\t" op " %7,%7," fin "\n\t"
#define INDEP(nom, type, c1, op, fin, A, B, C, crc) static u32 nom(long n) { \
    type r0 = A, r1 = r0 + A, r2 = r1 + A, r3 = r2 + A, r4 = r3 + A, r5 = r4 + A, r6 = r5 + A, r7 = r6 + A, b = B, c = C; \
    __asm__ volatile (BOUCLE(HUIT(op, fin)) : "+" c1 (r0), "+" c1 (r1), "+" c1 (r2), "+" c1 (r3), "+" c1 (r4), \
                      "+" c1 (r5), "+" c1 (r6), "+" c1 (r7) : [b] c1 (b), [c] c1 (c), [n] "r"(n) : "ctr"); \
    return crc(crc(crc(crc(crc(crc(crc(crc(0, r0), r1), r2), r3), r4), r5), r6), r7); }
INDEP(i_add_indep, long, "r", "add", "%[b]", Ia, Ib, Ib, crc_mot)
INDEP(d_fadd_indep, double, "f", "fadd", "%[c]", Da, Db, Dc, crc_d)
INDEP(d_fmul_indep, double, "f", "fmul", "%[b]", Da, Db, Dc, crc_d)
INDEP(d_fmadd_indep, double, "f", "fmadd", "%[b],%[c]", Da, Db, Dc, crc_d)
INDEP(s_fmadds_indep, float, "f", "fmadds", "%[b],%[c]", Sa, Sb, Sc, crc_s)

/* ------------------------------------------------------------------ la liste */
#define D(nom, f, k, u) {nom, f, k, 0, 1, u, 0, 0}, {nom ".denorm", f, k, 1, 1, u, 0, 0}
#define S(nom, f) {nom, f, 8, 0, 2, "instr", 0, 0}, {nom ".denorm", f, 8, 1, 2, "instr", 0, 0}
#define V(nom, f, k, u) {nom ".nj1", f, k, 2, 3, u, 0, 0}, {nom ".nj1.denorm", f, k, 3, 3, u, 0, 0}, \
                        {nom ".nj0", f, k, 0, 3, u, 0, 0}, {nom ".nj0.denorm", f, k, 1, 3, u, 0, 0}
#define AI(nom, f, k, u) {nom, f, k, 2, 4, u, 0, 0}
#define I(nom, f, k, u, a, b) {nom, f, k, 0, 0, u, a, b}
static const Instr LISTE[] = {
    I("int.add", i_add, 8, "instr", 1, 1),
    I("int.subf", i_subf, 8, "instr", 1000000000, 7),
    I("int.mullw", i_mullw, 8, "instr", 12345, (long)0x9E3779B1),
    I("int.mulhw", i_mulhw, 8, "instr", 0x12345678, (long)0x9E3779B1),
    I("int.divw", i_divw, 8, "instr", 3, 0x7FFFFFFF),
    I("int.divwu", i_divwu, 8, "instr", 3, (long)0xFFFFFFF0),
    I("int.rlwinm", i_rlwinm, 8, "instr", 0x12345678, 0),
    I("int.rlwimi", i_rlwimi, 8, "instr", 0x12345678, (long)0x9E3779B1),
    I("int.slw", i_slw, 8, "instr", 0x12345678, 3),
    I("int.sraw", i_sraw, 8, "instr", (long)0x92345678, 3),
    I("int.cntlzw", i_cntlzw, 8, "instr", 0x00012345, 0),
    I("int.addc+adde", i_addc_adde, 16, "instr", 1, 2),
    I("br.cmpw+beq_pris", b_beq_pris, 16, "instr", 5, 5),
    I("br.cmpw+beq_non_pris", b_beq_non_pris, 24, "instr", 5, 6),
    I("br.mfcr+mtcrf", b_mfcr_mtcrf, 16, "instr", 0, 0),
    I("br.addi+mtctr+bctr", b_bctr, 8, "seq", 0, 0),
    I("br.bl+blr", b_bl_blr, 16, "instr", 0, 0),
    I("br.mtctr", b_mtctr, 8, "instr", 777, 0),
    I("mem.lbz", m_lbz, 8, "instr", 0, 0),
    I("mem.lhz", m_lhz, 8, "instr", 0, 0),
    I("mem.lwz_chaine", m_lwz, 8, "instr", 0, 0),
    I("mem.lwz+1", m_lwz_1, 8, "instr", 0, 0),
    I("mem.lwz+2", m_lwz_2, 8, "instr", 0, 0),
    I("mem.lwbrx", m_lwbrx, 8, "instr", 0, 0),
    I("mem.stwbrx", m_stwbrx, 8, "instr", 0x01020304, 0),
    I("mem.lfd", m_lfd, 8, "instr", 0, 0),
    I("mem.stfd", m_stfd, 8, "instr", 0, 0),
    I("mem.stfd+lfd", m_stfd_lfd, 16, "instr", 0, 0),
    I("mem.lfd+1", m_lfd_1, 8, "instr", 0, 0),
    I("mem.lfd+2", m_lfd_2, 8, "instr", 0, 0),
    I("mem.stmw+lmw_3mots", m_lmw_stmw, 8, "seq", 0, 0),
    I("mem.lswi+stswi_16o", m_lswi_stswi, 8, "seq", 0, 0),
    I("mem.lwarx+addi+stwcx", m_lwarx_stwcx, 8, "seq", 0, 0),
    I("mem.dcbz", m_dcbz, 8, "instr", 0, 0),
    I("mem.dcbst+sync+icbi+isync", m_dcbst_icbi, 8, "seq", 0, 0),
    D("fpu.fadd", d_fadd, 8, "instr"), D("fpu.fsub", d_fsub, 8, "instr"), D("fpu.fmul", d_fmul, 8, "instr"),
    D("fpu.fdiv", d_fdiv, 8, "instr"), D("fpu.fmadd", d_fmadd, 8, "instr"), D("fpu.fmsub", d_fmsub, 8, "instr"),
    D("fpu.fnmadd", d_fnmadd, 8, "instr"), D("fpu.fnmsub", d_fnmsub, 8, "instr"), D("fpu.fsel", d_fsel, 8, "instr"),
    D("fpu.fabs", d_fabs, 8, "instr"), D("fpu.fneg", d_fneg, 8, "instr"), D("fpu.fmr", d_fmr, 8, "instr"),
    D("fpu.frsp", d_frsp, 8, "instr"), D("fpu.fres", d_fres, 8, "instr"), D("fpu.frsqrte", d_frsqrte, 8, "instr"),
    D("fpu.fctiwz+stfd+lwz", d_fctiwz, 8, "seq"), D("fpu.int_vers_double", d_i2f, 8, "seq"),
    {"fpu.mffs", d_mffs, 8, 0, 1, "instr", 0, 0}, {"fpu.mtfsfi", d_mtfsfi, 8, 0, 1, "instr", 0, 0},
    S("fpus.fadds", s_fadds), S("fpus.fsubs", s_fsubs), S("fpus.fmuls", s_fmuls), S("fpus.fdivs", s_fdivs),
    S("fpus.fmadds", s_fmadds), S("fpus.fnmsubs", s_fnmsubs),
    I("int.add.indep", i_add_indep, 8, "instr", 1, 3),       /* r29 : 8 chaînes indépendantes (débit) */
    {"fpu.fadd.indep", d_fadd_indep, 8, 0, 1, "instr", 0, 0}, {"fpu.fmul.indep", d_fmul_indep, 8, 0, 1, "instr", 0, 0},
    {"fpu.fmadd.indep", d_fmadd_indep, 8, 0, 1, "instr", 0, 0}, {"fpus.fmadds.indep", s_fmadds_indep, 8, 0, 2, "instr", 0, 0},
    V("av.vmaddfp", v_vmaddfp, 8, "instr"), V("av.vnmsubfp", v_vnmsubfp, 8, "instr"),
    V("av.vaddfp", v_vaddfp, 8, "instr"), V("av.vsubfp", v_vsubfp, 8, "instr"), V("av.vrefp", v_vrefp, 8, "instr"),
    V("av.vrsqrtefp", v_vrsqrtefp, 8, "instr"), V("av.vexptefp", v_vexptefp, 8, "instr"),
    V("av.vlogefp", v_vlogefp, 8, "instr"), V("av.vctsxs+vcfsx", v_vctsxs, 8, "seq"),
    V("av.vmaxfp", v_vmaxfp, 8, "instr"), V("av.vcmpgtfp", v_vcmpgtfp, 8, "instr"),
    AI("avi.vperm", v_vperm, 8, "instr"), AI("avi.vsldoi", v_vsldoi, 8, "instr"),
    AI("avi.vmsumubm", v_vmsumubm, 8, "instr"), AI("avi.vmsumshm", v_vmsumshm, 8, "instr"),
    AI("avi.vpkuhus", v_vpkuhus, 8, "instr"), AI("avi.vmrghb", v_vmrghb, 8, "instr"),
    AI("avi.vadduhs", v_vadduhs, 8, "instr"), AI("avi.vavgub", v_vavgub, 8, "instr"), AI("avi.vsel", v_vsel, 8, "instr"),
    AI("avi.vcmpequb.+bc_cr6", v_vcmpequb, 16, "instr"),
    AI("avm.lvx", v_lvx, 8, "instr"), AI("avm.stvx", v_stvx, 8, "instr"),
    AI("avm.lvsl+lvx+lvx+vperm_desaligne", v_lvx_desaligne, 8, "seq"),
    AI("avm.lvewx", v_lvewx, 8, "instr"), AI("avm.stvewx", v_stvewx, 8, "instr"), AI("avm.dst+dss", v_dst, 8, "seq"),
};

int instr_liste(const Instr **liste) {
    *liste = LISTE;
    return (int)(sizeof LISTE / sizeof LISTE[0]);
}
