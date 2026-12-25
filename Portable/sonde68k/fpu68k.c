/* Sonde 68k 3 — voir fpu68k.h. Le seul fichier compilé pour le coprocesseur : rien d'ici, sauf f68_utilisable, n'est appelé
   s'il manque. Aucun nombre à virgule n'entre ni ne sort d'une fonction : le reste du programme est en -msoft-float.
   Compilé pour le PC (long double de 80 bits), le même source donne les empreintes attendues : essai/fpu_pc.c. */
#include "fpu68k.h"
typedef unsigned int u32;
typedef long double R;                                                   /* 80 bits, comme les registres */
#ifdef __m68k__
#define DEUX(op, x, y) __asm__ volatile (#op ".x %1,%0" : "+f"(x) : "f"(y))
#define UN(op, x) __asm__ volatile (#op ".x %0,%0" : "+f"(x))
#define FADD(x, y) DEUX(fadd, x, y)
#define FSUB(x, y) DEUX(fsub, x, y)
#define FMUL(x, y) DEUX(fmul, x, y)
#define FDIV(x, y) DEUX(fdiv, x, y)
#define FSQRT(x) UN(fsqrt, x)
#define PRODUIT(s, t, a, b) __asm__ volatile ("fmove.d (%2)+,%1\n    fmul.d (%3)+,%1\n    fadd.x %1,%0" : "+f"(s), "=&f"(t), "+a"(a), "+a"(b) : : "memory")
#define REGLER() __asm__ volatile ("fmove.l %0,%%fpcr" : : "d"(0))           /* étendu, au plus proche */
u32 f68_sp, f68_avant;
int f68_essai(void);
__asm__(
    "    .text\n    .even\n"
    "f68_essai:\n"
    "    move.l 0x2c,f68_avant\n    move.l #f68_piege,0x2c\n"
    "    moveq #2,%d0\n    fmove.l %d0,%fp0\n    fadd.l %d0,%fp0\n    fadd.l %d0,%fp0\n    fmove.l %fp0,%d0\n"
    "    move.l f68_avant,0x2c\n    rts\n"
    "f68_absent:\n"
    "    move.l f68_avant,0x2c\n    moveq #0,%d0\n    rts\n"
    "f68_piege:\n"                                                       /* même cadre rendu, autre adresse de retour */
    "    move.l #f68_absent,2(%sp)\n    rte\n");
int f68_utilisable(void) { return f68_essai() == 6; }
#else
#define FADD(x, y) (x += y)
#define FSUB(x, y) (x -= y)
#define FMUL(x, y) (x *= y)
#define FDIV(x, y) (x /= y)
#define FSQRT(x) (x = __builtin_sqrtl(x))
#define PRODUIT(s, t, a, b) (t = *a++, t *= *b++, s += t)
#define REGLER()
#endif

static u32 empreinte(R x) {
    volatile R v = x;
#ifdef __m68k__
    const volatile u32 *p = (const volatile u32 *)&v;
    return p[0] ^ p[1] ^ p[2];
#else
    const volatile u32 *p = (const volatile u32 *)&v;
    return (p[2] & 0xffff) << 16 ^ p[1] ^ p[0];
#endif
}
static u32 v_fadd(u32 n) {
    R x = 1.0L, a = 0.1L, b = 0.07L;
    REGLER();
    for (; n; n--) { FADD(x, a); FSUB(x, b); FADD(x, a); FSUB(x, b); FADD(x, a); FSUB(x, b); FADD(x, a); FSUB(x, b); }
    return empreinte(x);
}
static u32 v_fmul(u32 n) {
    R x = 1.1L, a = 1.7L, b = 0.58823529411764L;
    REGLER();
    for (; n; n--) { FMUL(x, a); FMUL(x, b); FMUL(x, a); FMUL(x, b); FMUL(x, a); FMUL(x, b); FMUL(x, a); FMUL(x, b); }
    return empreinte(x);
}
static u32 v_fdiv(u32 n) {
    R x = 1.1L, a = 1.7L, b = 0.58823529411764L;
    REGLER();
    for (; n; n--) { FDIV(x, a); FDIV(x, b); FDIV(x, a); FDIV(x, b); }
    return empreinte(x);
}
static u32 v_fsqrt(u32 n) {
    R x = 3.0L, a = 5.3L;
    REGLER();
    for (; n; n--) { FSQRT(x); FADD(x, a); FSQRT(x); FADD(x, a); }
    return empreinte(x);
}
static u32 v_produit(u32 n) {                                            /* somme de produits, en double, depuis la mémoire */
    static double u[64], v[64];
    const double *a, *b;
    R s = 0.0L, t;
    int i;
    for (i = 0; i < 64; i++) { u[i] = (i * 37 % 64) - 31.5; v[i] = (i * 11 % 64) * 0.125 + 0.0625; }
    REGLER();
    for (; n; n--) { a = u; b = v; for (i = 0; i < 64; i++) PRODUIT(s, t, a, b); }
    return empreinte(s);
}
static u32 v_fsin(u32 n) {
#ifdef __m68k__
    R x = 0.5L, a = 0.75L;
    REGLER();
    for (; n; n--) { UN(fsin, x); FADD(x, a); UN(fsin, x); FADD(x, a); }
    return empreinte(x);
#else
    return n;
#endif
}
static const Vitesse LISTE[] = {
    {"fpu.fadd", "additions et soustractions, 80 bits", 8, 0, v_fadd, 0x4e050197u},
    {"fpu.fmul", "multiplications, 80 bits", 8, 0, v_fmul, 0x1cf617acu},
    {"fpu.fdiv", "divisions, 80 bits", 4, 0, v_fdiv, 0x68638f66u},
    {"fpu.fsqrt", "racines, chacune suivie d'une addition", 4, 0, v_fsqrt, 0x30c56944u},
    {"fpu.produit", "somme de produits en double, depuis la memoire", 128, 0, v_produit, 0xe0270000u},
    {"fpu.fsin", "sinus, chacun suivi d'une addition", 4, 0, v_fsin, 0},
};
int f68_liste(const Vitesse **l) { *l = LISTE; return (int)(sizeof LISTE / sizeof LISTE[0]); }

int f68_bits(void) {
    R un = 1.0L, p = 1.0L, demi = 0.5L, s;
    int n = 0;
    REGLER();
    do { n++; FMUL(p, demi); s = un; FADD(s, p); FSUB(s, un); } while (n < 100 && s != 0.0L);
    return n;
}

/* les fonctions en 0,75 : la valeur juste, arrondie à 80 bits (calculée avec 60 chiffres) */
static const struct { const char *nom; u32 juste[3]; } F[] = {
{"fsin", {0x3ffe0000u, 0xae7fe0b5u, 0xfc786b2eu}},
    {"fcos", {0x3ffe0000u, 0xbb4ff632u, 0xa908f73fu}},
    {"ftan", {0x3ffe0000u, 0xee7d1b08u, 0x87775f06u}},
    {"fatan", {0x3ffe0000u, 0xa4bc7d19u, 0x34f70924u}},
    {"fetox", {0x40000000u, 0x877ceda3u, 0x3ee7bdeau}},
    {"flogn", {0xbffd0000u, 0x934b1089u, 0xa6dc93c2u}},
    {"ftwotox", {0x3fff0000u, 0xd744fccau, 0xd69d6af4u}},
    {"flog10", {0xbffb0000u, 0xffdfe15du, 0xe3c01bacu}},
};
int f68_fonctions(void) { return (int)(sizeof F / sizeof F[0]); }
#ifdef __m68k__
const char *f68_fonction(int i, long *milliemes) {
    R x = 0.75L, j = *(const R *)F[i].juste, bit;
    u32 b[3];
    REGLER();
    switch (i) {
    case 0: UN(fsin, x); break;
    case 1: UN(fcos, x); break;
    case 2: UN(ftan, x); break;
    case 3: UN(fatan, x); break;
    case 4: UN(fetox, x); break;
    case 5: UN(flogn, x); break;
    case 6: UN(ftwotox, x); break;
    default: UN(flog10, x); break;
    }
    b[0] = (F[i].juste[0] & 0x7fff0000u) - (63u << 16); b[1] = 0x80000000u; b[2] = 0;       /* le dernier bit de la valeur juste */
    bit = *(const R *)b;
    FSUB(x, j); FDIV(x, bit);
    x *= 1000.0L;
    if (x < 0.0L) x = -x;
    *milliemes = !(x < 2000000000.0L) ? 2000000000L : (long)x;           /* (NaN aussi) */
    return F[i].nom;
}
#endif
