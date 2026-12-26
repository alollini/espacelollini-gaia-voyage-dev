/* Monde calculé, prototype du 26 déc. 2026 (docs/manual.txt § 12) : les etoiles du monde calcule, directement au format du noyau (Feuille, Etoile) : pour chaque feuille, les K plus
   brillantes sont tirees DIRECTEMENT (temps d'arrivee d'un processus de Poisson dans la table cumulee), sans fabriquer les autres */
#include "noyau.h"
#include "maths.h"
#include <stdlib.h>
/* la meme racine partout (m_sqrt prend l'instruction du processeur sur x86) : estimation puis 3 pas de Newton */
static float w_sqrt(float x) { union { float f; u32 u; } v; float y; if (x <= 0.f) return 0.f; v.f = x; v.u = 0x5f3759dfu - (v.u >> 1); y = v.f;
    y = y * (1.5f - .5f * x * y * y); y = y * (1.5f - .5f * x * y * y); y = y * (1.5f - .5f * x * y * y); return x * y; }
#define m_sqrt w_sqrt
#include <string.h>
#include "pop.h"
typedef struct { u32 s; } Hasard;
static u32 mel(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static u32 tirer(Hasard *h) { h->s += 0x9e3779b9u; return mel(h->s); }
static float un(Hasard *h) { return ((tirer(h) >> 8) + .5f) * (1.f / 16777216.f); }
static float graine_expo(Hasard *h) { return -m_log2(un(h)) * 0.69314718f; }
static float gauss(Hasard *h) { float s = 0; int i; for (i = 0; i < 6; i++) s += un(h); return (s - 3.f) * 1.4142f; }
#define R0 8200.f
static float sech2(float t) { float a = m_exp(-m_abs(t)), b; b = 1.f + a * a; return 4.f * a * a / (b * b); }
static float bras(float x, float y, float R) {
    float a = m_atan2(y, x) - m_log2(R * (1.f / R0)) * 0.6931f / 0.2217f, c = .5f + .5f * m_cos(4.f * a + 2.2f); return c * c; }
/* densites relatives au voisinage du Soleil : jeune, vieille, epaisse */
static void densites(const float p[3], float d[3]) {
    float x = p[0] - R0, y = p[1], z = p[2] + 17.f, R = m_sqrt(x * x + y * y), az = m_abs(z), q;
    d[0] = R > 1500.f && R < 14500.f ? m_exp(-(R - R0) / 3500.f) * sech2(z / 100.f) * (.35f + 1.9f * bras(x, y, R)) / .8f : 0.f;
    d[1] = R < 15000.f ? m_exp(-(R - R0) / 2700.f) * sech2(z / 560.f) : 0.f;
    if (d[1] > 12.f) d[1] = 12.f;
    d[2] = m_exp(-(R - R0) / 2500.f) * m_exp(-az / 900.f) + .01f; if (d[2] > 12.f) d[2] = 12.f;
    { float xb = x * .891f - y * .454f, yb = x * .454f + y * .891f; q = m_sqrt(xb * xb + yb * yb * 5.f + z * z * 6.f) / 700.f; if (q < 9.f) d[2] += 400.f * m_exp(-q); }
}
typedef struct { Feuille *f; Etoile *e; u32 nf, ne, mf, me; int K; u32 graine; long amas; } Monde;
static float flux[NBM];
static void feuille(Monde *w, const float c[3], float h, const float d[3], float vol, Hasard *g, float rayon, float mto) {
    /* rayon > 0 : amas (profil de Plummer) ; mto : magnitude absolue du tournant (age) : rien de bleu au-dessus */
    Feuille *f; float T = 0, tot = 0, cum = 0, L = 0, Lc = 0, bary[3] = {0, 0, 0}; int k, i = 0, n = 0, j;
    if (w->nf >= w->mf || w->ne + (u32)w->K > w->me) return;
    f = &w->f[w->nf]; f->debut = w->ne;
    for (k = 0; k < w->K; k++) {
        float a0, a1 = 0, t, M, pj, u, q[3]; const u8 (*cc)[8]; int ic; Etoile *e;
        T += graine_expo(g);
        for (; i < NBM; i++) { a1 = (d[0] * cum_jeune[i + 1] + d[1] * cum_vieille[i + 1] + d[2] * cum_epaisse[i + 1]) * vol; if (a1 > T) break; }
        if (i >= NBM) break;
        a0 = (d[0] * cum_jeune[i] + d[1] * cum_vieille[i] + d[2] * cum_epaisse[i]) * vol;
        t = (T - a0) / (a1 - a0); M = -8.f + .5f * (i + t);
        pj = d[0] * (cum_jeune[i + 1] - cum_jeune[i]) * vol / (a1 - a0); u = un(g);
        cc = u < pj ? cj : u < pj + d[1] * (cum_vieille[i + 1] - cum_vieille[i]) * vol / (a1 - a0) ? cv : ce;
        if (cc == cj && M < mto) continue;
        if (rayon > 0) { float r, l, s; do { u = un(g); r = rayon / m_sqrt(m_pow(u, -.66667f) - 1.f + 1e-4f); } while (r > h);
            for (j = 0, l = 0; j < 3; j++) { q[j] = gauss(g); l += q[j] * q[j]; } s = r / (m_sqrt(l) + 1e-6f) / h; for (j = 0; j < 3; j++) q[j] *= s; }
        else for (j = 0; j < 3; j++) q[j] = un(g) * 2.f - 1.f;
        { float v = un(g) * 8.f; ic = (int)v; j = cc[i][ic]; if (ic < 7) j += (int)((v - ic) * (cc[i][ic + 1] - j)); }
        e = &w->e[w->ne + n];
        e->q[0] = (s16)(q[0] * 32767.f); e->q[1] = (s16)(q[1] * 32767.f); e->q[2] = (s16)(q[2] * 32767.f);
        e->m = (u8)((M + 14.f) * 8.f + .5f); e->c = (u8)j; n++;
        bary[0] += q[0]; bary[1] += q[1]; bary[2] += q[2];
    }
    if (n < 1) return;
    for (j = i; j < NBM; j++) {          /* la lumiere des autres */
        float s, dn; cum = (d[0] * cum_jeune[j + 1] + d[1] * cum_vieille[j + 1] + d[2] * cum_epaisse[j + 1]) * vol;
        dn = cum - (d[0] * cum_jeune[j] + d[1] * cum_vieille[j] + d[2] * cum_epaisse[j]) * vol; if (j == i && cum > T) dn = cum - T;
        s = dn * flux[j]; L += s; Lc += s * cv[j][4]; tot += dn; }
    for (j = 0; j < 3; j++) { f->c[j] = c[j]; f->ce[j] = c[j] + bary[j] / n * h; }
    f->h = h; f->disp = rayon > 0 ? rayon : h; f->n = (u16)n; f->drap = 0; f->lrest = L; f->crest = (u8)(L > 0 ? Lc / L : 130);
    w->ne += (u32)n; w->nf++;
}
static void cube(Monde *w, const float c[3], float h, float finesse, u32 cle) {
    float d[3], dm[3] = {0, 0, 0}, dist; int i, j;
    dist = m_sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (m_abs(c[2]) - h > 2500.f || dist > 16000.f + h * 2.f) return;
    if (h > 12.f && (h > finesse * dist)) {
        for (i = 0; i < 8; i++) { float q[3]; for (j = 0; j < 3; j++) q[j] = c[j] + ((i >> j & 1) ? .5f : -.5f) * h; cube(w, q, h * .5f, finesse, mel(cle * 8u + (u32)i + 1u)); }
        return;
    }
    for (i = 0; i < 4; i++) { float q[3]; q[0] = c[0] + (i & 1 ? .5f : -.5f) * h; q[1] = c[1] + (i & 2 ? .5f : -.5f) * h; q[2] = c[2] + (i == 1 || i == 2 ? .5f : -.5f) * h;
        densites(q, d); for (j = 0; j < 3; j++) dm[j] += d[j] * .25f; }
    { Hasard g; g.s = cle ^ w->graine; feuille(w, c, h, dm, 8.f * h * h * h, &g, 0.f, -99.f); }
}
static void amas(Monde *w, float rmax) {         /* 120 amas par kpc2 pres du Soleil (Piskunov 2006), masse en m^-2, age, tournant */
    float pas = 250.f; int i, j, n = (int)(rmax / pas), k;
    for (j = -n; j <= n; j++) for (i = -n; i <= n; i++) {
        Hasard g; float T = 0; g.s = mel((u32)(i * 7919 + j * 104729)) ^ w->graine ^ 0x5bd1e995u;
        for (;;) {
            float c[3], N, rh, age, mto, d[3], x, y, R; 
            T += graine_expo(&g); if (T > 7.5f * 2.f) break;
            c[0] = (i + un(&g)) * pas; c[1] = (j + un(&g)) * pas; x = c[0] - R0; y = c[1]; R = m_sqrt(x * x + y * y);
            if (un(&g) > .5f * (.35f + 1.9f * bras(x, y, R)) / .8f * m_exp(-(R - R0) / 3500.f)) continue;
            age = 6.6f + 2.6f * un(&g); c[2] = gauss(&g) * (age < 8.f ? 45.f : 85.f) - 17.f;            /* log10 des annees */
            N = 40.f / (un(&g) + .008f); rh = 1.6f * m_exp2(gauss(&g) * .8f) * (age < 7.3f ? 2.2f : 1.f);
            mto = age < 6.8f ? -6.f : (age - 6.8f) * 3.2f - 5.5f;
            /* une feuille par octant : jusqu'a 8 K etoiles ; densites : jeune forte, vieille pour les masses faibles */
            for (k = 0; k < 8; k++) { float q[3]; int a; for (a = 0; a < 3; a++) q[a] = c[a] + ((k >> a & 1) ? .35f : -.35f) * rh;
                d[0] = 25.f * m_exp2(-(age - 7.f) * 1.6f); d[1] = .8f; d[2] = 0.f; feuille(w, q, rh * 5.f, d, N * 14.f, &g, rh, mto); }
            w->amas++;
        }
    }
}
int monde_etoiles(Ciel *c, int K, float finesse, u32 graine, long mf, long me) {
    Monde w; float o[3] = {0, 0, 0}; int i;
    memset(&w, 0, sizeof w); w.K = K; w.graine = graine; w.mf = (u32)mf; w.me = (u32)me;
    w.f = malloc(sizeof(Feuille) * mf); w.e = malloc(sizeof(Etoile) * me);
    for (i = 0; i < NBM; i++) flux[i] = m_pow(10.f, -.4f * (-8.f + .5f * (i + .5f)));
    amas(&w, 3000.f); cube(&w, o, 16384.f, finesse, graine);
    c->f = w.f; c->e = w.e; c->nf = w.nf; c->ne = w.ne; c->K = (u32)K;
    return (int)w.amas;
}
