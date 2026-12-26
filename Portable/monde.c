/* Gaia r32 : le monde calculé (voir monde.h). Règles : entiers et flottants simples, + - x / seulement et maths.c, jamais de fmadd
   (-ffp-contract=off), une seule racine carrée pour tous, jamais deux nombres tirés au hasard dans une même expression. */
#include "monde.h"
#include "plateforme.h"
/* maths.c en copie privée : ailleurs il est compilé avec fmadd sous Mac OS 9, ce qui changerait les bits */
#define m_abs w_abs
#define m_floor w_floor
#define m_sqrt w_sqrt
#define m_exp2 w_exp2
#define m_log2 w_log2
#define m_exp w_exp
#define m_log10 w_log10
#define m_pow w_pow
#define m_sin w_sin
#define m_cos w_cos
#define m_tan w_tan
#define m_atan2 w_atan2
#define m_asin w_asin
#include "maths.c"

#define R0 8200.0f                                  /* du Soleil au centre de la Galaxie (pc) */
#define ZS 17.0f                                    /* hauteur du Soleil au-dessus du plan */
#define NBM 50                                      /* tables : magnitudes absolues de -8 à 17, par demi */
#define MAG_VRAIES 6.0f                             /* vues du Soleil, les étoiles jusque-là sont les vraies : on n'en calcule pas */
#define NQ 9                                        /* quantiles des amas : 0, 1/8 ... 1 */

/* ------------------------------------------------------------------ hasard (le même partout) et fonctions */
typedef struct { u32 s; } Hasard;
static u32 meler(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static float un(Hasard *h) { h->s += 0x9e3779b9u; return ((float)(meler(h->s) >> 8) + 0.5f) * (1.0f / 16777216.0f); }      /* ]0, 1[ */
static float attente(Hasard *h) { return -m_log2(un(h)) * 0.69314718f; }                                                    /* loi exponentielle */
static float gauss(Hasard *h) { float s = 0; int i; for (i = 0; i < 6; i++) s += un(h); return (s - 3.0f) * 1.4142f; }
static float racine(float x) {                      /* m_sqrt prend l'instruction du processeur sur x86 : pas les mêmes bits */
    union { float f; u32 u; } v;
    float y;
    if (x <= 0.0f) return 0.0f;
    v.f = x; v.u = 0x5f3759dfu - (v.u >> 1); y = v.f;
    y = y * (1.5f - 0.5f * x * y * y); y = y * (1.5f - 0.5f * x * y * y); y = y * (1.5f - 0.5f * x * y * y);
    return x * y;
}
static float expneg[4096];                          /* e^-t, t de 0 à 16 */
static float en(float t) { return t >= 15.99f ? 0.0f : expneg[(int)(t * 256.0f)]; }
static float sech2(float t) { float a = en(m_abs(t)), b = 1.0f + a * a; return 4.0f * a * a / (b * b); }
static float bras(float x, float y, float R) {      /* 4 spirales de 12,5 degrés : 0 à 1 */
    float a = m_atan2(y, x) - m_log2(R * (1.0f / R0)) * (0.6931f / 0.2217f), c = 0.5f + 0.5f * m_cos(4.0f * a + 2.2f);
    return c * c;
}
static u32 crc_table[256];
static u32 crc(u32 c, const u8 *p, long n) { c = ~c; while (n-- > 0) c = (c >> 8) ^ crc_table[(c ^ *p++) & 255]; return ~c; }

/* ------------------------------------------------------------------ Monde.bin (petit-boutiste, lu octet par octet) */
static u32 l32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u32 l16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static float lf(const u8 *p) { union { u32 u; float f; } v; v.u = l32(p); return v.f; }
static struct {
    float cumul[3][NBM + 1];                        /* étoiles par pc3 plus brillantes que M : jeunes, vieilles, épaisses */
    const u8 *couleur[3];                           /* NBM x 8 quantiles */
    float flux[NBM];
    float age[NQ], rayon[NQ], masse[NQ], gr_rayon[NQ], gr_masse[NQ];     /* amas ouverts ; groupes en dispersion */
    const u8 *guide, *vraies, *bulles, *modeles;    /* modeles (r33) : centre, rayon (4 flottants), puis les taches */
    int gw, gh, nv, nb, nm;
    u32 attendu[6];                                 /* empreintes : étoiles et carte, monde entier puis petit */
} T;
static float quantile(const float *q, float u) { int i = (int)(u * (NQ - 1)); return q[i] + (u * (NQ - 1) - (float)i) * (q[i + 1] - q[i]); }

static int lire(Ciel *c, const u8 *b, long n) {
    int i, k;
    const u8 *p;
    if (n < 64 || b[0] != 'G' || b[1] != 'V' || b[2] != 'M' || b[3] != 'D' || l32(b + 4) != 2 || (long)l32(b + 8) != n) return 1;
    if (crc(0, b + 16, n - 16) != l32(b + 12)) return 1;
    T.gw = (int)l16(b + 16); T.gh = (int)l16(b + 18); T.nv = (int)l32(b + 20); T.nb = (int)l32(b + 24);
    for (i = 0; i < 6; i++) T.attendu[i] = l32(b + 28 + 4 * i);
    T.nm = (int)l32(b + 52); if (l32(b + 56) != NEB_TACHES) return 1;
    p = b + 64;
    for (i = 0; i < 256; i++) for (k = 0; k < 3; k++, p += 4) c->lut[i][k] = lf(p);
    for (k = 0; k < 3; k++) for (i = 0; i <= NBM; i++, p += 4) T.cumul[k][i] = lf(p);
    for (k = 0; k < 3; k++, p += NBM * 8) T.couleur[k] = p;
    for (i = 0; i < NQ; i++, p += 4) T.age[i] = lf(p);
    for (i = 0; i < NQ; i++, p += 4) T.rayon[i] = lf(p);
    for (i = 0; i < NQ; i++, p += 4) T.masse[i] = lf(p);
    for (i = 0; i < NQ; i++, p += 4) T.gr_rayon[i] = lf(p);
    for (i = 0; i < NQ; i++, p += 4) T.gr_masse[i] = lf(p);
    T.bulles = p; p += 20 * T.nb;
    T.guide = p; p += (long)T.gw * T.gh;
    T.vraies = p; p += 8L * T.nv;
    T.modeles = p; p += (16L + 8L * NEB_TACHES) * T.nm;
    for (i = 0; i < NBM; i++) T.flux[i] = m_pow(10.0f, -0.4f * (-8.0f + 0.5f * ((float)i + 0.5f)));
    return p - b == n ? 0 : 1;
}

/* ------------------------------------------------------------------ étoiles : l'atelier */
typedef struct { Ciel *c; long mf, me, mn; u32 graine; int plein; MondeBilan *b; int (*avance)(int); int dit; } Atelier;

static Feuille *feuille_neuve(Atelier *a, const float c[3], float h) {
    Feuille *f;
    int k;
    if ((long)a->c->nf >= a->mf || (long)a->c->ne + (long)a->c->K > a->me) { a->plein = 1; return 0; }
    f = &a->c->f[a->c->nf];
    for (k = 0; k < 3; k++) f->c[k] = f->ce[k] = c[k];
    f->h = f->disp = h; f->debut = a->c->ne; f->n = 0; f->drap = 0; f->lrest = 0; f->crest = 130;
    return f;
}
static void poser(Atelier *a, Feuille *f, const float q[3], float M, int couleur) {
    Etoile *e = &a->c->e[f->debut + f->n];
    int k, m = (int)((M + 14.0f) * 8.0f + 0.5f);
    for (k = 0; k < 3; k++) { float v = q[k] * 32767.0f; e->q[k] = (s16)(v > 32767.0f ? 32767 : v < -32767.0f ? -32767 : (int)v); }
    e->m = (u8)(m < 0 ? 0 : m > 255 ? 255 : m); e->c = (u8)couleur;
    f->n++;
}
static void feuille_finie(Atelier *a, Feuille *f) { if (f->n > 0) { a->c->ne += f->n; a->c->nf++; } }

/* branche : toutes les feuilles faites entre ouvrir et fermer ; elle connaît leur boîte et leur étoile la plus brillante */
static long branche_ouvrir(Atelier *a) {
    Branche *n;
    if ((long)a->c->nb >= a->mn) { a->plein = 1; return -1; }
    n = &a->c->b[a->c->nb]; n->debut = a->c->nf;
    return (long)a->c->nb++;
}
static void branche_fermer(Atelier *a, long i) {
    Branche *n;
    u32 f;
    float lo[3], hi[3], s = 0;
    int k, m = 255;
    if (i < 0) return;
    n = &a->c->b[i];
    n->fin = a->c->nf; n->suite = a->c->nb;
    if (n->fin == n->debut) { a->c->nb = (u32)i; return; }                    /* vide : rien ne reste */
    for (k = 0; k < 3; k++) { lo[k] = 1e9f; hi[k] = -1e9f; }
    for (f = n->debut; f < n->fin; f++) {
        const Feuille *p = &a->c->f[f];
        for (k = 0; k < 3; k++) { if (p->c[k] - p->h < lo[k]) lo[k] = p->c[k] - p->h; if (p->c[k] + p->h > hi[k]) hi[k] = p->c[k] + p->h; }
        if ((int)a->c->e[p->debut].m < m) m = a->c->e[p->debut].m;
    }
    for (k = 0; k < 3; k++) { float d = 0.5f * (hi[k] - lo[k]); n->c[k] = 0.5f * (lo[k] + hi[k]); s += d * d; }
    n->r = racine(s) * 1.0001f; n->m = (u8)m;
}

/* ---- les vraies : rangées en octree, 16 au plus par feuille, la plus brillante d'abord */
typedef struct { float p[3]; u8 m, c; } Vraie;
static void ranger_vraies(Atelier *a, Vraie *v, int n, const float c[3], float h) {
    int i, j, k;
    long br;
    if (n <= 0 || a->plein) return;
    br = branche_ouvrir(a);
    if (n <= (int)a->c->K) {
        Feuille *f = feuille_neuve(a, c, h);
        if (f) {
            for (i = 1; i < n; i++) { Vraie t = v[i]; for (j = i; j > 0 && v[j - 1].m > t.m; j--) v[j] = v[j - 1]; v[j] = t; }
            for (i = 0; i < n; i++) {
                float q[3];
                for (k = 0; k < 3; k++) q[k] = (v[i].p[k] - c[k]) / h;
                poser(a, f, q, (float)v[i].m * 0.125f - 14.0f, v[i].c);
            }
            a->b->vraies += n;
            feuille_finie(a, f);
        }
    } else {
        int debut = 0, o;
        for (o = 0; o < 8; o++) {                   /* huit parts, sur place */
            float q[3];
            int fin = debut;
            for (i = debut; i < n; i++)
                if (((v[i].p[0] > c[0]) | (v[i].p[1] > c[1]) << 1 | (v[i].p[2] > c[2]) << 2) == o) { Vraie t = v[i]; v[i] = v[fin]; v[fin++] = t; }
            for (k = 0; k < 3; k++) q[k] = c[k] + ((o >> k & 1) ? 0.5f : -0.5f) * h;
            ranger_vraies(a, v + debut, fin - debut, q, h * 0.5f);
            debut = fin;
        }
    }
    branche_fermer(a, br);
}
static int vraies(Atelier *a) {
    Vraie *v = (Vraie *)pf_alloc(sizeof(Vraie) * (unsigned long)(T.nv + 1));
    float o[3] = {0, 0, 0};
    int i;
    if (!v) return 2;
    for (i = 0; i < T.nv; i++) {                    /* longitude, latitude (16 bits), distance (log2), magnitude absolue, couleur */
        const u8 *p = T.vraies + 8 * i;
        float l = (float)l16(p) * (2.0f * M_PI_F / 65536.0f), b = ((float)l16(p + 2) * (1.0f / 65535.0f) - 0.5f) * M_PI_F;
        float d = l16(p + 4) ? m_exp2((float)l16(p + 4) * (1.0f / 3640.0f) - 3.0f) : 0.0f, cb = m_cos(b);       /* 0 : le Soleil */
        v[i].p[0] = d * cb * m_cos(l); v[i].p[1] = d * cb * m_sin(l); v[i].p[2] = d * m_sin(b);
        v[i].m = p[6]; v[i].c = p[7];
    }
    ranger_vraies(a, v, T.nv, o, 32768.0f);
    pf_free(v);
    return 0;
}
/* une étoile calculée ici ferait-elle double emploi avec une vraie ? */
static int deja_vraie(const float p[3], float M) {
    float d2 = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
    int i;
    if (M + 2.5f * m_log10(d2 + 1e-6f) - 5.0f <= MAG_VRAIES) return 1;
    for (i = 0; i < T.nb; i++) {                    /* bulles : x, y, z, rayon, magnitude absolue jusqu'à laquelle les vraies y sont toutes */
        const u8 *b = T.bulles + 20 * i;
        float x = p[0] - lf(b), y = p[1] - lf(b + 4), z = p[2] - lf(b + 8), r = lf(b + 12);
        if (x * x + y * y + z * z < r * r && M <= lf(b + 16)) return 1;
    }
    return 0;
}

/* ---- le champ : densités relatives au voisinage du Soleil (jeunes, vieilles, épaisses avec halo et bulbe) */
static void densites(const float p[3], float d[3]) {
    float x = p[0] - R0, y = p[1], z = p[2] + ZS, R = racine(x * x + y * y), az = m_abs(z), xb, yb, q;
    d[0] = R > 1500.0f && R < 14500.0f ? m_exp((R0 - R) * (1.0f / 3500.0f)) * sech2(z * 0.01f) * (0.35f + 1.9f * bras(x, y, R)) * 1.25f : 0.0f;
    d[1] = R < 15000.0f ? m_exp((R0 - R) * (1.0f / 2700.0f)) * sech2(z * (1.0f / 560.0f)) : 0.0f;
    d[2] = m_exp((R0 - R) * (1.0f / 2500.0f)) * en(az * (1.0f / 900.0f)) + 0.01f;
    xb = x * 0.891f - y * 0.454f; yb = x * 0.454f + y * 0.891f;               /* barre à 27 degrés */
    q = racine(xb * xb + yb * yb * 5.0f + z * z * 6.0f) * (1.0f / 700.0f);
    d[2] += 400.0f * en(q);
}
static void champ_feuille(Atelier *a, const float c[3], float h, u32 cle) {
    float d[3] = {0, 0, 0}, A = 0, vol = 8.0f * h * h * h, L = 0, Lc = 0;
    Hasard g;
    Feuille *f = feuille_neuve(a, c, h);
    int i, j, k, essais;
    if (!f) return;
    for (i = 0; i < 4; i++) {                       /* densité moyenne : 4 points en tétraèdre */
        float q[3], e[3];
        q[0] = c[0] + ((i & 1) ? 0.5f : -0.5f) * h; q[1] = c[1] + ((i & 2) ? 0.5f : -0.5f) * h; q[2] = c[2] + ((i == 1 || i == 2) ? 0.5f : -0.5f) * h;
        densites(q, e);
        for (j = 0; j < 3; j++) d[j] += 0.25f * e[j] * vol;
    }
    g.s = cle ^ a->graine;
    /* les plus brillantes tirées directement, dans l'ordre : temps d'arrivée dans la table cumulée (les autres ne sont pas faites) */
    for (i = 0, essais = 0; (int)f->n < (int)a->c->K && essais < 64; essais++) {
        float n0, n1 = 0, u, M, w[3], q[3], p[3];
        const u8 *co;
        A += attente(&g);
        for (; i < NBM; i++) { n1 = d[0] * T.cumul[0][i + 1] + d[1] * T.cumul[1][i + 1] + d[2] * T.cumul[2][i + 1]; if (n1 > A) break; }
        if (i >= NBM) break;
        n0 = d[0] * T.cumul[0][i] + d[1] * T.cumul[1][i] + d[2] * T.cumul[2][i];
        M = -8.0f + 0.5f * ((float)i + (A - n0) / (n1 - n0));
        for (k = 0; k < 3; k++) w[k] = d[k] * (T.cumul[k][i + 1] - T.cumul[k][i]);
        u = un(&g) * (n1 - n0);
        k = u < w[0] ? 0 : u < w[0] + w[1] ? 1 : 2;
        co = T.couleur[k] + 8 * i;
        for (k = 0; k < 3; k++) { q[k] = un(&g) * 2.0f - 1.0f; p[k] = c[k] + q[k] * h; }
        u = un(&g) * 8.0f; k = (int)u; j = co[k];
        if (k < 7) j += (int)((u - (float)k) * (float)(co[k + 1] - co[k]));
        if (deja_vraie(p, M)) continue;
        poser(a, f, q, M, j);
    }
    for (j = i; j < NBM; j++) {                     /* la lumière des autres : connue par la table */
        float n1 = d[0] * T.cumul[0][j + 1] + d[1] * T.cumul[1][j + 1] + d[2] * T.cumul[2][j + 1];
        float n0 = d[0] * T.cumul[0][j] + d[1] * T.cumul[1][j] + d[2] * T.cumul[2][j];
        float s = (n1 - (n0 > A ? n0 : A < n1 ? A : n1)) * T.flux[j];
        L += s; Lc += s * (float)T.couleur[1][8 * j + 4];
    }
    f->lrest = L; if (L > 0) f->crest = (u8)(Lc / L);
    a->b->champ += f->n;
    feuille_finie(a, f);
}
static void champ(Atelier *a, const float c[3], float h, float finesse, u32 cle, int part) {
    float d = racine(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (a->plein || m_abs(c[2]) - h > 2500.0f || d > 16000.0f + 2.0f * h) return;
    if (h > 12.0f && h > finesse * d) {
        long br = branche_ouvrir(a);
        int i, k;
        for (i = 0; i < 8; i++) {
            float q[3];
            for (k = 0; k < 3; k++) q[k] = c[k] + ((i >> k & 1) ? 0.5f : -0.5f) * h;
            champ(a, q, h * 0.5f, finesse, meler(cle * 8u + (u32)i + 1u), part && part < 64 ? part * 8 + i : 0);
            if (part >= 8 && part < 16 && a->avance && a->avance(5 + (part * 8 + i - 64) * 25 / 64)) a->plein = 2;    /* 64 parts */
        }
        branche_fermer(a, br);
    } else champ_feuille(a, c, h, cle);
}

/* ---- amas : masse (Msol), âge (log10 des années), rayon (la moitié des étoiles, vu en projection : Plummer) */
static void amas(Atelier *a, const float c[3], float masse, float age, float rayon, Hasard *g) {
    float mto = m_exp2((10.0f - age) * 1.3288f), base = 0.16f * masse, A, h = rayon * 5.0f;        /* tournant : (t / 10^10)^-0,4 */
    int parts = masse > 250.0f ? 8 : 1, o, k, i;
    long br, avant = (long)a->c->ne;
    if (mto > 60.0f) mto = 60.0f;
    A = base * m_pow(1.1f * mto, -1.35f);            /* les plus massives sont mortes */
    br = parts > 1 ? branche_ouvrir(a) : -1;
    for (o = 0; o < parts; o++) {
        Feuille *f = feuille_neuve(a, c, h);
        float t = A / (float)parts;
        if (!f) break;
        for (i = 0; i < 48 && (int)f->n < (int)a->c->K; i++) {
            /* nombre d'étoiles plus massives que m : 0,16 m^-1,35 par masse solaire (Kroupa) ; magnitude et couleur de la séquence */
            static const float mm[11] = {60, 20, 10, 5, 3, 2, 1.5f, 1, 0.8f, 0.6f, 0.35f}, MM[11] = {-6.5f, -4.8f, -2.9f, -1.0f, 0.1f, 1.4f, 2.6f, 4.7f, 6.0f, 8.0f, 10.6f};
            static const float BV[11] = {-0.31f, -0.29f, -0.24f, -0.16f, -0.03f, 0.09f, 0.34f, 0.64f, 0.87f, 1.2f, 1.5f};
            float m, M, bv, q[3], p[3], l = 0, r, u, s;
            t += attente(g);
            m = m_pow(t * (float)parts / base, -0.7407f);
            if (m < 0.35f) break;
            for (k = 0; k < 9 && m < mm[k + 1]; k++) ;
            u = (mm[k] - m) / (mm[k] - mm[k + 1]); if (u < 0) u = 0;
            M = MM[k] + u * (MM[k + 1] - MM[k]); bv = BV[k] + u * (BV[k + 1] - BV[k]);
            if (m > mto) { u = un(g); M -= 0.4f + u * (m > 5.0f ? 1.0f : 2.0f); bv = 1.0f + 0.6f * u; }        /* géante */
            for (k = 0; k < 3; k++) { q[k] = gauss(g); l += q[k] * q[k]; }
            do { u = un(g); r = rayon / racine(m_pow(u, -0.66667f) - 1.0f + 1e-4f); } while (r > h);
            s = r / (racine(l) + 1e-6f) / h;
            for (k = 0; k < 3; k++) { q[k] *= s; p[k] = c[k] + q[k] * h; }
            if (deja_vraie(p, M)) continue;
            k = (int)((bv + 0.4f) * (255.0f / 2.4f));
            /* la plus brillante d'abord : une géante peut passer devant */
            poser(a, f, q, M, k < 0 ? 0 : k > 255 ? 255 : k);
            { Etoile *e = &a->c->e[f->debut]; int j = f->n - 1; Etoile x = e[j]; for (; j > 0 && e[j - 1].m > x.m; j--) e[j] = e[j - 1]; e[j] = x; }
        }
        f->disp = rayon;
        feuille_finie(a, f);
    }
    branche_fermer(a, br);
    if ((long)a->c->ne > avant) { a->b->amas += (long)a->c->ne - avant; a->b->d_amas++; }
}
/* ------------------------------------------------------------------ nébuleuses (r33) : les vraies, puis une par pouponnière */
#define NEB_MAX 420
static void nebule(Ciel *c, const float o[3], float R, int modele, float eclat, Hasard *g) {
    Nebule *n = (Nebule *)c->neb + c->nneb;
    float q[4], l = 0, w, x, y, z;
    int k;
    if (c->nneb >= NEB_MAX) return;
    q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f;         /* une vraie : ses axes sont déjà ceux de la Galaxie */
    if (g) for (k = 0; k < 4; k++) q[k] = gauss(g);
    for (k = 0; k < 4; k++) l += q[k] * q[k];
    l = 1.0f / racine(l + 1e-6f); w = q[0] * l; x = q[1] * l; y = q[2] * l; z = q[3] * l;
    n->ax[0] = 1.0f - 2.0f * (y * y + z * z); n->ax[1] = 2.0f * (x * y - w * z); n->ax[2] = 2.0f * (x * z + w * y);
    n->ax[3] = 2.0f * (x * y + w * z); n->ax[4] = 1.0f - 2.0f * (x * x + z * z); n->ax[5] = 2.0f * (y * z - w * x);
    n->ax[6] = 2.0f * (x * z - w * y); n->ax[7] = 2.0f * (y * z + w * x); n->ax[8] = 1.0f - 2.0f * (x * x + y * y);
    for (k = 0; k < 3; k++) n->c[k] = o[k];
    n->R = R; n->modele = modele; n->eclat = eclat; c->nneb++;
}
static int nebules_vraies(Ciel *c) {
    u8 *t;
    int i;
    long k, n = 8L * NEB_TACHES;
    c->nneb = 0; c->nmod = T.nm; c->neb = (const Nebule *)pf_alloc(sizeof(Nebule) * NEB_MAX + (unsigned long)(n * T.nm));
    if (!c->neb) return 2;
    c->taches = t = (u8 *)(c->neb + NEB_MAX);
    for (i = 0; i < T.nm; i++) {
        const u8 *p = T.modeles + (16 + n) * i;
        float o[3];
        for (k = 0; k < 3; k++) o[k] = lf(p + 4 * k);
        nebule(c, o, lf(p + 12), i, 1.0f, 0);
        for (k = 0; k < n; k++) *t++ = p[16 + k];
    }
    return 0;
}
static u32 nebules_empreinte(const Ciel *c) {
    u32 e = 0;
    int i, j, k;
    for (i = 0; i < c->nneb; i++) {
        const float *f = c->neb[i].c;               /* c, R, ax, eclat se suivent */
        for (j = 0; j < 14; j++) {
            int v = (int)(f[j] * 256.0f);
            u8 x[4];
            for (k = 0; k < 4; k++) x[k] = (u8)((u32)v >> (24 - 8 * k));
            e = crc(e, x, 4);
        }
    }
    return crc(e, c->taches, 8L * NEB_TACHES * c->nmod);
}
/* 200 amas ouverts par kpc2 et 440 groupes en dispersion (Hunt et Reffert 2024, à moins de 600 pc) ; les jeunes naissent en groupes
   (pouponnières : 4 amas et une association d'étoiles bleues dans 40 pc) ; à moins de 200 pc du Soleil : seulement les vrais */
#define MAILLE 250.0f
static float amas_ici(float x, float y) {           /* densité relative au Soleil */
    float R = racine(x * x + y * y);
    return R < 2500.0f || R > 14500.0f ? 0.0f : m_exp((R0 - R) * (1.0f / 3500.0f));
}
static void tous_les_amas(Atelier *a, float rmax) {
    int n = (int)(rmax / MAILLE), i, j, k;
    for (j = -n; j <= n && !a->plein; j++) {
        long ligne = branche_ouvrir(a);
        for (i = -n; i <= n; i++) {
            Hasard g;
            float t = 0, c[3], u, dx = ((float)i + 0.5f) * MAILLE, dy = ((float)j + 0.5f) * MAILLE;
            long br;
            if (dx * dx + dy * dy > rmax * rmax) continue;
            br = branche_ouvrir(a);
            g.s = meler((u32)(i + 4096) * 7919u + (u32)(j + 4096) * 104729u) ^ a->graine ^ 0x5bd1e995u;
            for (;;) {                              /* amas d'âge moyen ou vieux : au hasard. 160 par kpc2 = 10 par maille ; 4 fois plus tirés, triés après */
                t += attente(&g); if (t > 40.0f) break;
                u = un(&g); c[0] = ((float)i + u) * MAILLE; u = un(&g); c[1] = ((float)j + u) * MAILLE; u = gauss(&g); c[2] = u * 75.0f - ZS;
                u = un(&g);
                {   float age = un(&g), ray = un(&g), ma = un(&g);
                    if (u * 4.0f > amas_ici(c[0] - R0, c[1]) || c[0] * c[0] + c[1] * c[1] + c[2] * c[2] < 40000.0f) continue;
                    amas(a, c, quantile(T.masse, ma), 7.3f + (quantile(T.age, 0.2f + 0.8f * age) - 7.3f), quantile(T.rayon, ray), &g);
                }
            }
            if (dx * dx + dy * dy < 640000.0f) for (t = 0; ; ) {               /* groupes en dispersion : discrets, utiles de près */
                t += attente(&g); if (t > 27.0f) break;
                u = un(&g); c[0] = ((float)i + u) * MAILLE; u = un(&g); c[1] = ((float)j + u) * MAILLE; u = gauss(&g); c[2] = u * 75.0f - ZS;
                {   float age = un(&g), ray = un(&g), ma = un(&g);
                    if (c[0] * c[0] + c[1] * c[1] + c[2] * c[2] < 40000.0f) continue;
                    amas(a, c, quantile(T.gr_masse, ma), quantile(T.age, age), quantile(T.gr_rayon, ray), &g);
                }
            }
            for (t = 0; ; ) {                       /* pouponnières : 10 par kpc2 en moyenne, surtout dans les bras */
                float o[3], x, y, R;
                t += attente(&g); if (t > 6.0f) break;
                u = un(&g); o[0] = ((float)i + u) * MAILLE; u = un(&g); o[1] = ((float)j + u) * MAILLE; u = gauss(&g); o[2] = u * 50.0f - ZS;
                x = o[0] - R0; y = o[1]; R = racine(x * x + y * y); u = un(&g);
                if (u * 9.6f > amas_ici(x, y) * (0.35f + 1.9f * bras(x, y, R)) * 1.25f || o[0] * o[0] + o[1] * o[1] + o[2] * o[2] < 40000.0f) continue;
                a->b->complexes++;
                {   /* sa nébuleuse : la forme d'une vraie, tournée au hasard ; un hasard à part, les étoiles n'en changent pas */
                    static const u8 formes[8] = {2, 3, 4, 5, 6, 7, 8, 9};
                    Hasard h;
                    float r, l;
                    h.s = meler(g.s ^ 0x9d2c5680u); u = un(&h); r = un(&h); l = un(&h);
                    nebule(a->c, o, 7.0f + 18.0f * r * r, formes[(int)(u * 8.0f)], 0.45f + 0.5f * l, &h);
                }
                u = un(&g); amas(a, o, 400.0f + 2600.0f * u * u, 6.6f + 0.4f * u, 28.0f, &g);          /* l'association */
                for (k = 0; k < 4; k++) {
                    float ma = un(&g), ray = un(&g);
                    u = gauss(&g); c[0] = o[0] + 24.0f * u; u = gauss(&g); c[1] = o[1] + 24.0f * u; u = gauss(&g); c[2] = o[2] + 18.0f * u;
                    u = un(&g); amas(a, c, quantile(T.masse, ma), 6.3f + 0.9f * u, quantile(T.rayon, ray) * 0.8f, &g);
                }
            }
            branche_fermer(a, br);
        }
        branche_fermer(a, ligne);
        if (a->avance && a->avance(30 + (j + n) * 10 / (2 * n + 1))) a->plein = 2;
    }
}

/* ------------------------------------------------------------------ la carte du ciel */
#define NT 128                                      /* tuile de bruit fractal : 128^3 octets, périodique, écart type 32 */
#define NS 22                                       /* coquilles, de 80 pc à 21 kpc */
static signed char *tuile;
static int faire_tuile(u32 graine) {
    short *t = (short *)pf_alloc(2L * NT * NT * NT);
    signed char *g = (signed char *)pf_alloc(65L * 65 * 65);
    int o, x, y, z, amp = 256;
    long i, n = (long)NT * NT * NT;
    double s = 0;
    if (!t || !g) { if (t) pf_free(t); if (g) pf_free(g); return 2; }
    for (i = 0; i < n; i++) t[i] = 0;
    for (o = 2; o <= 6; o++, amp = amp * 202 >> 8) {          /* 4 à 64 noeuds ; amplitude x 0,79 par octave (Kolmogorov) */
        int m = 1 << o, pas = NT / m;
        for (z = 0; z <= m; z++) for (y = 0; y <= m; y++) for (x = 0; x <= m; x++)
            g[(z * 65 + y) * 65 + x] = (signed char)((int)(meler((graine + (u32)o * 7919u) ^ (u32)(x % m + 131 * (y % m + 137 * (z % m)))) & 255) - 128);
        for (z = 0, i = 0; z < NT; z++) for (y = 0; y < NT; y++) {
            int Y = y / pas, Z = z / pas, fy = (y % pas) * 256 / pas, fz = (z % pas) * 256 / pas, X, e0, e1;
            const signed char *p = g + (Z * 65 + Y) * 65;
            fy = fy * fy * (768 - 2 * fy) >> 16; fz = fz * fz * (768 - 2 * fz) >> 16;
            #define NOEUD(X) (((p[X] * (256 - fy) + p[(X) + 65] * fy) * (256 - fz) + (p[(X) + 4225] * (256 - fy) + p[(X) + 4290] * fy) * fz) / 256)
            for (X = 0, e1 = NOEUD(0); X < m; X++) {
                e0 = e1; e1 = NOEUD(X + 1);
                for (x = 0; x < pas; x++, i++) {
                    int fx = x * 256 / pas;
                    fx = fx * fx * (768 - 2 * fx) >> 16;
                    t[i] = (short)(t[i] + ((e0 * (256 - fx) + e1 * fx) / 65536 * amp) / 256);
                }
            }
        }
    }
    for (i = 0; i < n; i++) s += (double)t[i] * (double)t[i];  /* entiers exacts */
    {   float k = 32.0f / racine((float)(s / (double)n));
        for (i = 0; i < n; i++) { int v = (int)((float)t[i] * k); tuile[i] = (signed char)(v > 127 ? 127 : v < -127 ? -127 : v); } }
    pf_free(t); pf_free(g);
    return 0;
}
static int bruit(int X, int Y, int Z) {             /* position en 1/256 de case ; trilinéaire ; 32 x 64 = un écart type */
    int fx = X & 255, fy = Y & 255, fz = Z & 255, a, b, x0 = (X >> 8) & (NT - 1), x1 = ((X >> 8) + 1) & (NT - 1);
    long y0 = ((Y >> 8) & (NT - 1)) * (long)NT, y1 = (((Y >> 8) + 1) & (NT - 1)) * (long)NT;
    const signed char *p = tuile + ((Z >> 8) & (NT - 1)) * (long)(NT * NT), *q = tuile + (((Z >> 8) + 1) & (NT - 1)) * (long)(NT * NT);
    a = ((p[y0 + x0] * (256 - fx) + p[y0 + x1] * fx) * (256 - fy) + (p[y1 + x0] * (256 - fx) + p[y1 + x1] * fx) * fy) / 1024;
    b = ((q[y0 + x0] * (256 - fx) + q[y0 + x1] * fx) * (256 - fy) + (q[y1 + x0] * (256 - fx) + q[y1 + x1] * fx) * fy) / 1024;
    return (a * (256 - fz) + b * fz) / 256;
}
typedef struct { float jm, jj, jb, k; } Lisse;       /* lumière du disque, des jeunes, du bulbe ; poussière : sans le bruit */
static int carte(Ciel *c, int W, int H, u32 graine, int guidee, int (*avance)(int)) {
    static float expn[1025];                        /* 2^(1,4427 n) : log-normale, n de -4 à 4 par 1/128 */
    static const float kc[3] = {0.7f, 1.0f, 1.2f};  /* extinction rouge, verte, bleue */
    float s[NS], ds[NS], cv[NS][3], *cosl, *sinl;
    Lisse *g[NS];
    u8 *sortie = (u8 *)c->carte;
    int u, v, k, i, m = W / 8 + 1, arret = 0;
    long rang = 0;
    tuile = (signed char *)pf_alloc((long)NT * NT * NT);
    cosl = (float *)pf_alloc(sizeof(float) * (unsigned long)(2 * W + 16)); sinl = cosl + W + 1;
    g[0] = (Lisse *)pf_alloc(sizeof(Lisse) * (unsigned long)(NS * m));
    if (!tuile || !cosl || !g[0] || faire_tuile(graine)) { if (tuile) pf_free(tuile); if (cosl) pf_free(cosl); if (g[0]) pf_free(g[0]); return 2; }
    for (k = 1; k < NS; k++) g[k] = g[0] + k * m;
    for (i = 0; i <= 1024; i++) expn[i] = m_exp2(((float)i - 512.0f) * (1.4427f / 128.0f));
    {   float a = 80.0f, q = m_exp2(m_log2(21000.0f / 80.0f) / (float)(NS - 1));
        for (k = 0; k < NS; k++, a *= q) {
            float w = a / (a + 1800.0f);
            s[k] = a; ds[k] = a * (q - 1.0f / q) * 0.0005f;                    /* kpc */
            cv[k][0] = 0.60f + 1.55f * w; cv[k][1] = 1.0f; cv[k][2] = 0.95f * (1.08f - 0.42f * w);         /* au loin, il reste surtout des géantes rouges */
        }
        ds[0] += 0.06f; }
    for (u = 0; u <= W; u++) { float l = M_PI_F * (1.0f - 2.0f * ((float)u + 0.5f) / (float)W); cosl[u] = m_cos(l); sinl[u] = m_sin(l); }
    for (v = 0; v < H && !arret; v++) {
        float b = M_PI_F * (0.5f - ((float)v + 0.5f) / (float)H), cb = m_cos(b), sb = m_sin(b);
        int fin = NS, poussiere = 0;
        for (k = 0; k < NS; k++) {                  /* ce qui varie lentement : une colonne sur huit */
            float z = s[k] * sb + ZS, az = m_abs(z), hz1, hz2, hz3, hk;
            if (az > 4000.0f && s[k] > 4000.0f) { fin = k; break; }
            hz1 = 0.25f * sech2(z * (1.0f / 500.0f)); hz2 = 0.30f * sech2(z * 0.01f); hz3 = 0.0035f * en(az * (1.0f / 900.0f));
            hk = az < 1300.0f ? 5.0f * sech2(z * (1.0f / 165.0f)) : 0.0f;
            if (hk > 0.0005f) poussiere = k + 1;
            for (i = 0; i < m; i++) {
                int uu = i * 8 < W ? i * 8 : W;
                float x = s[k] * cb * cosl[uu] - R0, y = s[k] * cb * sinl[uu], R = racine(x * x + y * y), br = R > 500.0f ? bras(x, y, R) : 0.0f, xb, yb, w;
                Lisse *o = &g[k][i];
                w = s[k] * s[k]; w = w / (w + 1873000.0f) * ds[k];              /* les étoiles proches sont dessinées une à une */
                o->jm = (hz1 * en(R * (1.0f / 2700.0f)) * (R > 12000.0f ? en((R - 12000.0f) * (1.0f / 900.0f)) : 1.0f) + hz3 * en(R * (1.0f / 3000.0f))) * w;
                o->jj = hz2 * en(R * (1.0f / 3500.0f)) * (0.35f + 1.9f * br) * (R < 3000.0f ? R * R * (1.0f / 9.0e6f) : R > 12500.0f ? en((R - 12500.0f) * (1.0f / 900.0f)) : 1.0f) * w;
                xb = x * 0.891f - y * 0.454f; yb = x * 0.454f + y * 0.891f;
                o->jb = 0.874f * en(racine(xb * xb + yb * yb * 5.0f + z * z * 6.31f) * (1.0f / 664.0f)) * ds[k];
                o->k = hk * en(R * (1.0f / 7000.0f)) * (0.45f + 0.9f * br) * (R < 3000.0f ? 0.35f + 0.65f * R * (1.0f / 3000.0f) : 1.0f) * ds[k];
            }
        }
        for (u = 0; u < W; u++) {
            float I[3] = {0, 0, 0}, tau = 0, f = (float)(u & 7) * 0.125f;
            int j = u >> 3;
            for (k = 0; k < fin; k++) {
                const Lisse *p = &g[k][j];
                float jm = p[0].jm + f * (p[1].jm - p[0].jm), jj = p[0].jj + f * (p[1].jj - p[0].jj), jb = p[0].jb + f * (p[1].jb - p[0].jb), dt = 0, e;
                if (k < poussiere) {
                    float kk = p[0].k + f * (p[1].k - p[0].k), x, y, z;
                    int n1, n2, n3, n;
                    x = s[k] * cb * cosl[u] - R0; y = s[k] * cb * sinl[u]; z = s[k] * sb + ZS;
                    /* deux lectures de la tuile : nuages de 1 500 pc à 23 pc, puis de 205 pc à 3 pc */
                    n1 = bruit((int)(x * 21.845f) + 1048576, (int)(y * 21.845f) + 1052672, (int)(z * 32.768f) + 1049600);
                    n2 = bruit((int)(y * 159.45f) + 8388608, (int)(x * 159.45f) + 8389120, (int)(z * 191.34f) + 8390656);
                    n3 = 2048 - (n2 < 0 ? -n2 : n2) * 5 / 4;                       /* filaments ; 2 048 = un écart type */
                    n = (n1 * 346 + (n2 + n3) * 160) / 4096 - 217;                 /* 1,35 n1 + 1,25 (n2 + n3) / 2 - 1,69, en 1/128 */
                    dt = kk * expn[n < -512 ? 0 : n > 384 ? 896 : n + 512];
                    tau += 0.5f * dt;
                    jj *= expn[(n1 * 35 / 1024 + 477) & 1023];                     /* les jeunes sont près des nuages */
                }
                for (i = 0; i < 3; i++) {
                    e = en(tau * kc[i]);
                    I[i] += (jm * cv[k][i] + jj * (i == 0 ? 0.90f : i == 1 ? 1.0f : 1.06f) + jb * (i == 0 ? 1.7f : i == 1 ? 1.0f : 0.68f)) * e;
                }
                tau += 0.5f * dt;
            }
            if (guidee) {                           /* nos vrais grands nuages : rapport réel / calculé, 24 pas par octave, bilinéaire */
                float x = ((float)u + 0.5f) * (float)T.gw / (float)W - 0.5f, y = ((float)v + 0.5f) * (float)T.gh / (float)H - 0.5f, a, q;
                int x0 = (int)(x + 1.0f) - 1, y0 = (int)(y + 1.0f) - 1, x1 = (x0 + 1) % T.gw, y1 = y0 + 1 < T.gh ? y0 + 1 : T.gh - 1;
                const u8 *p, *r;
                x -= (float)x0; y -= (float)y0; if (x0 < 0) x0 = T.gw - 1; if (y0 < 0) y0 = 0;
                p = T.guide + (long)y0 * T.gw; r = T.guide + (long)y1 * T.gw;
                a = (float)p[x0] + x * (float)(p[x1] - p[x0]); q = (float)r[x0] + x * (float)(r[x1] - r[x0]);
                a = (a + y * (q - a) - 128.0f) * (1.0f / 24.0f); q = m_exp2(a);
                I[0] *= q * (1.0f - 0.0555f * a); I[1] *= q; I[2] *= q * (1.0f + 0.0277f * a);           /* les nuages rougissent un peu */
            }
            for (i = 0; i < 3; i++) { float x = I[i] > 1.0f ? 1.0f : I[i]; sortie[rang++] = (u8)(int)(racine(racine(x)) * 255.0f + 0.5f); }
        }
        if (avance && (v & 7) == 0) arret = avance(40 + v * 60 / H);
    }
    pf_free(tuile); pf_free(cosl); pf_free(g[0]);
    return arret ? 3 : 0;
}

/* ------------------------------------------------------------------ tout */
u32 monde_attendu(int petit, int quoi) { return T.attendu[quoi == 2 ? 4 + (petit != 0) : (petit ? 2 : 0) + quoi]; }
void monde_detruire(Ciel *c) {
    if (c->f) pf_free(c->f);
    if (c->e) pf_free(c->e);
    if (c->b) pf_free(c->b);
    if (c->carte) pf_free((void *)c->carte);
    if (c->neb) pf_free((void *)c->neb);
    c->neb = 0; c->nneb = 0; c->f = 0; c->e = 0; c->b = 0; c->carte = 0; c->nf = c->ne = c->nb = 0; c->monde = 0;
}
int monde_creer(Ciel *c, const u8 *mesures, long taille, int petit, int (*avance)(int), MondeBilan *b) {
    Atelier a;
    float o[3] = {0, 0, 0};
    double t0 = pf_secondes();
    u32 i;
    int k, e;
    c->f = 0; c->e = 0; c->b = 0; c->carte = 0; c->neb = 0; c->nneb = 0; c->bloc = 0; c->nf = c->ne = c->nb = 0; c->K = 16; c->monde = 1;
    c->cw = petit ? 256 : 1024; c->ch = c->cw / 2;
    for (i = 0; i < 256; i++) { u32 x = i; for (k = 0; k < 8; k++) x = x & 1 ? (x >> 1) ^ 0xEDB88320u : x >> 1; crc_table[i] = x; }
    for (k = 0; k < 4096; k++) expneg[k] = m_exp(-((float)k + 0.5f) * (1.0f / 256.0f));
    b->vraies = b->champ = b->amas = b->d_amas = b->complexes = 0; b->e_etoiles = b->e_carte = 0; b->t_etoiles = b->t_carte = 0.0;
    if (lire(c, mesures, taille)) return 1;
    a.c = c; a.mf = petit ? 12000 : 90000; a.me = a.mf * 16; a.mn = a.mf / 2; a.graine = 2027; a.plein = 0; a.b = b; a.avance = avance; a.dit = 0;
    c->f = (Feuille *)pf_alloc(sizeof(Feuille) * (unsigned long)a.mf); c->e = (Etoile *)pf_alloc(sizeof(Etoile) * (unsigned long)a.me);
    c->b = (Branche *)pf_alloc(sizeof(Branche) * (unsigned long)a.mn); c->carte = (const u8 *)pf_alloc((unsigned long)c->cw * (unsigned long)c->ch * 3);
    b->octets = (long)sizeof(Feuille) * a.mf + (long)sizeof(Etoile) * a.me + (long)sizeof(Branche) * a.mn + (long)c->cw * c->ch * 3 + (long)sizeof(Nebule) * NEB_MAX + 8L * NEB_TACHES * T.nm;
    if (!c->f || !c->e || !c->b || !c->carte || nebules_vraies(c) || vraies(&a)) { monde_detruire(c); return 2; }
    champ(&a, o, 16384.0f, petit ? 0.2f : 0.08f, a.graine, 1);
    tous_les_amas(&a, petit ? 500.0f : 3000.0f);
    if (a.plein == 2) { monde_detruire(c); return 3; }
    for (i = 0; i < c->ne; i++) {                   /* empreinte : la même quel que soit l'ordre des octets du processeur */
        u8 x[8];
        for (k = 0; k < 3; k++) { x[2 * k] = (u8)((u16)c->e[i].q[k] >> 8); x[2 * k + 1] = (u8)c->e[i].q[k]; }
        x[6] = c->e[i].m; x[7] = c->e[i].c;
        b->e_etoiles = crc(b->e_etoiles, x, 8);
    }
    b->nebules = c->nneb; b->e_nebules = nebules_empreinte(c);
    b->t_etoiles = pf_secondes() - t0; t0 = pf_secondes();
    e = carte(c, c->cw, c->ch, 1, T.gw > 0, avance);
    if (e) { monde_detruire(c); return e; }
    b->e_carte = crc(0, c->carte, (long)c->cw * c->ch * 3);
    b->t_carte = pf_secondes() - t0;
    return 0;
}
