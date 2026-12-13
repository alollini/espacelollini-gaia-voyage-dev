/* GaiaVoyage — sonde 0.13, Mac OS 9 : essais et empreintes AltiVec (G4, G5), compilé à part avec -maltivec et appelé
   seulement si le système annonce AltiVec (Gestalt 'ppcf'). Fonctions internes de GCC (__builtin_altivec_…) : les
   en-têtes libres de Retro68 n'ont pas <altivec.h>.
   - av_fma : 8 chaînes de vmaddfp (multiplication-addition fusionnée, 4 flottants) : 64 opérations par tour ;
   - av_flou : flou 3 × 3 d'une image 128 × 128 en RVBA 8 bits (vavgub, vsldoi), comme un filtre de Photoshop ;
   - empreintes : estimations (vrefp, vrsqrtefp, vexptefp, vlogefp : propres au processeur, elles diffèrent d'un
     modèle à l'autre), opérations entières exactes (vperm, vmsumubm, saturations, paquets : identiques partout),
     vmaddfp avec des nombres dénormaux (selon le bit NJ du VSCR : « non-Java », dénormaux mis à zéro). */
#include "../plateforme.h"

typedef __vector float vf;
typedef __vector unsigned char vu8;
typedef __vector signed char vs8;
typedef __vector unsigned short vu16;
typedef __vector signed short vs16;
typedef __vector unsigned int vu32;
typedef __vector signed int vs32;

typedef union { vf v; float f[4]; unsigned long u[4]; } UF;
typedef union { vu8 v; unsigned char c[16]; unsigned long u[4]; } U8;

static unsigned long melanger(unsigned long e, unsigned long v) { return (e ^ v) * 16777619u; }   /* FNV-1a, par mot */

unsigned long av_fma(long n) {
    vf a0 = {1.0f, 1.1f, 0.9f, 1.05f}, a1 = {1.2f, 0.8f, 1.15f, 0.95f}, a2 = {0.7f, 1.3f, 1.01f, 0.99f};
    vf a3 = {1.4f, 0.6f, 1.02f, 0.98f}, a4 = {0.5f, 1.5f, 1.03f, 0.97f}, a5 = {1.6f, 0.4f, 1.04f, 0.96f};
    vf a6 = {0.3f, 1.7f, 1.05f, 0.94f}, a7 = {1.8f, 0.2f, 1.06f, 0.93f};
    vf k1 = {0.9999991f, 0.9999993f, 0.9999995f, 0.9999997f}, k2 = {1.0e-6f, 2.0e-6f, 3.0e-6f, 4.0e-6f};
    UF r;
    long i;
    for (i = 0; i < n; i++) {                       /* 8 chaînes indépendantes : le pipeline reste plein */
        a0 = __builtin_altivec_vmaddfp(a0, k1, k2); a1 = __builtin_altivec_vmaddfp(a1, k1, k2);
        a2 = __builtin_altivec_vmaddfp(a2, k1, k2); a3 = __builtin_altivec_vmaddfp(a3, k1, k2);
        a4 = __builtin_altivec_vmaddfp(a4, k1, k2); a5 = __builtin_altivec_vmaddfp(a5, k1, k2);
        a6 = __builtin_altivec_vmaddfp(a6, k1, k2); a7 = __builtin_altivec_vmaddfp(a7, k1, k2);
    }
    r.v = a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7;
    return r.u[0] ^ (r.u[1] << 1) ^ (r.u[2] << 2) ^ (r.u[3] << 3);
}

/* images 128 × 128 RVBA alignées sur 16 octets (la mémoire de Mac OS ne le garantit pas : on aligne nous-mêmes) */
static unsigned char *brutA = 0, *brutB = 0;
static vu8 *imA = 0, *imB = 0;

int av_preparer(void) {
    long i;
    unsigned char *a;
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
    union { vs16 v; unsigned long u[4]; } s;
    s.v = __builtin_altivec_mfvscr();
    return (int)((s.u[3] >> 16) & 1);
}

unsigned long av_empreinte_estimations(void) {
    unsigned long e = 2166136261u;
    int i, k;
    for (i = 0; i < 16; i++) {
        UF x, y, r;
        for (k = 0; k < 4; k++) { x.f[k] = 0.013f + 3.71f * (float)(i * 4 + k) * (float)(i * 4 + k); y.f[k] = -12.0f + 0.37f * (float)(i * 4 + k); }
        r.v = __builtin_altivec_vrefp(x.v);     for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        r.v = __builtin_altivec_vrsqrtefp(x.v); for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        r.v = __builtin_altivec_vlogefp(x.v);   for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        r.v = __builtin_altivec_vexptefp(y.v);  for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
    }
    return e;
}

unsigned long av_empreinte_entiers(void) {
    unsigned long e = 2166136261u;
    U8 a, b, p, r;
    int i, k;
    for (k = 0; k < 16; k++) { a.c[k] = (unsigned char)(k * 29 + 7); b.c[k] = (unsigned char)(250 - k * 13); p.c[k] = (unsigned char)((k * 7 + 3) & 31); }
    for (i = 0; i < 32; i++) {
        union { vu32 v; unsigned long u[4]; } m;
        r.v = (vu8)__builtin_altivec_vperm_4si((vs32)a.v, (vs32)b.v, p.v);             for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        m.v = __builtin_altivec_vmsumubm(a.v, b.v, (vu32){1u, 2u, 3u, 4u});           for (k = 0; k < 4; k++) e = melanger(e, m.u[k]);
        r.v = (vu8)__builtin_altivec_vaddsbs((vs8)a.v, (vs8)b.v);                       for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        r.v = __builtin_altivec_vpkuhus((vu16)a.v, (vu16)b.v);                          for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        r.v = __builtin_altivec_vavgub(a.v, b.v);                                       for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        r.v = (vu8)__builtin_altivec_vsldoi_16qi((vs8)a.v, (vs8)b.v, 5);                for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        a.v = r.v; b.v = (vu8)__builtin_altivec_vperm_4si((vs32)b.v, (vs32)a.v, p.v);
        for (k = 0; k < 16; k++) p.c[k] = (unsigned char)((p.c[k] + 5) & 31);
    }
    return e;
}

unsigned long av_empreinte_denormaux(void) {
    unsigned long e = 2166136261u;
    UF a, b, c, r;
    int i, k;
    for (i = 0; i < 16; i++) {
        for (k = 0; k < 4; k++) {
            int j = i * 4 + k;
            a.f[k] = (j & 1 ? -1.0f : 1.0f) * 1.0e-38f / (float)(j + 1);           /* sous le plus petit normal */
            b.f[k] = 0.25f + 0.11f * (float)j;
            c.f[k] = (j % 3 == 0) ? 0.0f : 3.0e-39f * (float)(j % 5);
        }
        r.v = __builtin_altivec_vmaddfp(a.v, b.v, c.v); for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
        r.v = a.v + c.v;                                  for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
    }
    {                                                     /* arrondi unique de la multiplication-addition */
        UF x, y, z;
        for (k = 0; k < 4; k++) { x.f[k] = 1.0f + 1.1920929e-7f * (float)(k + 1); y.f[k] = x.f[k]; z.f[k] = -1.0f - 2.3841858e-7f * (float)(k + 1); }
        r.v = __builtin_altivec_vmaddfp(x.v, y.v, z.v);   for (k = 0; k < 4; k++) e = melanger(e, r.u[k]);
    }
    return e;
}
