/* GaiaVoyage — sonde 0.18, Mac OS 9 : essais et empreintes AltiVec (G4, G5), compilé à part avec -maltivec et appelé
   seulement si le système annonce AltiVec (Gestalt 'ppcf'). Fonctions internes de GCC (__builtin_altivec_…) : les
   en-têtes libres de Retro68 n'ont pas <altivec.h>.
   - av_fma : 8 chaînes de vmaddfp (multiplication-addition fusionnée, 4 flottants) : 64 opérations par tour ;
   - av_flou : flou 3 × 3 d'une image 128 × 128 en RVBA 8 bits (vavgub, vsldoi), comme un filtre de Photoshop ;
   - empreintes : estimations (vrefp, vrsqrtefp, vexptefp, vlogefp : propres au processeur, elles diffèrent d'un
     modèle à l'autre), opérations entières exactes (vperm, vmsumubm, saturations, paquets : identiques partout),
     vmaddfp avec des nombres dénormaux (selon le bit NJ du VSCR : « non-Java », dénormaux mis à zéro).
   0.18 : Mac OS 9 charge le code de l'application à une adresse multiple de 4 seulement (12 modulo 16 sur le vrai
   G4 comme dans ShapeShiftShaver). Les constantes vectorielles que GCC range dans le code étaient lues par lvx, qui
   ignore les 4 bits de poids faible de l'adresse : elles arrivaient décalées de 12 octets (l'empreinte « AltiVec :
   multiplication-addition » de 0.15 et 0.17 est exactement celle de ce décalage, sur les deux machines). Ici, plus
   aucune constante vectorielle : les vecteurs sont faits dans un tampon aligné à l'exécution, et la vectorisation
   automatique est coupée (-fno-tree-vectorize), car elle en créait aussi. */
#include "../plateforme.h"

typedef __vector float vf;
typedef __vector unsigned char vu8;
typedef __vector signed char vs8;
typedef __vector unsigned short vu16;
typedef __vector signed short vs16;
typedef __vector unsigned int vu32;
typedef __vector signed int vs32;

static unsigned long melanger(unsigned long e, unsigned long v) { return (e ^ v) * 16777619u; }   /* FNV-1a, par mot */

/* ------------------------------------------------------------------ vecteurs sans constantes dans le code */
static unsigned char brouillon[64];                  /* 16 octets alignés pris dedans, à l'exécution */
static volatile unsigned char *case16(void) { return (volatile unsigned char *)(((unsigned long)brouillon + 15) & ~15UL); }
static vf __attribute__((noinline)) vf4(float a, float b, float c, float d) {
    volatile float *p = (volatile float *)case16();
    p[0] = a; p[1] = b; p[2] = c; p[3] = d;
    return *(volatile vf *)p;
}
static vu32 __attribute__((noinline)) vu4(unsigned long a, unsigned long b, unsigned long c, unsigned long d) {
    volatile unsigned long *p = (volatile unsigned long *)case16();
    p[0] = a; p[1] = b; p[2] = c; p[3] = d;
    return *(volatile vu32 *)p;
}
static vu8 __attribute__((noinline)) charger8(const unsigned char *s) {
    volatile unsigned char *p = case16();
    int k;
    for (k = 0; k < 16; k++) p[k] = s[k];
    return *(volatile vu8 *)p;
}
/* un vecteur rangé dans le tampon : ses 4 mots (et ses 16 octets) se lisent ensuite un à un */
static volatile unsigned long * __attribute__((noinline)) ranger(vu8 v) {
    volatile vu8 *p = (volatile vu8 *)case16();
    *p = v;
    return (volatile unsigned long *)p;
}

unsigned long av_fma(long n) {
    vf a0 = vf4(1.0f, 1.1f, 0.9f, 1.05f), a1 = vf4(1.2f, 0.8f, 1.15f, 0.95f), a2 = vf4(0.7f, 1.3f, 1.01f, 0.99f);
    vf a3 = vf4(1.4f, 0.6f, 1.02f, 0.98f), a4 = vf4(0.5f, 1.5f, 1.03f, 0.97f), a5 = vf4(1.6f, 0.4f, 1.04f, 0.96f);
    vf a6 = vf4(0.3f, 1.7f, 1.05f, 0.94f), a7 = vf4(1.8f, 0.2f, 1.06f, 0.93f);
    vf k1 = vf4(0.9999991f, 0.9999993f, 0.9999995f, 0.9999997f), k2 = vf4(1.0e-6f, 2.0e-6f, 3.0e-6f, 4.0e-6f);
    volatile unsigned long *u;
    long i;
    for (i = 0; i < n; i++) {                       /* 8 chaînes indépendantes : le pipeline reste plein */
        a0 = __builtin_altivec_vmaddfp(a0, k1, k2); a1 = __builtin_altivec_vmaddfp(a1, k1, k2);
        a2 = __builtin_altivec_vmaddfp(a2, k1, k2); a3 = __builtin_altivec_vmaddfp(a3, k1, k2);
        a4 = __builtin_altivec_vmaddfp(a4, k1, k2); a5 = __builtin_altivec_vmaddfp(a5, k1, k2);
        a6 = __builtin_altivec_vmaddfp(a6, k1, k2); a7 = __builtin_altivec_vmaddfp(a7, k1, k2);
    }
    u = ranger((vu8)(a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7));
    return u[0] ^ (u[1] << 1) ^ (u[2] << 2) ^ (u[3] << 3);   /* 1 tour, constantes justes : C33BE20C (calculé) */
}

/* images 128 × 128 RVBA alignées sur 16 octets (la mémoire de Mac OS ne le garantit pas : on aligne nous-mêmes) */
static unsigned char *brutA = 0, *brutB = 0;
static vu8 *imA = 0, *imB = 0;

int av_preparer(void) {
    long i;
    unsigned char *a;
    if (imA && imB) return 1;                       /* 0.18 : déjà fait (la sonde et le banc l'appellent) */
    brutA = (unsigned char *)pf_alloc(128 * 128 * 4 + 16);
    brutB = (unsigned char *)pf_alloc(128 * 128 * 4 + 16);
    if (!brutA || !brutB) return 0;
    imA = (vu8 *)(((unsigned long)brutA + 15) & ~15UL);
    imB = (vu8 *)(((unsigned long)brutB + 15) & ~15UL);
    a = (unsigned char *)imA;
    for (i = 0; i < 128 * 128 * 4; i++) a[i] = (unsigned char)((i * 37) ^ (i >> 7) ^ (i >> 11));
    return 1;
}

unsigned long av_flou(long n) {
    unsigned long e = 2166136261u;
    long t;
    int y, j;
    for (t = 0; t < n; t++) {
        for (y = 1; y < 127; y++) {                 /* 32 vecteurs (128 pixels RVBA) par rangée */
            const vu8 *u = imA + (y - 1) * 32, *c = imA + y * 32, *d = imA + (y + 1) * 32;
            vu8 *o = imB + y * 32, avant = c[0], ici = c[0], apres;
            for (j = 0; j < 32; j++) {
                vu8 g, dr, v;
                apres = j < 31 ? c[j + 1] : ici;
                g = (vu8)__builtin_altivec_vsldoi_16qi((vs8)avant, (vs8)ici, 12);   /* voisin de gauche */
                dr = (vu8)__builtin_altivec_vsldoi_16qi((vs8)ici, (vs8)apres, 4);   /* voisin de droite */
                v = __builtin_altivec_vavgub(__builtin_altivec_vavgub(g, dr), __builtin_altivec_vavgub(u[j], d[j]));
                o[j] = __builtin_altivec_vavgub(v, ici);
                avant = ici; ici = apres;
            }
        }
    }
    {
        const unsigned long *w = (const unsigned long *)imB;
        for (j = 0; j < 64; j++) e = melanger(e, w[129 + 61 * j]);
    }
    return e;
}

/* bit NJ (non-Java) du VSCR : 1 = nombres dénormaux mis à zéro */
int av_nj(void) {
    volatile unsigned long *u = ranger((vu8)__builtin_altivec_mfvscr());
    return (int)((u[3] >> 16) & 1);
}

unsigned long av_empreinte_estimations(void) {
    unsigned long e = 2166136261u;
    volatile unsigned long *u;
    int i, k;
    for (i = 0; i < 16; i++) {
        float xs[4], ys[4];
        vf x, y;
        for (k = 0; k < 4; k++) { xs[k] = 0.013f + 3.71f * (float)(i * 4 + k) * (float)(i * 4 + k); ys[k] = -12.0f + 0.37f * (float)(i * 4 + k); }
        x = vf4(xs[0], xs[1], xs[2], xs[3]); y = vf4(ys[0], ys[1], ys[2], ys[3]);
        u = ranger((vu8)__builtin_altivec_vrefp(x));     for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger((vu8)__builtin_altivec_vrsqrtefp(x)); for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger((vu8)__builtin_altivec_vlogefp(x));   for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger((vu8)__builtin_altivec_vexptefp(y));  for (k = 0; k < 4; k++) e = melanger(e, u[k]);
    }
    return e;
}

unsigned long av_empreinte_entiers(void) {
    unsigned long e = 2166136261u;
    unsigned char ac[16], bc[16], pc[16];
    volatile unsigned long *u;
    vu8 a, b, p, r;
    vu32 un4 = vu4(1u, 2u, 3u, 4u);
    int i, k;
    for (k = 0; k < 16; k++) { ac[k] = (unsigned char)(k * 29 + 7); bc[k] = (unsigned char)(250 - k * 13); pc[k] = (unsigned char)((k * 7 + 3) & 31); }
    for (i = 0; i < 32; i++) {
        a = charger8(ac); b = charger8(bc); p = charger8(pc);
        u = ranger((vu8)__builtin_altivec_vperm_4si((vs32)a, (vs32)b, p));          for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger((vu8)__builtin_altivec_vmsumubm(a, b, un4));                       for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger((vu8)__builtin_altivec_vaddsbs((vs8)a, (vs8)b));                   for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger(__builtin_altivec_vpkuhus((vu16)a, (vu16)b));                      for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger(__builtin_altivec_vavgub(a, b));                                   for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        r = (vu8)__builtin_altivec_vsldoi_16qi((vs8)a, (vs8)b, 5);
        u = ranger(r);                                                                for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        for (k = 0; k < 16; k++) ac[k] = ((volatile unsigned char *)u)[k];          /* a = r */
        u = ranger((vu8)__builtin_altivec_vperm_4si((vs32)b, (vs32)r, p));          /* b = vperm(b, a nouveau, p) */
        for (k = 0; k < 16; k++) bc[k] = ((volatile unsigned char *)u)[k];
        for (k = 0; k < 16; k++) pc[k] = (unsigned char)((pc[k] + 5) & 31);
    }
    return e;
}

unsigned long av_empreinte_denormaux(void) {
    unsigned long e = 2166136261u;
    volatile unsigned long *u;
    int i, k;
    for (i = 0; i < 16; i++) {
        float as[4], bs[4], cs[4];
        vf a, b, c;
        for (k = 0; k < 4; k++) {
            int j = i * 4 + k;
            as[k] = (j & 1 ? -1.0f : 1.0f) * 1.0e-38f / (float)(j + 1);           /* sous le plus petit normal */
            bs[k] = 0.25f + 0.11f * (float)j;
            cs[k] = (j % 3 == 0) ? 0.0f : 3.0e-39f * (float)(j % 5);
        }
        a = vf4(as[0], as[1], as[2], as[3]); b = vf4(bs[0], bs[1], bs[2], bs[3]); c = vf4(cs[0], cs[1], cs[2], cs[3]);
        u = ranger((vu8)__builtin_altivec_vmaddfp(a, b, c)); for (k = 0; k < 4; k++) e = melanger(e, u[k]);
        u = ranger((vu8)(a + c));                            for (k = 0; k < 4; k++) e = melanger(e, u[k]);
    }
    {                                                     /* arrondi unique de la multiplication-addition */
        float xs[4], zs[4];
        vf x, z;
        for (k = 0; k < 4; k++) { xs[k] = 1.0f + 1.1920929e-7f * (float)(k + 1); zs[k] = -1.0f - 2.3841858e-7f * (float)(k + 1); }
        x = vf4(xs[0], xs[1], xs[2], xs[3]); z = vf4(zs[0], zs[1], zs[2], zs[3]);
        u = ranger((vu8)__builtin_altivec_vmaddfp(x, x, z)); for (k = 0; k < 4; k++) e = melanger(e, u[k]);
    }
    return e;
}

/* 0.18 : la même empreinte avec NJ posé (1 : dénormaux mis à zéro ; 0 : mode Java), le VSCR rendu ensuite */
unsigned long av_empreinte_denormaux_nj(int nj) {
    vu8 avant = (vu8)__builtin_altivec_mfvscr(), pose = (vu8)vu4(0, 0, 0, nj ? 0x00010000u : 0u);
    unsigned long e;
    __asm__ volatile ("mtvscr %0" : : "v"(pose));
    e = av_empreinte_denormaux();
    __asm__ volatile ("mtvscr %0" : : "v"(avant));
    return e;
}
