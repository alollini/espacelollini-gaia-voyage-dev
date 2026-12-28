/* GaiaVoyage — sonde (0.14), d'abord pour Mac OS 9 (demande d'Alex, 13 déc. 2026).
   Plein écran : un voyage animé (15 images/s au moins : le nombre d'étoiles, puis la cadence, s'adaptent ; fond de ciel
   en pleine qualité, calculé par morceaux, avec un zoom lent pendant les trajets, dégradé pendant les rotations).
   Pendant l'animation, entre deux images, les essais tournent par tranches : entiers, flottants, fonctions, mémoire,
   filtres « type Photoshop » (flou entier, Lab, bicubique), tri, puis ceux de la plateforme (68k par le Mixed Mode,
   QuickDraw, AltiVec). Le journal est réécrit après chaque essai. Empreintes de calcul (résultats exacts) : à
   comparer entre le vrai G4 et les émulateurs ; refaites à chaque passe (une différence trahit une erreur).
   Gels et plantages : avant chaque essai, et toutes les 10 s, l'état est écrit sur le disque (GaiaVoyage etat.txt) ;
   au lancement suivant, la sonde dit où le passage précédent s'est arrêté et saute cet essai.
   Les passes se suivent tant qu'on ne l'arrête pas (endurance). */
#include "noyau.h"
#include "monde.h"
#include "maths.h"
#include "plateforme.h"

typedef int s32;
#define JOURNAL "GaiaVoyage journal.txt"
#define ETAT "GaiaVoyage etat.txt"
/* r36 (Alex, 27 déc.) : 15 images/s au moins, dans toutes les phases. Le temps libre va d'abord aux étoiles, jusqu'à 20 images/s ; quand il y en
   a assez (300 000 lues, ou tout ce que RAVE accepte), la cadence monte, jusqu'à 30. Avant, l'animation attendait la fin de 66,7 ms, et ce
   qui se passe entre deux images s'ajoutait : 14,6 images/s partout, du Mac Pro 2013 au M4 : un frein, pas une mesure. */
#define P_MIN (1.0 / 15.0)
#define P_CIBLE (1.0 / 20.0)
#define P_COURTE (1.0 / 30.0)
#define TRANCHE 0.010                               /* un essai pendant l'animation : par image, en secondes */
#define DUREE_ESSAI 1.2                             /* secondes de calcul par essai et par passe */

static Texte J;                                     /* tout le journal (réécrit à chaque étape) */
static volatile unsigned long puits;                /* les résultats des tranches chronométrées (non jetés) */
static void ecrire(void) { pf_ecrire(JOURNAL, J.b, J.n); }
int sonde_visuel = 0;                               /* r27 : « performance max » en visuel final : une ligne à 1 s, puis plus rien d'écrit */
double sonde_orbite = 0.0;                          /* r33 : > 0 : sonde_performance tourne autour des Pléiades tant de secondes, sans rien écrire */
char sonde_bilan[200];                              /* r33 : ce que cette orbite a donné */
double sonde_ips = 0.0;                             /* r27 : images/s de la dernière passe d'animation (verdict du résumé) */
double sonde_tenue = 0.0, sonde_etoiles = 0.0;      /* r36 : voir noyau.h */
long sonde_reduites = 0;
float sonde_gaz = 1.0f;
const Dessin *sonde_dessin = 0;                      /* r32 : dessiner par RAVE (Mac OS 9 ; r36 : l'animation aussi) ; 0 : par le processeur */
int sonde_rave = 0;                                  /* r36 : 1 : c'est bien RAVE qui a dessiné */
int sonde_passes_max = 0;                           /* r23 : voir noyau.h */
#define MSG_CATALOGUE "Monde impossible a creer : mesures illisibles (Monde.bin) ou memoire insuffisante."
/* r23 : le catalogue réduit : celui de la plateforme (Mac OS 9 : TEST.dataset), sinon GaiaPetit.bin à côté */
static long lire_catalogue(unsigned char **bloc, const char **source) {
    long taille;
    *source = "mesures rangees dans l'application";
    taille = pf_lire_integre(bloc);
    if (taille < 0) { *source = "Monde.bin"; taille = pf_lire("Monde.bin", bloc); }
    if (taille < 0) { *source = "GaiaPetit.bin"; taille = pf_lire("GaiaPetit.bin", bloc); }
    if (taille < 0) { *source = "GaiaPetit.dat"; taille = pf_lire("GaiaPetit.dat", bloc); }
    return taille;
}

/* r32 : le ciel de tous les essais : le monde calculé (Monde.bin, fait une fois, gardé jusqu'à la fin), ou GaiaPetit.bin lu.
   0 : bien ; -1 : rien à lire ; sinon le code de monde_creer ou de ciel_ouvrir */
static Ciel monde;
int sonde_ciel(Ciel *c, const char **source, int petit, int (*avance)(int), MondeBilan *b) {
    unsigned char *bloc = 0;
    long taille;
    int e;
    MondeBilan ici;
    if (monde.monde) { *c = monde; *source = "monde calcule d'apres Gaia DR4"; return 0; }
    taille = lire_catalogue(&bloc, source);
    if (taille < 4) return -1;
    if (bloc[0] != 'G' || bloc[1] != 'V' || bloc[2] != 'M') return ciel_ouvrir(c, bloc, taille);
    e = monde_creer(&monde, bloc, taille, petit, avance, b ? b : &ici);
    if (e == 2 && !petit) e = monde_creer(&monde, bloc, taille, 1, avance, b ? b : &ici);        /* peu de mémoire : le petit monde */
    pf_free(bloc);
    if (e) { monde.monde = 0; return e; }
    *c = monde;
    *source = "monde calcule d'apres Gaia DR4";
    return 0;
}
void sonde_ciel_rendre(void) { if (monde.monde) monde_detruire(&monde); }

static void t_col(Texte *t, const char *s, int n) {
    int k = 0;
    const char *p;
    t_ajout(t, s);
    for (p = s; *p; p++) if (((unsigned char)*p & 0xC0) != 0x80) k++;
    while (k++ < n) t_ajout(t, " ");
}
static void t_hex(Texte *t, unsigned long v) {
    char s[9];
    int i;
    for (i = 7; i >= 0; i--) { s[i] = "0123456789ABCDEF"[v & 15]; v >>= 4; }
    s[8] = 0;
    t_ajout(t, s);
}
static void t_reel_col(Texte *t, double v, int d, int n) {
    Texte x;
    int k;
    t_init(&x, 32);
    t_reel(&x, v, d);
    for (k = (int)x.n; k < n; k++) t_ajout(t, " ");
    t_ajout(t, x.b);
    pf_free(x.b);
}

/* ------------------------------------------------------------------ essais portables (n tours, une empreinte) */
static u32 *memA, *memB;
#define MEM_MOTS (1L << 18)                         /* 1 Mo */
static u8 *imgA, *imgB;                             /* 128 × 128 RVB (filtres) */
static float *imgF, *imgG;

static unsigned long e_entiers(long n) {
    u32 x = 12345u, y = 1u, z = 0u;
    long i;
    for (i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; y ^= x >> 7; z += y & 0xFFu; }
    return x + y + z;
}
static unsigned long e_flottants(long n) {
    float a = 1.0f, b = 1.1f, c = 0.9f, d = 1.05f, k1 = 0.999999f, k2 = 0.000001f;
    union { float f; u32 u; } v;
    long i;
    for (i = 0; i < n; i++) { a = a * k1 + k2; b = b * k1 + k2; c = c * k1 + k2; d = d * k1 + k2; }
    v.f = a + b + c + d;
    return v.u;
}
static unsigned long e_doubles(long n) {
    double a = 1.0, b = 1.1, c = 0.9, d = 1.05, k1 = 0.999999, k2 = 0.000001;
    union { double f; u32 u[2]; } v;
    long i;
    for (i = 0; i < n; i++) { a = a * k1 + k2; b = b * k1 + k2; c = c * k1 + k2; d = d * k1 + k2; }
    v.f = a + b + c + d;
    return v.u[0] ^ v.u[1];
}
static unsigned long e_fonctions(long n) {
    float s = 0.0f, x = 0.5f;
    union { float f; u32 u; } v;
    long i;
    for (i = 0; i < n; i++) { s += m_exp(-x) + m_sqrt(x); x += 0.0001f; if (x > 8.0f) x = 0.5f; }
    v.f = s;
    return v.u;
}
static unsigned long e_copie(long n) {               /* n × 64 Ko */
    long i, k;
    for (k = 0; k < n; k++) {
        long o = (k & 15) * (MEM_MOTS / 16);
        u32 *a = memA + o, *b = memB + o;
        for (i = 0; i < MEM_MOTS / 16; i += 4) { b[i] = a[i]; b[i + 1] = a[i + 1]; b[i + 2] = a[i + 2]; b[i + 3] = a[i + 3]; }
    }
    return memB[77];
}
static unsigned long e_lecture(long n) {
    long i, k;
    u32 s = 0;
    for (k = 0; k < n; k++) {
        const u32 *a = memA + (k & 15) * (MEM_MOTS / 16);
        for (i = 0; i < MEM_MOTS / 16; i += 4) s += a[i] ^ a[i + 1] ^ a[i + 2] ^ a[i + 3];
    }
    return s;
}
static unsigned long e_flou(long n) {               /* flou 3 × 3 (1 2 1), entier, sur 128 × 128 RVB : n images */
    long k;
    int x, y, c;
    u32 s = 0;
    for (k = 0; k < n; k++) {
        for (y = 1; y < 127; y++) {
            const u8 *l0 = imgA + 3 * 128 * (y - 1), *l1 = l0 + 384, *l2 = l1 + 384;
            u8 *o = imgB + 3 * 128 * y;
            for (x = 3; x < 381; x++) {
                c = l0[x - 3] + 2 * l0[x] + l0[x + 3] + 2 * (l1[x - 3] + 2 * l1[x] + l1[x + 3]) + l2[x - 3] + 2 * l2[x] + l2[x + 3];
                o[x] = (u8)((c + 8) >> 4);
            }
        }
        s += imgB[3 * 128 * 64 + 200] + k;
    }
    for (x = 0; x < 64; x++) s = (s ^ imgB[3 * 128 * (1 + x + (x >> 1)) + 5 * x + 3]) * 16777619u;   /* 0.14 */
    return s;
}
static double racine3(double x) {                   /* racine cubique (Newton), comme un filtre Lab écrit à la main */
    double y = x > 1.0 ? x : 1.0;
    int i;
    if (x <= 0.0) return 0.0;
    for (i = 0; i < 8; i++) y = (2.0 * y + x / (y * y)) / 3.0;
    return y;
}
static unsigned long e_lab(long n) {                /* RVB -> Lab (D65), en double : n pixels */
    long k;
    double s = 0.0;
    union { double f; u32 u[2]; } v;
    for (k = 0; k < n; k++) {
        const u8 *p = imgA + 3 * (k & 16383);
        double r = p[0] / 255.0, g = p[1] / 255.0, b = p[2] / 255.0, X, Y, Z, fx, fy, fz;
        r = r * r; g = g * g; b = b * b;            /* gamma approché */
        X = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
        Y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        Z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
        fx = X > 0.008856 ? racine3(X) : 7.787 * X + 16.0 / 116.0;
        fy = Y > 0.008856 ? racine3(Y) : 7.787 * Y + 16.0 / 116.0;
        fz = Z > 0.008856 ? racine3(Z) : 7.787 * Z + 16.0 / 116.0;
        s += (116.0 * fy - 16.0) + 500.0 * (fx - fy) + 200.0 * (fy - fz);
    }
    v.f = s;
    return v.u[0] ^ v.u[1];
}
static unsigned long e_bicubique(long n) {          /* agrandissement 64 -> 96 (bicubique, simple précision) */
    long k;
    int x, y, i, j;
    union { float f; u32 u; } v;
    float s = 0.0f;
    for (k = 0; k < n; k++) {
        for (y = 0; y < 96; y++) {
            float sy = (y + 0.5f) * (64.0f / 96.0f) - 0.5f, ty;
            int iy = (int)m_floor(sy);
            float wy[4];
            ty = sy - (float)iy;
            wy[0] = ((-0.5f * ty + 1.0f) * ty - 0.5f) * ty; wy[1] = (1.5f * ty - 2.5f) * ty * ty + 1.0f;
            wy[2] = ((-1.5f * ty + 2.0f) * ty + 0.5f) * ty; wy[3] = (0.5f * ty - 0.5f) * ty * ty;
            for (x = 0; x < 96; x++) {
                float sx = (x + 0.5f) * (64.0f / 96.0f) - 0.5f, tx, wx[4], acc = 0.0f;
                int ix = (int)m_floor(sx);
                tx = sx - (float)ix;
                wx[0] = ((-0.5f * tx + 1.0f) * tx - 0.5f) * tx; wx[1] = (1.5f * tx - 2.5f) * tx * tx + 1.0f;
                wx[2] = ((-1.5f * tx + 2.0f) * tx + 0.5f) * tx; wx[3] = (0.5f * tx - 0.5f) * tx * tx;
                for (j = 0; j < 4; j++) {
                    int yy = iy - 1 + j;
                    const float *l;
                    float a = 0.0f;
                    yy = yy < 0 ? 0 : (yy > 63 ? 63 : yy);
                    l = imgF + 64 * yy;
                    for (i = 0; i < 4; i++) { int xx = ix - 1 + i; xx = xx < 0 ? 0 : (xx > 63 ? 63 : xx); a += wx[i] * l[xx]; }
                    acc += wy[j] * a;
                }
                imgG[96 * y + x] = acc;
            }
        }
        s += imgG[96 * 48 + 48];
    }
    v.f = s;
    return v.u;
}
static unsigned long e_tri(long n) {                /* tri par tas de 1 024 entiers : code entier plein de branchements */
    u32 t[1024], g = 2463534242u, s = 0;
    long k;
    int i;
    for (k = 0; k < n; k++) {
        int m = 1024, p, c;
        for (i = 0; i < 1024; i++) { g ^= g << 13; g ^= g >> 17; g ^= g << 5; t[i] = g; }
        for (i = m / 2 - 1; i >= 0; i--)             /* tas */
            for (p = i; (c = 2 * p + 1) < m; p = c) {
                if (c + 1 < m && t[c + 1] > t[c]) c++;
                if (t[p] >= t[c]) break;
                { u32 x = t[p]; t[p] = t[c]; t[c] = x; }
            }
        while (--m > 0) {
            { u32 x = t[0]; t[0] = t[m]; t[m] = x; }
            for (p = 0; (c = 2 * p + 1) < m; p = c) {
                if (c + 1 < m && t[c + 1] > t[c]) c++;
                if (t[p] >= t[c]) break;
                { u32 x = t[p]; t[p] = t[c]; t[c] = x; }
            }
        }
        s ^= t[17] + t[1000];
    }
    return s;
}

static const Essai ESSAIS_PORTABLES[] = {
    { "entiers (32 bits)",                 "M op/s",        6.0e-6,  e_entiers },
    { "flottants, simple precision",       "M flop/s",      8.0e-6,  e_flottants },
    { "flottants, double precision",       "M flop/s",      8.0e-6,  e_doubles },
    { "fonctions (exponentielle, racine)", "M appels/s",    2.0e-6,  e_fonctions },
    { "memoire, copie",                    "Mo/s",          0.0625,  e_copie },
    { "memoire, lecture",                  "Mo/s",          0.0625,  e_lecture },
    { "filtre : flou 3 x 3 (entiers)",     "M pixels/s",    0.016384, e_flou },
    { "filtre : RVB -> Lab (double)",      "M pixels/s",    1.0e-6,  e_lab },
    { "filtre : bicubique (simple)",       "M pixels/s",    0.009216, e_bicubique },
    { "tri par tas (entiers, branches)",   "M elements/s",  0.001024, e_tri },
};
#define N_PORTABLES ((int)(sizeof(ESSAIS_PORTABLES) / sizeof(ESSAIS_PORTABLES[0])))

/* ------------------------------------------------------------------ empreintes portables (résultats exacts) */
static u32 empreinte_entiers(void) {
    u32 a = 0x9E3779B9u, h = 0;
    s32 b = -123456789;
    int i;
    for (i = 0; i < 4000; i++) {
        unsigned long long p = (unsigned long long)a * (unsigned long long)(a ^ 0x5bd1e995u);
        a = a * 2654435761u + (u32)i;
        b = b / ((i & 7) - 4 == 0 ? 3 : (i & 7) - 4) + (s32)(a >> 3);   /* divisions signées, diviseurs négatifs */
        h ^= (u32)(p >> 32) + (u32)p + (u32)b + ((a << (i & 31)) | (a >> ((32 - (i & 31)) & 31)));
        h = (h << 5) | (h >> 27);
    }
    return h;
}
static u32 empreinte_doubles(void) {
    union { double d; u32 u[2]; } v;
    double x = 1.0, y = 0.7, z;
    u32 h = 0;
    int i;
    volatile double zero = 0.0, grand = 1e308, minuscule = 1e-310;
    for (i = 0; i < 2000; i++) {
        x = x * 1.0000001 + y / (3.0 + (double)(i & 15));   /* multiplication-addition (fmadd), division */
        y = y - x * 1e-7;
        v.d = x; h ^= v.u[0] + v.u[1]; h = (h << 7) | (h >> 25);
    }
    z = minuscule * 0.75;                                 /* dénormalisé */
    v.d = z; h ^= v.u[0] ^ v.u[1];
    z = zero / zero;                                      /* NaN par défaut */
    v.d = z; h ^= v.u[0] * 3u + v.u[1];
    z = grand * 10.0;                                     /* infini */
    v.d = z - z; h ^= v.u[0] + 7u * v.u[1];
    v.d = (double)(float)x; h ^= v.u[0] + v.u[1];         /* arrondi en simple */
    h ^= (u32)(s32)(x * 1000.0) + (u32)(s32)(-2.5) * 13u + (u32)(s32)(2.5);   /* troncatures */
    return h;
}
static u32 empreinte_fonctions(void) {
    union { float f; u32 u; } v;
    u32 h = 0;
    int i;
    for (i = 1; i < 300; i++) {
        float x = (float)i * 0.037f;
        v.f = m_exp(-x); h += v.u;
        v.f = m_sqrt(x); h ^= v.u;
        v.f = m_atan2(x - 5.0f, 2.0f); h += v.u * 3u;
        h = (h << 3) | (h >> 29);
    }
    return h;
}

/* 0.18 : les trois empreintes portables, aussi pour le banc de la sonde Mac OS 9 (0 entiers, 1 doubles, 2 fonctions) */
unsigned long sonde_empreinte(int k) {
    return k == 0 ? (unsigned long)empreinte_entiers() : k == 1 ? (unsigned long)empreinte_doubles()
                  : (unsigned long)empreinte_fonctions();
}

/* ------------------------------------------------------------------ voyage */
typedef struct { const char *nom; float cible[3]; float arret, orbite, angle; } Etape;      /* r33 : secondes et radians autour de la cible */
static const Etape TOUR[] = {
    { "Pleiades",           { -121.50f,  28.85f,  -54.19f },   6.0f, 0, 0 },
    { "nebuleuse d'Orion",  { -333.0f,  -200.0f, -137.0f },   30.0f, 0, 0 },
    { "Hyades",             {  -43.5f,     0.0f,  -17.9f },    4.0f, 0, 0 },
    { "centre galactique",  { 8178.0f,     0.0f,    0.0f }, 8000.0f, 0, 0 },
    { "Soleil",             {    0.0f,     0.0f,    0.0f },    1.0f, 0, 0 },
};
/* r33 : le voyage du visuel : une halte devant chaque lieu, en tournant autour (demande d'Alex) ; celui de l'animation ne change pas */
static const Etape TOUR_VISUEL[] = {
    { "Pleiades",                { -121.50f,   28.85f,  -54.19f },   10.0f, 14.0f, 1.8f },
    { "nebuleuse de la Californie", { -282.8f,  99.6f,   -64.0f },   17.0f, 14.0f, 2.0f },
    { "nebuleuse d'Orion",       { -339.9f,  -188.5f,   -136.8f },   12.0f, 20.0f, 2.8f },
    { "Tete de Cheval",          { -359.8f,  -183.0f,   -121.7f },   13.0f, 14.0f, 2.0f },
    { "nebuleuse de la Rosette", { -1428.3f, -706.1f,    -57.6f },   42.0f, 18.0f, 2.6f },
    { "centre galactique",       { 8178.0f,     0.0f,      0.0f }, 8000.0f, 0, 0 },
    { "nebuleuse de l'Helice",   {   87.4f,    63.8f,   -167.4f },    1.3f, 16.0f, 2.8f },
    { "Hyades",                  {  -43.5f,     0.0f,    -17.9f },    7.0f, 10.0f, 1.4f },
    { "Soleil",                  {    0.0f,     0.0f,      0.0f },    1.0f, 0, 0 },
};
#define N_TOUR ((int)(sizeof(TOUR) / sizeof(TOUR[0])))
#define T_ROTATION 3.5
#define T_TRAJET 18.0

static float lisse(float x) { x = x < 0 ? 0 : (x > 1 ? 1 : x); return x * x * (3.0f - 2.0f * x); }
static void normer(float v[3]) {
    float n = m_sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (n > 0) { v[0] /= n; v[1] /= n; v[2] /= n; }
}

typedef struct {
    int etape;              /* étape visée */
    const Etape *lieux; int nlieux;
    int phase;              /* 0 rotation, 1 trajet, 2 orbite */
    double debut;           /* début de la phase */
    float p0[3], d0[3];     /* position et direction au début de l'étape */
    float pos[3], dir[3];
} Tour;

static void tour_commencer(Tour *t, int etape, double maintenant) {
    int k;
    t->etape = etape % t->nlieux; t->phase = 0; t->debut = maintenant;
    for (k = 0; k < 3; k++) { t->p0[k] = t->pos[k]; t->d0[k] = t->dir[k]; }
}
/* avance le voyage ; renvoie la part du trajet faite (0 à 1), -1 pendant la rotation et l'orbite */
static float tour_avancer(Tour *t, double maintenant, Camera *cam) {
    const Etape *e = &t->lieux[t->etape];
    float vers[3], L, s, c[3];
    int k;
    for (k = 0; k < 3; k++) vers[k] = e->cible[k] - t->p0[k];
    L = m_sqrt(vers[0] * vers[0] + vers[1] * vers[1] + vers[2] * vers[2]);
    normer(vers);
    if (t->phase == 0 && t->lieux != TOUR) {             /* r33 : vitesse égale sur un grand cercle ; un demi-tour prend plus de temps */
        float d = t->d0[0] * vers[0] + t->d0[1] * vers[1] + t->d0[2] * vers[2], p[3], n = 0, angle, duree;
        for (k = 0; k < 3; k++) { p[k] = vers[k] - d * t->d0[k]; n += p[k] * p[k]; }
        n = m_sqrt(n); angle = m_atan2(n, d);
        if (n < 0.02f) { p[0] = -t->d0[1]; p[1] = t->d0[0]; p[2] = 0.0f; }      /* juste derrière (ou devant) : par le côté */
        normer(p);
        duree = 2.0f + 1.7f * angle;
        s = lisse((float)(maintenant - t->debut) / duree) * angle;
        for (k = 0; k < 3; k++) t->dir[k] = t->d0[k] * m_cos(s) + p[k] * m_sin(s);
        normer(t->dir);
        if (maintenant - t->debut >= duree) { t->phase = 1; t->debut = maintenant; }
        s = -1.0f;
    } else if (t->phase == 0) {
        s = lisse((float)((maintenant - t->debut) / T_ROTATION));
        for (k = 0; k < 3; k++) t->dir[k] = t->d0[k] + (vers[k] - t->d0[k]) * s;
        normer(t->dir);
        if (maintenant - t->debut >= T_ROTATION) { t->phase = 1; t->debut = maintenant; }
        s = -1.0f;
    } else if (t->phase == 2) {                          /* autour de la cible : départ et arrivée en douceur ; axe : le nord galactique redressé */
        float a = (float)((maintenant - t->debut) / e->orbite), th, co, si, ax[3], q[3], v[3], n;
        a = a > 1.0f ? 1.0f : a;
        th = (a < 0.2f ? a * a * 2.5f : a > 0.8f ? 0.8f - (1.0f - a) * (1.0f - a) * 2.5f : a - 0.1f) * 1.25f * e->angle;
        co = m_cos(th); si = m_sin(th);
        for (k = 0; k < 3; k++) q[k] = t->p0[k] - e->cible[k];
        n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2];
        for (k = 0; k < 3; k++) ax[k] = (k == 2 ? 1.0f : 0.0f) - q[k] * q[2] / n;
        normer(ax);
        v[0] = ax[1] * q[2] - ax[2] * q[1]; v[1] = ax[2] * q[0] - ax[0] * q[2]; v[2] = ax[0] * q[1] - ax[1] * q[0];
        for (k = 0; k < 3; k++) { q[k] = q[k] * co + v[k] * si; t->pos[k] = e->cible[k] + q[k]; t->dir[k] = -q[k]; }
        normer(t->dir);
        if (a >= 1.0f) tour_commencer(t, t->etape + 1, maintenant);
        s = -1.0f;
    } else {
        float parcours = L - e->arret, a;
        if (parcours < 0) parcours = 0;
        if (parcours > 400.0f && e->arret > 1000.0f) parcours = 400.0f;        /* le centre galactique : 400 pc dans sa direction */
        a = (float)((maintenant - t->debut) / T_TRAJET);
        s = lisse(a);
        for (k = 0; k < 3; k++) { t->pos[k] = t->p0[k] + vers[k] * parcours * s; t->dir[k] = vers[k]; }
        if (a >= 1.0f && e->orbite > 0) { t->phase = 2; t->debut = maintenant; for (k = 0; k < 3; k++) t->p0[k] = t->pos[k]; }
        else if (a >= 1.0f) tour_commencer(t, t->etape + 1, maintenant);
    }
    for (k = 0; k < 3; k++) c[k] = t->pos[k] + t->dir[k] * 10.0f;
    camera_viser(cam, t->pos, c);
    return s;
}

/* ------------------------------------------------------------------ déroulé */
typedef struct {
    Essai e;
    long n;                 /* tours par tranche (étalonné) */
    double t, travail;      /* temps et tours cumulés dans la passe */
    unsigned long emp, emp1;/* empreinte de la passe, et celle de la passe 1 */
    int fini, saute;
    double tmax;            /* 0.14 : tranche la plus longue de la passe (s), ses tours, son image */
    long nmax, imax;
} Etat;

static double d_somme = 0.0, d_max = 0.0;          /* écritures de l'état : temps (gel, saccade ?) */
static long d_n = 0;
static void etat_disque(int passe, const char *essai, long image, double t) {
    Texte s;
    double t0 = pf_secondes(), dt;
    t_init(&s, 256);
    t_ligne(&s, "Gaia " GV_VERSION " - etat (pour retrouver un gel ou un plantage)");
    t_ajout(&s, "passe : "); t_entier(&s, passe); t_ajout(&s, "\n");
    t_ajout(&s, "essai : "); t_ajout(&s, essai); t_ajout(&s, "\n");
    t_ajout(&s, "image : "); t_entier(&s, image); t_ajout(&s, "\n");
    t_ajout(&s, "temps : "); t_entier(&s, (long)t); t_ajout(&s, " s\n");
    pf_ecrire(ETAT, s.b, s.n);
    pf_free(s.b);
    dt = pf_secondes() - t0;
    d_somme += dt; d_n++;
    if (dt > d_max) d_max = dt;
}
/* la ligne « cle : valeur » d'un texte (retours CR ou LF), copiée dans v ; 0 si absente */
static int ligne_etat(const char *b, long n, const char *cle, char *v, int max) {
    long i = 0, L = 0;
    while (cle[L]) L++;
    while (i < n) {
        long d = i, k = 0;
        while (i < n && b[i] != '\r' && b[i] != '\n') i++;
        if (i - d > L && b[d] == cle[0]) {
            for (k = 0; k < L && b[d + k] == cle[k]; k++) {}
            if (k == L) {
                int m = 0;
                long j = d + L;
                while (j < i && m < max - 1) v[m++] = b[j++];
                v[m] = 0;
                return 1;
            }
        }
        i++;
    }
    return 0;
}
static int pareil(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

/* l'étape où le passage précédent s'est arrêté (gel, plantage), lue au lancement ; vide sinon */
static char essai_plante[128];

/* pour la plateforme : une étape risquée (empreintes, préparations) est annoncée sur le disque avant d'être faite ;
   0 si elle a planté au passage précédent (à sauter cette fois) */
int sonde_etape(const char *nom) {
    if (essai_plante[0] && pareil(nom, essai_plante)) return 0;
    etat_disque(0, nom, 0, 0.0);
    return 1;
}

/* le nombre d'étoiles à lire à l'image suivante, d'après celle-ci (secondes : toute l'image, les étoiles seules). r25 : on n'en retire que si
   elles pèsent (plus du quart) ; si elles ne pèsent presque rien (moins de 15 %), on en remet ; jamais moins de 3 000.
   r36 : par RAVE, le temps de la carte ne dit pas à qui il est dû : trop lent, on retire des étoiles et du gaz ; le gaz revient en premier.
   r37 : au plus deux fois ce qui tient dans l'image, si toutes se voyaient d'un coup : l'entrée dans un amas prenait 0,4 s (Mac mini 2018, 27 déc.) */
static double regler(double budget, double image, double etoiles, double cible, long dessinees) {
    if (image > 1.1 * cible) {
        if (sonde_rave) { budget *= 0.85; sonde_gaz *= 0.95f; if (sonde_gaz < 0.25f) sonde_gaz = 0.25f; }
        else if (etoiles > 0.25 * image) budget *= 0.85;
        else if (etoiles < 0.15 * image) budget *= 1.03;
    } else if (image < 0.85 * cible) {
        if (sonde_gaz < 1.0f) { sonde_gaz *= 1.05f; if (sonde_gaz > 1.0f) sonde_gaz = 1.0f; }
        else if (!sonde_rave || dessinees < ETOILES_RAVE / 10 * 9) budget *= 1.06;
    }
    if (dessinees > 500 && etoiles > 0.0 && budget > 2.0 * cible * (double)dessinees / etoiles) budget = 2.0 * cible * (double)dessinees / etoiles;
    return budget < 3000.0 ? 3000.0 : budget > 300000.0 ? 300000.0 : budget;
}

int sonde_lancer(void) {
    Ciel ciel;
    Rendu r;
    Params p;
    Camera cam, camCiel;
    Tour tour;
    Temps tm;
    const Essai *propres = 0;
    Etat *es;
    unsigned char *etat = 0;
    const char *source;
    char v[64];
    long taille, image = 0, i, n_essais, n_propres;
    int W, H, passe = 1, cour = 0, rangee = 0, k, fin_seule = 0;
    int tranches = 3, tr_min = 99, tr_max = 0;      /* fond : calculé en « tranches » images (2 à 8 : 7,5 à 1,9 par s) */
    long n_fonds = 0, im_seconde = 0;
    double t_tranche = 0.0, derniere_seconde = 0.0;
    double t0, maintenant, debutImage, finRendu, dernierEtat = 0.0, debutPasse, duree_tranche;
    long faites;
    double s_sel = 0, s_et = 0, s_ec = 0, s_ciel = 0, s_ciel_n = 0, s_aff = 0, s_img = 0, s_tranches = 0;
    double ecart_max = 0;
    double pire_t[5] = {0, 0, 0, 0, 0};             /* les 5 pires saccades de la passe : durée, essai, image */
    double pire_d[5][5];                             /* 0.14 : leur détail (ms) : fond, étoiles, affichage, essais,
                                                        et leur durée selon la seconde horloge */
    double f_ciel = 0, f_aff = 0, debut2 = 0, debutPasse2 = 0;
    double h_ecart = 0;                              /* plus grand écart entre les deux horloges, sur une image (s) */
    const char *pire_e[5] = {0, 0, 0, 0, 0}, *essai_image = "rendu et affichage";
    long pire_i[5] = {0, 0, 0, 0, 0}, n_saccades = 0;
    long budget_min = 1000000, budget_max = 0, n_lentes = 0;
    float gaz_min = 1.0f;
    float champ = 60.0f, part;
    double budgetf = 20000.0;
    long hist[8] = {0, 0, 0, 0, 0, 0, 0, 0};          /* intervalles : <67, <80, <100, <133, <200, <333, <500, plus (ms) */
    /* 0.22 (demande 6 du fil SSS) : le temps d'une image qui n'est dans aucune des six parts du journal
       (annonce d'un essai, attente de la cadence, reste du rendu, reste) et le temps entre deux images */
    double h_annonce, h_attente, h_appel, h_anim = 0, entre, finInterv = 0;
    long h_appels;
    double s_hors = 0, s_annonce = 0, s_attente = 0, s_autre = 0, s_reste = 0, s_appels = 0;
    double s_entre = 0, s_ligne = 0, s_disque = 0, s_evt = 0;
    double m_hors = 0, m_appel = 0, m_reste = 0, m_entre = 0, m_evt = 0;
    long n_hors33 = 0, n_hors100 = 0;
    double pire_h[5][7];                             /* les pires : hors parts, annonce, attente, appels, le plus long,
                                                        autre rendu, temps avant l'image */
    const Dessin *d3 = sonde_dessin;                 /* r36 (Alex) : les trois affichages du monde par le même dessin */
    int perdu = 0;
    double debutPrec = 0.0, s_dess = 0.0;            /* r36 : début de l'image précédente ; étoiles dessinées */
    long n_interv = 0, n_sous15 = 0;

    if (J.b) pf_free(J.b);
    t_init(&J, 32768);
    t_ligne(&J, "Gaia " GV_VERSION " - sonde (animation plein ecran, essais pendant l'animation)");
    t_ajout(&J, "Plateforme : "); t_ligne(&J, pf_nom());
    pf_infos(&J);

    /* ---- le passage précédent s'est-il bien terminé ? */
    essai_plante[0] = 0;
    taille = pf_lire(ETAT, &etat);
    t_ligne(&J, "");
    if (taille > 0) {
        if (!ligne_etat((const char *)etat, taille, "fin : ", v, sizeof v)) {
            char im[32], tt[32];
            ligne_etat((const char *)etat, taille, "essai : ", essai_plante, sizeof essai_plante);
            if (!ligne_etat((const char *)etat, taille, "image : ", im, sizeof im)) im[0] = 0;
            if (!ligne_etat((const char *)etat, taille, "temps : ", tt, sizeof tt)) tt[0] = 0;
            t_ajout(&J, "!! Le passage precedent s'est arrete sans finir (gel ou plantage), pendant : ");
            t_ajout(&J, essai_plante[0] ? essai_plante : "(inconnu)");
            t_ajout(&J, " ; image "); t_ajout(&J, im); t_ajout(&J, ", apres "); t_ajout(&J, tt);
            t_ligne(&J, ". Cet essai est saute cette fois.");
        } else t_ligne(&J, "Passage precedent : termine normalement.");
        pf_free(etat);
    } else t_ligne(&J, "Passage precedent : rien a reprendre (fini normalement, ou premier lancement).");
    etat_disque(0, "lancement", 0, 0.0);

    /* ---- données */
    if (sonde_ciel(&ciel, &source, 0, 0, 0)) { t_ligne(&J, MSG_CATALOGUE); ecrire(); return 1; }
    t_ajout(&J, "Donnees : "); t_ajout(&J, source); t_ajout(&J, ", "); t_entier(&J, (long)ciel.ne);
    t_ligne(&J, " etoiles");

    /* ---- tampons des essais */
    memA = (u32 *)pf_alloc(4 * MEM_MOTS); memB = (u32 *)pf_alloc(4 * MEM_MOTS);
    imgA = (u8 *)pf_alloc(3 * 128 * 128); imgB = (u8 *)pf_alloc(3 * 128 * 128);
    imgF = (float *)pf_alloc(4 * 64 * 64); imgG = (float *)pf_alloc(4 * 96 * 96);
    if (!memA || !memB || !imgA || !imgB || !imgF || !imgG) { t_ligne(&J, "Memoire insuffisante."); ecrire(); return 1; }
    for (i = 0; i < MEM_MOTS; i++) { memA[i] = (u32)i * 2654435761u; memB[i] = 0; }
    for (i = 0; i < 3 * 128 * 128; i++) { imgA[i] = (u8)((i * 37) ^ (i >> 7)); imgB[i] = 0; }
    for (i = 0; i < 64 * 64; i++) imgF[i] = (float)((i * 29) % 255) / 255.0f;

    /* ---- empreintes (une fois ici ; refaites à chaque passe) */
    t_ligne(&J, "");
    t_ligne(&J, "1. Empreintes de calcul (a comparer entre le vrai G4 et les emulateurs : elles doivent etre identiques)");
    t_ajout(&J, "  entiers (mul, div signees, rotations)  "); t_hex(&J, empreinte_entiers()); t_ajout(&J, "\n");
    t_ajout(&J, "  doubles (fmadd, div, denormaux, NaN)   "); t_hex(&J, empreinte_doubles()); t_ajout(&J, "\n");
    t_ajout(&J, "  fonctions (exp, racine, atan2)         "); t_hex(&J, empreinte_fonctions()); t_ajout(&J, "\n");
    pf_empreintes(&J);
    ecrire();

    /* ---- l'image animée */
    pf_ecran(&W, &H);
    p.W = W; p.H = H; p.champ = champ; p.magLimite = 10.0f; p.budget = 20000; p.K = (int)ciel.K; p.ciel = 1; p.lueurs = 0;
    p.anim = 1;
    sonde_rave = 0;
    if (d3) {
        int w = W, h = H;
        if (rendu_creer(&r, &p)) d3 = 0;
        else if (!d3->ouvrir(&r, &ciel, &w, &h)) { rendu_detruire(&r); d3 = 0; }
        else { W = w; H = h; sonde_rave = 1; }
        if (!d3) { sonde_dessin = 0; pf_ecran(&W, &H); p.W = W; p.H = H; }      /* refusé : tout de suite par le processeur */
    }
    if (!d3 && (rendu_creer(&r, &p) || anim_creer(&r, (u32 *)pf_image(W, H, 0), (u32 *)pf_image(W, H, 1)))) { t_ligne(&J, "Memoire insuffisante pour l'image."); ecrire(); return 1; }
    t_ligne(&J, "");
    t_ajout(&J, "2. Animation : "); t_entier(&J, W); t_ajout(&J, " x "); t_entier(&J, H);
    t_ajout(&J, " ; 15 images/s au moins, 20 visees, 30 au plus : le temps libre va aux etoiles (3 000 a 300 000 lues), puis a la cadence");
    if (d3) { t_ajout(&J, " ; dessin par RAVE, moteur "); t_ajout(&J, d3->nom); t_ligne(&J, " : ciel lisse, nebuleuses"); t_ajout(&J, "   RAVE : "); t_ligne(&J, d3->note); }
    else t_ligne(&J, " ; dessin par le processeur : fond calcule par morceaux\n   (pleine qualite et zoom lent en trajet, degrade en rotation) ; pas de halos, pas de nebuleuses ; tramage 8 x 8");
    if (!d3) t_ligne(&J, r.images_externes ? "   images dessinees directement dans la memoire de l'affichage (pas de recopie)"
                                  : "   images recopiees vers l'affichage a chaque image");

    /* ---- les essais */
    n_propres = pf_essais(&propres);
    n_essais = N_PORTABLES + n_propres;
    es = (Etat *)pf_alloc(sizeof(Etat) * (unsigned long)n_essais);
    if (!es) { t_ligne(&J, "Memoire insuffisante."); ecrire(); return 1; }
    for (i = 0; i < n_essais; i++) {
        es[i].e = i < N_PORTABLES ? ESSAIS_PORTABLES[i] : propres[i - N_PORTABLES];
        es[i].n = 0; es[i].t = 0; es[i].travail = 0; es[i].emp = 0; es[i].emp1 = 0; es[i].fini = 0;
        es[i].tmax = 0; es[i].nmax = 0; es[i].imax = 0;
        es[i].saute = essai_plante[0] && pareil(es[i].e.nom, essai_plante);
    }

    /* ---- départ : Soleil, vers les Pléiades ; le premier fond calculé d'un coup */
    tour.pos[0] = tour.pos[1] = tour.pos[2] = 0.0f;
    tour.dir[0] = -0.88f; tour.dir[1] = 0.21f; tour.dir[2] = -0.40f; normer(tour.dir);
    tour.lieux = TOUR; tour.nlieux = N_TOUR;
    tour_commencer(&tour, 0, 0.0);
    t0 = pf_secondes();
    tour_avancer(&tour, 0.0, &cam);
    if (!d3) { pf_message("Preparation du ciel..."); anim_ciel(&r, &ciel, &cam, champ, 1, 0, H); anim_echanger(&r); }
    camCiel = cam;
    debutPasse = pf_secondes(); debutPasse2 = pf_secondes2();
    etat_disque(passe, "animation", 0, 0.0);

    for (;;) {
        double t_tr = 0;
        int arret = 0;
        debutImage = pf_secondes();
        entre = finInterv > 0.0 ? debutImage - finInterv : 0.0;     /* depuis la fin de l'intervalle précédent */
        if (debutPrec > 0.0) { n_interv++; if (debutImage - debutPrec > P_MIN) n_sous15++; }      /* r36 : d'un début à l'autre : tout compris */
        debutPrec = debutImage;
        h_annonce = 0.0; h_attente = 0.0; h_appel = 0.0; h_appels = 0;
        debut2 = pf_secondes2();
        maintenant = debutImage - t0;
        part = tour_avancer(&tour, maintenant, &cam);
        /* fond : rotation -> dégradé, recalculé en entier à chaque image ; trajet -> pleine qualité, calculé par
           morceaux (« tranches » images par fond : 2 à 8, selon ce que la machine peut faire en 20 % de l'image),
           champ resserré de 6 % au fil du trajet (zoom lent) */
        {
            double tc = pf_secondes(), dt;
            if (d3) n_fonds++;                        /* RAVE : le ciel est dans l'image même */
            else if (part < 0.0f) {
                anim_ciel(&r, &ciel, &cam, champ, 0, 0, H); anim_echanger(&r);
                rangee = 0; n_fonds++;
            } else {
                int y0, y1;
                if (rangee == 0) {
                    camCiel = cam;
                    if (t_tranche > 0.25 * P_CIBLE && tranches < 8) tranches++;          /* trop lent : plus fin */
                    else if (t_tranche < 0.10 * P_CIBLE && tranches > 2) tranches--;     /* rapide : plus vite */
                    if (tranches < tr_min) tr_min = tranches;
                    if (tranches > tr_max) tr_max = tranches;
                    t_tranche = 0.0;
                }
                y0 = (int)((long)H * rangee / tranches) & ~7;
                y1 = rangee == tranches - 1 ? H : (int)((long)H * (rangee + 1) / tranches) & ~7;
                anim_ciel(&r, &ciel, &camCiel, champ * (1.0f - 0.06f * part), 1, y0, y1);
                if (++rangee == tranches) { anim_echanger(&r); rangee = 0; n_fonds++; }
            }
            dt = pf_secondes() - tc;
            if (part >= 0.0f && dt > t_tranche) t_tranche = dt;
            s_ciel += dt; s_ciel_n += 1;
            f_ciel = dt;
        }
        r.p.budget = (int)budgetf;
        h_anim = pf_secondes();
        if (d3) {                                     /* les mêmes six parts : fond (ciel et gaz), étoiles, affichage (renderEnd) */
            if (!d3->image(&r, &ciel, &cam, &tm)) { perdu = 1; break; }
            f_ciel = tm.ciel; f_aff = tm.ecran; tm.ecran = 0.0;
            h_anim = pf_secondes() - h_anim - f_ciel - f_aff;
            s_ciel += f_ciel; s_aff += f_aff;
        } else {
            anim_image(&r, &ciel, &cam, &tm);
        h_anim = pf_secondes() - h_anim;
        }
        if (!d3) {
            double ta = pf_secondes();
            pf_afficher(r.image, W, H);
            f_aff = pf_secondes() - ta;
            s_aff += f_aff;
        }
        finRendu = pf_secondes();
        s_sel += tm.selection; s_et += tm.etoiles; s_ec += tm.ecran; image++; s_img += 1; s_dess += (double)tm.dessinees;
        if (r.p.budget < budget_min) budget_min = r.p.budget;
        if (r.p.budget > budget_max) budget_max = r.p.budget;
        if (sonde_gaz < gaz_min) gaz_min = sonde_gaz;
        /* nombre d'étoiles : le dessin et une tranche d'essai font 20 images/s ; les essais : une tranche par image, plus courte
           si le dessin a déjà pris presque tout le temps (r36) */
        budgetf = regler(budgetf, finRendu - debutImage, tm.selection + tm.etoiles, P_CIBLE - 0.002 - (cour < n_essais ? TRANCHE : 0.0), tm.dessinees);
        duree_tranche = P_MIN - 0.004 - (finRendu - debutImage);
        if (duree_tranche > TRANCHE) duree_tranche = TRANCHE;
        if (duree_tranche < 0.003) duree_tranche = 0.003;
        for (faites = 0; cour < n_essais; faites++) {
            Etat *x = &es[cour];
            double ts, dt;
            long nt;
            if (x->saute) { x->fini = 1; cour++; continue; }
            if (x->n == 0) {                          /* nouvel essai : état sur le disque (gel, plantage) */
                char msg[128];
                long m = 0;
                const char *a = "Essai : ";
                while (*a && m < 100) msg[m++] = *a++;
                a = x->e.nom;
                while (*a && m < 126) msg[m++] = *a++;
                msg[m] = 0;
                ts = pf_secondes();
                pf_message(msg);
                etat_disque(passe, x->e.nom, image, maintenant);
                dernierEtat = maintenant;
                h_annonce += pf_secondes() - ts;
                ts = pf_secondes();                  /* empreinte : toujours le même travail (1 tour), compté */
                x->emp = x->e.tranche(1);
                dt = pf_secondes() - ts;
                t_tr += dt; x->t += dt; x->travail += 1.0;
                x->n = 1;
                break;                               /* r36 : l'annonce tient lieu de tranche dans cette image */
            }
            if (faites && pf_secondes() - finRendu > duree_tranche - 0.002) break;
            nt = (long)((double)x->n * (duree_tranche / TRANCHE));      /* n : les tours d'une tranche entière */
            if (nt < 1) nt = 1;
            ts = pf_secondes();
            essai_image = x->e.nom;
            puits ^= x->e.tranche(nt);
            dt = pf_secondes() - ts;
            t_tr += dt;
            x->t += dt; x->travail += (double)nt;
            if (dt > x->tmax) { x->tmax = dt; x->nmax = nt; x->imax = image; }
            if (dt < 0.002 && x->n < 100000000L) x->n *= 2;      /* étalonnage */
            else if (dt > 0.0) { double q = duree_tranche / dt; long nn = (long)((double)x->n * (q > 4.0 ? 4.0 : q)); x->n = nn < 1 ? 1 : nn; }
            if (x->t >= DUREE_ESSAI) {
                x->fini = 1;
                if (passe == 1) x->emp1 = x->emp;
                cour++;
                if (cour == n_essais) break;
            }
        }
        s_tranches += t_tr;
        /* cadence : 30 images/s au plus */
        {
            double ta = pf_secondes(), tb = ta, tc;
            while (tb - debutImage < P_COURTE) {
                arret = pf_interrompu();
                tc = pf_secondes();
                h_appels++;
                if (tc - tb > h_appel) h_appel = tc - tb;
                tb = tc;
                if (arret) break;
            }
            h_attente = tb - ta;
        }
        {
            double iv = pf_secondes() - debutImage, iv2 = pf_secondes2() - debut2;
            double autre = h_anim - (tm.selection + tm.etoiles + tm.ecran);
            double hors = iv - (f_ciel + h_anim + f_aff + t_tr) + autre;      /* hors des six parts du journal */
            double reste = hors - h_annonce - h_attente - autre;
            finInterv = debutImage + iv;
            s_hors += hors; s_annonce += h_annonce; s_attente += h_attente; s_autre += autre; s_reste += reste;
            s_appels += (double)h_appels; s_entre += entre;
            if (hors > m_hors) m_hors = hors;
            if (h_appel > m_appel) m_appel = h_appel;
            if (reste > m_reste) m_reste = reste;
            if (entre > m_entre) m_entre = entre;
            if (hors > 0.033) n_hors33++;
            if (hors > 0.100) n_hors100++;
            if (m_abs((float)(iv - iv2)) > h_ecart && iv2 > 0.0) h_ecart = m_abs((float)(iv - iv2));
            int b = iv < 0.067 ? 0 : iv < 0.080 ? 1 : iv < 0.100 ? 2 : iv < 0.1334 ? 3 : iv < 0.200 ? 4 : iv < 0.334 ? 5 : iv < 0.500 ? 6 : 7;
            hist[b]++;
            if (iv > ecart_max) ecart_max = iv;
            if (iv > 0.1) n_lentes++;
            if (iv > 0.2) n_saccades++;
            if (iv > 0.1) {                              /* image lente : on garde les 5 pires, et l'essai en cours */
                int q = 4;
                if (iv > pire_t[4]) {
                    while (q > 0 && iv > pire_t[q - 1]) {
                        int z;
                        pire_t[q] = pire_t[q - 1]; pire_e[q] = pire_e[q - 1]; pire_i[q] = pire_i[q - 1];
                        for (z = 0; z < 5; z++) pire_d[q][z] = pire_d[q - 1][z];
                        for (z = 0; z < 7; z++) pire_h[q][z] = pire_h[q - 1][z];
                        q--;
                    }
                    pire_t[q] = iv; pire_e[q] = essai_image; pire_i[q] = image;
                    pire_d[q][0] = f_ciel; pire_d[q][1] = tm.total; pire_d[q][2] = f_aff; pire_d[q][3] = t_tr; pire_d[q][4] = iv2;
                    pire_h[q][0] = hors; pire_h[q][1] = h_annonce; pire_h[q][2] = h_attente; pire_h[q][3] = (double)h_appels;
                    pire_h[q][4] = h_appel; pire_h[q][5] = autre; pire_h[q][6] = entre;
                }
            }
            essai_image = "rendu et affichage";
        }
        im_seconde++;
        if (maintenant - derniere_seconde >= 1.0) {    /* une ligne d'état par seconde, à l'écran */
            Texte m;
            t_init(&m, 160);
            t_ajout(&m, "Passe "); t_entier(&m, passe); t_ajout(&m, " \xC2\xB7 ");
            if (cour < n_essais) {
                t_ajout(&m, "essai "); t_entier(&m, cour + 1); t_ajout(&m, "/"); t_entier(&m, n_essais);
                t_ajout(&m, " : "); t_ajout(&m, es[cour].e.nom);
            } else t_ajout(&m, "essais faits");
            t_ajout(&m, " \xC2\xB7 "); t_reel(&m, (double)im_seconde / (maintenant - derniere_seconde), 1);
            t_ajout(&m, " images/s \xC2\xB7 "); t_entier(&m, r.p.budget); t_ajout(&m, " \xC3\xA9toiles");
            pf_message(m.b);
            pf_free(m.b);
            derniere_seconde = maintenant; im_seconde = 0;
            s_ligne += pf_secondes() - finInterv;
        }
        if (maintenant - dernierEtat > 10.0) {        /* battement de coeur : 10 s */
            double td = pf_secondes();
            etat_disque(passe, cour < n_essais ? es[cour].e.nom : "animation", image, maintenant);
            dernierEtat = maintenant;
            s_disque += pf_secondes() - td;
        }
        {
            double te = pf_secondes();
            arret = pf_interrompu();
            te = pf_secondes() - te;
            s_evt += te;
            if (te > m_evt) m_evt = te;
        }
        /* fin d'une passe : le journal */
        if (cour == n_essais || arret) {
            int interrompu = cour < n_essais;
            double duree = pf_secondes() - debutPasse, duree2 = pf_secondes2() - debutPasse2;
            t_ligne(&J, "");
            t_ajout(&J, "Passe "); t_entier(&J, passe);
            t_ajout(&J, interrompu ? " (interrompue)" : ""); t_ajout(&J, " : "); t_reel(&J, duree, 1);
            t_ajout(&J, " s, "); t_entier(&J, (long)s_img); t_ligne(&J, " images");
            t_ajout(&J, "  horloges : Microseconds "); t_reel(&J, duree, 2); t_ajout(&J, " s, seconde horloge (");
            t_ajout(&J, pf_nom_horloge2()); t_ajout(&J, ") "); t_reel(&J, duree2, 2);
            t_ajout(&J, " s ; plus grand ecart sur une image : "); t_reel(&J, h_ecart * 1000.0, 0); t_ligne(&J, " ms");
            sonde_ips = s_img / duree; sonde_etoiles = s_dess / s_img; sonde_tenue = n_interv > 0 ? 100.0 * (double)(n_interv - n_sous15) / (double)n_interv : 0.0;
            /* r36 (Alex) : le banc d'essai de l'animation : la cadence, sa tenue, ce qui est dessiné, et ce qui limite */
            t_ajout(&J, "  tenue : "); t_reel(&J, sonde_tenue, 1); t_ajout(&J, " % des images a 15 images/s ou plus ("); t_entier(&J, n_sous15); t_ajout(&J, " en dessous sur "); t_entier(&J, n_interv);
            t_ajout(&J, ") ; limite : ");
            t_ligne(&J, 1000.0 * s_attente / s_img > 2.0 ? "aucune ici : etoiles au maximum et 30 images/s, cette machine peut plus" : sonde_ips < 15.0 ? "SOUS 15 images/s, meme avec moins d'etoiles et de gaz : voir les temps par image" : "la machine : tout son temps est employe");
            if (!interrompu) {
                t_ajout(&J, "NIVEAU animation.images "); t_reel(&J, sonde_ips, 1); t_ligne(&J, " images/s");
                t_ajout(&J, "NIVEAU animation.tenue "); t_reel(&J, sonde_tenue, 1); t_ligne(&J, " % a 15 images/s ou plus");
                t_ajout(&J, "NIVEAU animation.etoiles "); t_entier(&J, (long)sonde_etoiles); t_ligne(&J, " etoiles/image");
                t_ajout(&J, "NIVEAU animation.debit "); t_reel(&J, sonde_ips * sonde_etoiles / 1000.0, 1); t_ligne(&J, " milliers d'etoiles/s");
            }
            t_ajout(&J, "  images/s : "); t_reel(&J, s_img / duree, 1);
            t_ajout(&J, " ; etoiles lues par image : "); t_entier(&J, budget_min); t_ajout(&J, " a "); t_entier(&J, budget_max);
            if (d3) { t_ajout(&J, " ; taches de gaz : "); t_entier(&J, (long)(100.0f * gaz_min)); t_ajout(&J, " % au moins"); }
            t_ajout(&J, " ; images lentes (> 100 ms) : "); t_entier(&J, n_lentes);
            t_ajout(&J, " ; la plus lente : "); t_reel(&J, ecart_max * 1000.0, 0); t_ligne(&J, " ms");
            if (pire_e[0]) {
                t_ajout(&J, "  saccades (> 200 ms) : "); t_entier(&J, n_saccades);
                t_ligne(&J, " ; les images les plus lentes (> 100 ms) :");
                for (k = 0; k < 5 && pire_e[k]; k++) {             /* 0.14 : où est passé le temps */
                    t_ajout(&J, "    "); t_reel(&J, pire_t[k] * 1000.0, 0); t_ajout(&J, " ms, image "); t_entier(&J, pire_i[k]);
                    t_ajout(&J, " (dernier essai : "); t_ajout(&J, pire_e[k]); t_ajout(&J, ") : fond ");
                    t_reel(&J, pire_d[k][0] * 1000.0, 0); t_ajout(&J, ", etoiles "); t_reel(&J, pire_d[k][1] * 1000.0, 0);
                    t_ajout(&J, ", affichage "); t_reel(&J, pire_d[k][2] * 1000.0, 0); t_ajout(&J, ", essais ");
                    t_reel(&J, pire_d[k][3] * 1000.0, 0); t_ajout(&J, " ms ; selon la seconde horloge : ");
                    t_reel(&J, pire_d[k][4] * 1000.0, 0); t_ligne(&J, " ms");
                    t_ajout(&J, "      hors des six parts "); t_reel(&J, pire_h[k][0] * 1000.0, 0);
                    t_ajout(&J, " ms : annonce d'un essai "); t_reel(&J, pire_h[k][1] * 1000.0, 0);
                    t_ajout(&J, ", attente de la cadence "); t_reel(&J, pire_h[k][2] * 1000.0, 0);
                    t_ajout(&J, " ("); t_entier(&J, (long)pire_h[k][3]); t_ajout(&J, " appels, le plus long ");
                    t_reel(&J, pire_h[k][4] * 1000.0, 0); t_ajout(&J, "), autre rendu "); t_reel(&J, pire_h[k][5] * 1000.0, 0);
                    t_ajout(&J, ", reste ");
                    t_reel(&J, (pire_h[k][0] - pire_h[k][1] - pire_h[k][2] - pire_h[k][5]) * 1000.0, 0);
                    t_ajout(&J, " ; avant l'image "); t_reel(&J, pire_h[k][6] * 1000.0, 0); t_ligne(&J, " ms");
                }
            }
            t_ajout(&J, "  intervalles (ms) <67 : "); t_entier(&J, hist[0]); t_ajout(&J, ", <80 : "); t_entier(&J, hist[1]);
            t_ajout(&J, ", <100 : "); t_entier(&J, hist[2]); t_ajout(&J, ", <133 : "); t_entier(&J, hist[3]);
            t_ajout(&J, ", <200 : "); t_entier(&J, hist[4]); t_ajout(&J, ", <333 : "); t_entier(&J, hist[5]);
            t_ajout(&J, ", <500 : "); t_entier(&J, hist[6]); t_ajout(&J, ", plus : "); t_entier(&J, hist[7]); t_ajout(&J, "\n");
            t_ajout(&J, "  par image (ms) : choix "); t_reel(&J, 1000.0 * s_sel / s_img, 1);
            t_ajout(&J, ", etoiles "); t_reel(&J, 1000.0 * s_et / s_img, 1);
            t_ajout(&J, ", tons et tramage "); t_reel(&J, 1000.0 * s_ec / s_img, 1);
            t_ajout(&J, ", fond "); t_reel(&J, 1000.0 * s_ciel / (s_ciel_n > 0 ? s_ciel_n : 1), 1);
            t_ajout(&J, ", affichage "); t_reel(&J, 1000.0 * s_aff / s_img, 1);
            t_ajout(&J, ", essais "); t_reel(&J, 1000.0 * s_tranches / s_img, 1); t_ajout(&J, "\n");
            /* 0.22 : ce qui n'est dans aucune de ces six parts */
            t_ajout(&J, "  hors de ces six parts, par image (ms) : "); t_reel(&J, 1000.0 * s_hors / s_img, 1);
            t_ajout(&J, " = annonce d'un essai (ligne et etat sur le disque) "); t_reel(&J, 1000.0 * s_annonce / s_img, 1);
            t_ajout(&J, " + attente de la cadence "); t_reel(&J, 1000.0 * s_attente / s_img, 1);
            t_ajout(&J, " + autre rendu "); t_reel(&J, 1000.0 * s_autre / s_img, 1);
            t_ajout(&J, " + reste "); t_reel(&J, 1000.0 * s_reste / s_img, 1); t_ajout(&J, "\n");
            t_ajout(&J, "    attente de la cadence : "); t_reel(&J, s_appels / s_img, 1);
            t_ajout(&J, " appels au systeme par image (evenements ; sur Mac : WaitNextEvent), le plus long ");
            t_reel(&J, 1000.0 * m_appel, 1); t_ligne(&J, " ms");
            t_ajout(&J, "    au plus sur une image : hors parts "); t_reel(&J, 1000.0 * m_hors, 0);
            t_ajout(&J, " ms, reste "); t_reel(&J, 1000.0 * m_reste, 0);
            t_ajout(&J, " ms ; images ou le hors parts depasse 33 ms : "); t_entier(&J, n_hors33);
            t_ajout(&J, ", 100 ms : "); t_entier(&J, n_hors100); t_ajout(&J, "\n");
            t_ajout(&J, "  entre deux images, hors intervalle (ms) : "); t_reel(&J, 1000.0 * s_entre / s_img, 1);
            t_ajout(&J, ", dont ligne d'etat (une par seconde) "); t_reel(&J, 1000.0 * s_ligne / s_img, 1);
            t_ajout(&J, ", etat sur le disque (toutes les 10 s) "); t_reel(&J, 1000.0 * s_disque / s_img, 1);
            t_ajout(&J, ", evenements "); t_reel(&J, 1000.0 * s_evt / s_img, 1);
            t_ajout(&J, " ; au plus "); t_reel(&J, 1000.0 * m_entre, 0); t_ajout(&J, " ms (evenements seuls : ");
            t_reel(&J, 1000.0 * m_evt, 0); t_ligne(&J, " ms)");
            t_ajout(&J, "  fond : "); t_reel(&J, (double)n_fonds / duree, 1); t_ajout(&J, " images/s (calcule en ");
            t_entier(&J, tr_min > tr_max ? 1 : tr_min);
            if (tr_max > tr_min) { t_ajout(&J, " a "); t_entier(&J, tr_max); }
            t_ajout(&J, " morceaux) ; etat sur le disque : "); t_entier(&J, d_n); t_ajout(&J, " ecritures, ");
            t_reel(&J, d_n ? 1000.0 * d_somme / (double)d_n : 0.0, 1); t_ajout(&J, " ms en moyenne, ");
            t_reel(&J, 1000.0 * d_max, 0); t_ligne(&J, " ms au plus");
            t_ligne(&J, "  essais (millions par seconde, pendant l'animation ; empreinte ; = : identique a la passe 1 ; tranche la plus longue)");
            for (i = 0; i < n_essais; i++) {
                Etat *x = &es[i];
                t_ajout(&J, "  "); t_col(&J, x->e.nom, 38);
                if (x->saute) t_ajout(&J, "        saute (plantage au passage precedent)");
                else if (x->t <= 0.0) t_ajout(&J, "        (pas fait)");
                else {
                    t_reel_col(&J, x->e.par_tour * x->travail / x->t, x->e.par_tour * x->travail / x->t < 10 ? 2 : 1, 9);
                    t_ajout(&J, " "); t_col(&J, x->e.unite, 13); t_hex(&J, x->emp);
                    t_ajout(&J, passe > 1 && x->fini ? (x->emp == x->emp1 ? " =" : " DIFFERENTE de la passe 1 !") : "  ");
                    t_ajout(&J, "  max "); t_reel(&J, x->tmax * 1000.0, 0); t_ajout(&J, " ms");
                    if (x->tmax > 0.1) { t_ajout(&J, " ("); t_entier(&J, x->nmax); t_ajout(&J, " tours, image "); t_entier(&J, x->imax); t_ajout(&J, ")"); }
                }
                t_ajout(&J, "\n");
            }
            if (passe > 1) {                          /* empreintes refaites : identiques ? */
                t_ajout(&J, "  empreintes : entiers "); t_hex(&J, empreinte_entiers());
                t_ajout(&J, ", doubles "); t_hex(&J, empreinte_doubles());
                t_ajout(&J, ", fonctions "); t_hex(&J, empreinte_fonctions()); t_ajout(&J, "\n");
            }
            ecrire();
            if (interrompu) break;
            if (sonde_passes_max > 0 && passe >= sonde_passes_max) { fin_seule = 1; break; }     /* r23 : enchaînement */
            /* passe suivante (endurance) */
            passe++; cour = 0; debutPasse = pf_secondes(); debutPasse2 = pf_secondes2(); h_ecart = 0;
            s_sel = s_et = s_ec = s_ciel = s_ciel_n = s_aff = s_img = s_tranches = 0; ecart_max = 0; n_lentes = 0;
            s_dess = 0.0; n_interv = n_sous15 = 0; debutPrec = 0.0;
            n_fonds = 0; tr_min = 99; tr_max = 0; d_somme = 0.0; d_max = 0.0; d_n = 0; n_saccades = 0;
            for (k = 0; k < 5; k++) { pire_t[k] = 0.0; pire_e[k] = 0; pire_i[k] = 0; }
            s_hors = s_annonce = s_attente = s_autre = s_reste = s_appels = s_entre = s_ligne = s_disque = s_evt = 0;
            m_hors = m_appel = m_reste = m_entre = m_evt = 0; n_hors33 = n_hors100 = 0;
            budget_min = 1000000; budget_max = 0; gaz_min = 1.0f;
            for (k = 0; k < 8; k++) hist[k] = 0;
            for (i = 0; i < n_essais; i++) { es[i].n = 0; es[i].t = 0; es[i].travail = 0; es[i].fini = 0; es[i].tmax = 0; es[i].nmax = 0; es[i].imax = 0; }
            pf_message("Passe suivante (endurance)...");
        }
    }
    if (d3) d3->fermer();
    t_ligne(&J, "");
    t_ligne(&J, perdu ? "Contexte RAVE perdu en route." : fin_seule ? "Passes demandees faites. Fin normale." : "Arrete par l'utilisateur. Fin normale.");
    ecrire();
    {
        pf_effacer(ETAT);                                  /* r27 : fin normale = plus de fichier d'état */
    }
    pf_free(es); pf_free(memA); pf_free(memB); pf_free(imgA); pf_free(imgB); pf_free(imgF); pf_free(imgG);
    memA = memB = 0; imgA = imgB = 0; imgF = imgG = 0;
    rendu_detruire(&r);
    ciel_fermer(&ciel);
    return perdu ? 2 : 0;
}

/* ------------------------------------------------------------------ r23 : « performance max » (demande d'Alex)
   Le ciel et les étoiles seuls : ni texte, ni essais, sur tout l'écran (au-delà de 960 × 540 : image calculée à
   demi-taille, 2 × 2 points d'écran par point : pf_ecran_plein). Aussi vite que possible : le nombre d'étoiles
   s'adapte pour tenir 15 images/s au moins (cible : 20) ; 30 au plus. Jusqu'à un clic, Échap ou q.
   Au journal : une ligne toutes les 10 s pendant 5 min, puis une par minute ; le résumé à la fin. */
int sonde_performance(void) {
    Ciel ciel;
    Rendu r;
    Params p;
    Camera cam, camCiel;
    Tour tour;
    Temps tm;
    const char *source;
    long image = 0, n = 0, n_lentes = 0;
    int W, H, facteur = 1, rangee = 0, tranches = 3, lentes = 0;
    float champ = 60.0f, part;
    double t0, tMesure, maintenant, debutImage, iv, budgetf = 20000.0, t_tranche = 0.0;
    double debutLigne, pasLigne = 10.0, pire = 0.0, s_ciel = 0.0, s_et = 0.0, s_aff = 0.0, s_bud = 0.0;
    double mini = 1.0e9, maxi = 0.0;                 /* images/s : la ligne la plus lente, la plus rapide */
    const Dessin *d3 = sonde_dessin;
    double s_etoiles = 0.0;
    int muet = sonde_orbite > 0.0;                                    /* r27, visuel final : le journal est fermé, on n'écrit plus */

    if (J.b) pf_free(J.b);
    t_init(&J, 16384);
    t_ligne(&J, "Gaia " GV_VERSION " - performance max (le ciel et les etoiles seuls, tout l'ecran, aussi vite que possible)");
    t_ajout(&J, "Plateforme : "); t_ligne(&J, pf_nom());
    pf_infos(&J);
    if (sonde_ciel(&ciel, &source, 0, 0, 0)) { t_ligne(&J, MSG_CATALOGUE); if (!muet) ecrire(); return 1; }
    t_ajout(&J, "Donnees : "); t_ajout(&J, source); t_ajout(&J, ", "); t_entier(&J, (long)ciel.ne); t_ligne(&J, " etoiles");
    pf_ecran_plein(&W, &H, &facteur);
    p.W = W; p.H = H; p.champ = champ; p.magLimite = 10.0f; p.budget = 20000; p.K = (int)ciel.K; p.ciel = 1; p.lueurs = 0;
    p.anim = 1;
    sonde_rave = 0;
    if (d3) {
        int w = W * facteur, h = H * facteur;
        p.W = w; p.H = h;
        if (rendu_creer(&r, &p)) d3 = 0;
        else if (!d3->ouvrir(&r, &ciel, &w, &h)) { rendu_detruire(&r); d3 = 0; }
        else { W = w; H = h; facteur = 1; sonde_rave = 1; }
        if (!d3) { p.W = W; p.H = H; }
    }
    if (!d3 && (rendu_creer(&r, &p) || anim_creer(&r, (u32 *)pf_image(W, H, 0), (u32 *)pf_image(W, H, 1)))) {
        t_ligne(&J, "Memoire insuffisante pour l'image."); if (!muet) ecrire(); ciel_fermer(&ciel); return 1;
    }
    t_ajout(&J, "Image calculee : "); t_entier(&J, W); t_ajout(&J, " x "); t_entier(&J, H);
    t_ajout(&J, " ; a l'ecran : "); t_entier(&J, W * facteur); t_ajout(&J, " x "); t_entier(&J, H * facteur);
    t_ajout(&J, facteur > 1 ? " (2 x 2 points d'ecran par point calcule)" : " (un point d'ecran par point calcule)");
    if (d3) { t_ajout(&J, " ; dessin par RAVE, moteur "); t_ligne(&J, d3->nom); t_ajout(&J, "RAVE : "); t_ligne(&J, d3->note); }
    else t_ligne(&J, r.images_externes ? " ; dessin par le processeur, dans la memoire de l'affichage" : " ; dessin par le processeur, images recopiees vers l'affichage");
    t_ligne(&J, "Cadence : 15 images/s au moins (le nombre d'etoiles s'adapte, cible 20), 30 au plus ; pas de halos, pas de texte.");
    t_ligne(&J, "PERF temps_s images_s plus_longue_ms etoiles fond_ms etoiles_ms affichage_ms");
    if (!muet) ecrire();
    if (sonde_visuel) pasLigne = 1.0;
    if (sonde_orbite > 0.0) budgetf = 30000.0;       /* toujours le même travail : une mesure, si la machine tient 15 images/s */
    sonde_reduites = 0; sonde_gaz = 1.0f;

    tour.pos[0] = tour.pos[1] = tour.pos[2] = 0.0f;
    tour.dir[0] = -0.88f; tour.dir[1] = 0.21f; tour.dir[2] = -0.40f; normer(tour.dir);
    tour.lieux = TOUR_VISUEL; tour.nlieux = (int)(sizeof TOUR_VISUEL / sizeof TOUR_VISUEL[0]);
    tour_commencer(&tour, 0, 0.0);
    if (sonde_orbite > 0.0) {                        /* vue du Soleil, puis on tourne : la forme connue des Pléiades d'abord */
        float s = 1.0f - TOUR_VISUEL[0].arret / m_sqrt(TOUR_VISUEL[0].cible[0] * TOUR_VISUEL[0].cible[0] + TOUR_VISUEL[0].cible[1] * TOUR_VISUEL[0].cible[1] + TOUR_VISUEL[0].cible[2] * TOUR_VISUEL[0].cible[2]);
        int k;
        for (k = 0; k < 3; k++) tour.p0[k] = tour.pos[k] = TOUR_VISUEL[0].cible[k] * s;
        tour.phase = 2;
    }
    t0 = tMesure = pf_secondes();
    tour_avancer(&tour, 0.0, &cam);
    if (!d3) { anim_ciel(&r, &ciel, &cam, champ, 1, 0, H); anim_echanger(&r); }
    camCiel = cam;
    debutLigne = pf_secondes();
    for (;;) {
        double tc, dt;
        int arret;
        debutImage = pf_secondes();
        maintenant = debutImage - t0;
        part = tour_avancer(&tour, maintenant, &cam);
        tc = pf_secondes();                          /* le fond : comme l'animation (dégradé en rotation, par morceaux en trajet) */
        if (d3) ;
        else if (part < 0.0f) { anim_ciel(&r, &ciel, &cam, champ, 0, 0, H); anim_echanger(&r); rangee = 0; }
        else {
            int y0, y1;
            if (rangee == 0) {
                camCiel = cam;
                if (t_tranche > 0.25 * P_CIBLE && tranches < 8) tranches++;
                else if (t_tranche < 0.10 * P_CIBLE && tranches > 2) tranches--;
                t_tranche = 0.0;
            }
            y0 = (int)((long)H * rangee / tranches) & ~7;
            y1 = rangee == tranches - 1 ? H : (int)((long)H * (rangee + 1) / tranches) & ~7;
            anim_ciel(&r, &ciel, &camCiel, champ * (1.0f - 0.06f * part), 1, y0, y1);
            if (++rangee == tranches) { anim_echanger(&r); rangee = 0; }
        }
        dt = pf_secondes() - tc;
        if (part >= 0.0f && dt > t_tranche) t_tranche = dt;
        s_ciel += dt;
        r.p.budget = (int)budgetf;
        if (d3) {
            if (!d3->image(&r, &ciel, &cam, &tm)) { d3->fermer(); rendu_detruire(&r); sonde_rave = 0; return 2; }      /* r32 : à refaire par le processeur */
            s_et += tm.selection + tm.etoiles;
            s_ciel += tm.ciel;
            s_aff += tm.ecran;
            tm.ecran = 0.0;
        } else {
            anim_image(&r, &ciel, &cam, &tm);
            s_et += tm.selection + tm.etoiles + tm.ecran;
            tc = pf_secondes();
            pf_afficher(r.image, W, H);
            s_aff += pf_secondes() - tc;
        }
        s_bud += (double)r.p.budget; s_etoiles += (double)tm.dessinees;
        iv = pf_secondes() - debutImage;             /* le travail d'une image, sans l'attente */
        /* r36 : l'orbite garde ses 30 000 étoiles et tout son gaz ; r38 : trois images de suite sous 15 images/s (dix avant : 14,7 en moyenne sur le
           Raspberry Pi 5), elle en retire, un peu plus qu'il ne faut, et le dit */
        if (sonde_orbite <= 0.0) budgetf = regler(budgetf, iv, tm.selection + tm.etoiles + tm.ecran, P_CIBLE, tm.dessinees);
        else if (iv <= 0.95 * P_MIN || maintenant < 0.4) lentes = 0;           /* (0,95 : il y a aussi les événements ; 0,4 s : un émulateur traduit d'abord) */
        else if (++lentes >= 3 && budgetf > 3000.0) {
            double f = 0.9 * P_MIN / iv;
            if (f < 0.4) f = 0.4;
            budgetf *= f; if (budgetf < 3000.0) budgetf = 3000.0;
            if (d3) { sonde_gaz *= (float)f; if (sonde_gaz < 0.25f) sonde_gaz = 0.25f; }
            sonde_reduites = (long)budgetf; lentes = 0;
            if (maintenant < 3.0) { image = 0; s_etoiles = s_ciel = s_et = s_aff = pire = 0.0; n_lentes = 0; tMesure = pf_secondes(); continue; }      /* la mesure commence une fois la charge réglée */
        }
        arret = pf_interrompu() || (sonde_orbite > 0.0 && maintenant >= sonde_orbite);
        while (!arret && sonde_orbite <= 0.0 && pf_secondes() - debutImage < P_COURTE) arret = pf_interrompu();      /* 30 images/s au plus */
        iv = pf_secondes() - debutImage;
        if (iv > pire) pire = iv;
        if (iv > P_MIN) n_lentes++;
        image++; n++;
        if (sonde_orbite > 0.0) {
            if (!arret) continue;
            iv = pf_secondes() - tMesure; sonde_ips = iv > 0.0 ? (double)image / iv : 0.0;
            {   Texte b;
                int k;
                t_init(&b, 200);
                t_entier(&b, W); t_ajout(&b, " x "); t_entier(&b, H); t_ajout(&b, d3 ? ", RAVE, " : ", processeur"); if (d3) t_ajout(&b, d3->nom);
                t_ajout(&b, " ; "); t_entier(&b, image); t_ajout(&b, " images en "); t_reel(&b, iv, 1); t_ajout(&b, " s ; par image : "); t_entier(&b, (long)(s_etoiles / (double)image));
                t_ajout(&b, " etoiles, fond et gaz "); t_reel(&b, s_ciel * 1000.0 / (double)image, 1); t_ajout(&b, " ms, etoiles "); t_reel(&b, s_et * 1000.0 / (double)image, 1);
                t_ajout(&b, ", affichage "); t_reel(&b, s_aff * 1000.0 / (double)image, 1); t_ajout(&b, ", au plus "); t_reel(&b, pire * 1000.0, 0);
                t_ajout(&b, " ; "); t_entier(&b, n_lentes); t_ajout(&b, " sous 15/s");
                for (k = 0; k < 199 && k < b.n; k++) sonde_bilan[k] = b.b[k];
                sonde_bilan[k] = 0;
                pf_free(b.b);
            }
            break;
        }
        if (arret || pf_secondes() - debutLigne >= pasLigne) {
            double d = pf_secondes() - debutLigne, ips = d > 0.0 ? (double)n / d : 0.0;
            if (n > 0 && !muet) {
                if (ips < mini) mini = ips;
                if (ips > maxi) maxi = ips;
                t_ajout(&J, "PERF "); t_entier(&J, (long)(pf_secondes() - t0)); t_ajout(&J, " "); t_reel(&J, ips, 1);
                t_ajout(&J, " "); t_reel(&J, pire * 1000.0, 0); t_ajout(&J, " "); t_entier(&J, (long)(s_bud / (double)n));
                t_ajout(&J, " "); t_reel(&J, s_ciel * 1000.0 / (double)n, 1); t_ajout(&J, " "); t_reel(&J, s_et * 1000.0 / (double)n, 1);
                t_ajout(&J, " "); t_reel(&J, s_aff * 1000.0 / (double)n, 1); t_ligne(&J, "");
                if (sonde_visuel) {
                    sonde_ips = ips;
                    if (pf_note_affichage()[0]) t_ligne(&J, pf_note_affichage());
                    t_ligne(&J, "Journal ferme ici : le visuel continue jusqu'au clic, sans rien ecrire.");
                    muet = 1;
                }
                ecrire();
            }
            if (pf_secondes() - t0 > 300.0) pasLigne = 60.0;
            n = 0; pire = 0.0; s_ciel = s_et = s_aff = s_bud = 0.0;
            debutLigne = pf_secondes();
        }
        if (arret) break;
    }
    if (d3) d3->fermer();
    if (muet) { rendu_detruire(&r); ciel_fermer(&ciel); return 0; }
    t_ligne(&J, "");
    if (pf_note_affichage()[0]) t_ligne(&J, pf_note_affichage());
    t_ajout(&J, "Performance max : "); t_entier(&J, image); t_ajout(&J, " images en "); t_reel(&J, pf_secondes() - t0, 0);
    t_ajout(&J, " s ; images/s par ligne : de "); t_reel(&J, mini < 1.0e8 ? mini : 0.0, 1); t_ajout(&J, " a "); t_reel(&J, maxi, 1);
    t_ajout(&J, " ; images de plus de 67 ms : "); t_entier(&J, n_lentes); t_ligne(&J, "");
    t_ligne(&J, "Arrete par l'utilisateur. Fin normale.");
    ecrire();
    rendu_detruire(&r);
    ciel_fermer(&ciel);
    return 0;
}
