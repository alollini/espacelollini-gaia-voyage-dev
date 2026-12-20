/* La Théière (ORCHESTRE 004 § 6) — la forme et sa mise en image, sans rien du Mac : partagé par l'application
   Mac OS 9 (mac9/theiere.c) et par l'essai sous Linux (Outils/essai_theiere.c).
   Une théière faite ici (pas celle de Newell, aucune donnée d'autrui) : un corps et un couvercle tournés autour de
   l'axe vertical, un bec et une anse en tubes. 555 sommets, 960 triangles. Le calcul (rotation, perspective,
   éclairage) est fait par le processeur : RAVE ne reçoit que des triangles déjà placés dans l'image. */
#ifndef THEIERE_FORME_H
#define THEIERE_FORME_H
#include "maths.h"                   /* m_sin, m_cos, m_sqrt : les mêmes sur Mac OS 9 (pas de libm) et ailleurs */

#define TH_MAX_S 600
#define TH_MAX_T 1000
typedef struct { float p[3], n[3], u, v; } ThSommet;
typedef struct { float x, y, z, invW, r, g, b, u, v; } ThVu;     /* un sommet dans l'image */
static ThSommet th_s[TH_MAX_S];
static unsigned short th_t[TH_MAX_T][3];
static int th_ns = 0, th_nt = 0;

static void th_grille(int base, int rangs, int colonnes) {      /* triangles d'une grille de rangs × colonnes sommets */
    int i, j;
    for (i = 0; i + 1 < rangs; i++)
        for (j = 0; j + 1 < colonnes; j++) {
            int a = base + i * colonnes + j, b = a + 1, c = a + colonnes, d = c + 1;
            if (th_nt + 2 > TH_MAX_T) return;
            th_t[th_nt][0] = (unsigned short)a; th_t[th_nt][1] = (unsigned short)c; th_t[th_nt][2] = (unsigned short)b; th_nt++;
            th_t[th_nt][0] = (unsigned short)b; th_t[th_nt][1] = (unsigned short)c; th_t[th_nt][2] = (unsigned short)d; th_nt++;
        }
}

/* un tube le long d'une courbe de Bézier du plan x, y (4 points), de rayon r0 à r1 */
static void th_tube(const float b[4][2], float r0, float r1, int pas, float u0) {
    int i, j, base = th_ns, cotes = 8;
    for (i = 0; i <= pas; i++) {
        float t = (float)i / (float)pas, s = 1.0f - t, c[2], d[2], l, r = r0 + (r1 - r0) * t;
        int k;
        for (k = 0; k < 2; k++) {
            c[k] = s * s * s * b[0][k] + 3 * s * s * t * b[1][k] + 3 * s * t * t * b[2][k] + t * t * t * b[3][k];
            d[k] = 3 * s * s * (b[1][k] - b[0][k]) + 6 * s * t * (b[2][k] - b[1][k]) + 3 * t * t * (b[3][k] - b[2][k]);
        }
        l = m_sqrt(d[0] * d[0] + d[1] * d[1]); if (l < 1e-6f) l = 1.0f;
        for (j = 0; j <= cotes && th_ns < TH_MAX_S; j++) {
            float a = 6.2831853f * (float)j / (float)cotes, ca = m_cos(a), sa = m_sin(a);
            ThSommet *v = &th_s[th_ns++];
            v->n[0] = -d[1] / l * ca; v->n[1] = d[0] / l * ca; v->n[2] = sa;       /* normale du plan, puis l'axe z */
            v->p[0] = c[0] + r * v->n[0]; v->p[1] = c[1] + r * v->n[1]; v->p[2] = r * v->n[2];
            v->u = u0 + 0.25f * (float)j / (float)cotes; v->v = t;
        }
    }
    th_grille(base, pas + 1, cotes + 1);
}

static void th_construire(void) {
    /* le profil (rayon, hauteur) : le fond, le corps, le bord, le couvercle et son bouton */
    static const float prof[15][2] = {{0.0f, 0.0f}, {0.70f, 0.0f}, {0.92f, 0.12f}, {1.0f, 0.38f}, {0.93f, 0.62f},
        {0.75f, 0.82f}, {0.62f, 0.92f}, {0.66f, 0.96f}, {0.45f, 1.06f}, {0.18f, 1.12f}, {0.07f, 1.16f},
        {0.13f, 1.25f}, {0.08f, 1.32f}, {0.03f, 1.34f}, {0.0f, 1.34f}};
    static const float bec[4][2] = {{0.85f, 0.30f}, {1.40f, 0.30f}, {1.30f, 0.80f}, {1.62f, 0.98f}};
    static const float anse[4][2] = {{-0.78f, 0.80f}, {-1.60f, 0.98f}, {-1.60f, 0.18f}, {-0.90f, 0.26f}};
    int i, j, tours = 24;
    th_ns = th_nt = 0;
    for (i = 0; i < 15; i++) {
        /* la normale : perpendiculaire au profil (moyenne des deux segments voisins) */
        int a = i > 0 ? i - 1 : 0, b = i < 14 ? i + 1 : 14;
        float dr = prof[b][0] - prof[a][0], dy = prof[b][1] - prof[a][1], l = m_sqrt(dr * dr + dy * dy);
        float nr = dy / l, ny = -dr / l;
        for (j = 0; j <= tours; j++) {
            float an = 6.2831853f * (float)j / (float)tours, ca = m_cos(an), sa = m_sin(an);
            ThSommet *v = &th_s[th_ns++];
            v->p[0] = prof[i][0] * ca; v->p[1] = prof[i][1]; v->p[2] = prof[i][0] * sa;
            v->n[0] = nr * ca; v->n[1] = ny; v->n[2] = nr * sa;
            v->u = 3.0f * (float)j / (float)tours; v->v = 2.0f * (float)i / 14.0f;
        }
    }
    th_grille(0, 15, tours + 1);
    th_tube(bec, 0.17f, 0.07f, 8, 0.0f);
    th_tube(anse, 0.065f, 0.065f, 10, 0.5f);
}

/* la théière vue sous l'angle donné (radians), dans une image de W × H : th_ns sommets dans « vu » */
static void th_voir(float angle, int W, int H, ThVu *vu) {
    float ca = m_cos(angle), sa = m_sin(angle), ci = m_cos(0.42f), si = m_sin(0.42f);
    float f = 1.55f * (float)(W < H ? W : H), dist = 4.6f;
    static const float lum[3] = {-0.43f, 0.64f, -0.64f};         /* d'en haut à gauche, du côté de l'œil */
    int i;
    for (i = 0; i < th_ns; i++) {
        const ThSommet *s = &th_s[i];
        float x = s->p[0], y = s->p[1] - 0.62f, z = s->p[2], x1, z1, y2, z2, nx, ny, nz, nx1, nz1, ny2, nz2, d;
        x1 = x * ca + z * sa; z1 = -x * sa + z * ca;             /* tour sur l'axe vertical */
        y2 = y * ci + z1 * si; z2 = -y * si + z1 * ci;           /* puis penchée vers l'œil (vue d'un peu au-dessus) */
        nx = s->n[0]; ny = s->n[1]; nz = s->n[2];
        nx1 = nx * ca + nz * sa; nz1 = -nx * sa + nz * ca;
        ny2 = ny * ci + nz1 * si; nz2 = -ny * si + nz1 * ci;
        z2 += dist;
        vu[i].invW = 1.0f / z2;
        vu[i].x = 0.5f * (float)W + f * x1 / z2;
        vu[i].y = 0.5f * (float)H - f * y2 / z2;
        vu[i].z = (z2 - 2.5f) / 4.5f;                            /* 0 (près) à 1 (loin) */
        d = nx1 * lum[0] + ny2 * lum[1] + nz2 * lum[2];
        if (d < 0.0f) d = -0.35f * d;                            /* (les faces du dedans : un peu de lumière) */
        d = 0.22f + 0.78f * d;
        vu[i].r = 0.96f * d; vu[i].g = 0.86f * d; vu[i].b = 0.62f * d;
        vu[i].u = s->u; vu[i].v = s->v;
    }
}
#endif
