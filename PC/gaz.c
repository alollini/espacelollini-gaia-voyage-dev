/* GaiaVoyage (Windows, Linux) — le gaz des nébuleuses (r34 ; même calcul : Sources/Gaz.swift ; né dans Gaia pour Mac OS 9 :
   Portable/mac9/visuel3d.inc). Donnees/nebules.bin (Outils/monde/nebules.py) : par nébuleuse, 640 taches placées dans l'espace, rangées de
   la plus lumineuse à la moins lumineuse. Chaque tache est un carré face à la caméra avec une texture de volutes ; du fond
   vers l'avant, elle ajoute sa lumière et voile ce qui est derrière. Le processeur place et trie (0,1 ms), le GPU ne fait
   que 640 petits carrés, au lieu de 128 pas de calcul par pixel. */
#include "gv.h"
#include "images.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t l32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static int l16(const uint8_t *p) { return p[0] | p[1] << 8; }
static float lf(const uint8_t *p) { uint32_t u = l32(p); float f; memcpy(&f, &u, 4); return f; }

int gaz_lire(Gaz *g, const char *chemin) {
    memset(g, 0, sizeof *g);
    FILE *f = fopen(chemin, "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint8_t *d = n > 32 && n < 1 << 26 ? malloc((size_t)n) : 0;
    int bon = d && fread(d, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    size_t nn = 0, nt = 0, pos = 0, taille = 0;
    if (bon) { nn = l32(d + 8); nt = l32(d + 12); pos = l32(d + 16); taille = l32(d + 20); }
    if (!bon || memcmp(d, "GVGZ", 4) || l32(d + 4) != 1 || nn < 1 || nn > 200 || nt < 1 || nt > GAZ_TACHES
        || pos != 32 + 80 * nn + 12 * nn * nt || taille > (size_t)n || pos + taille != (size_t)n) { free(d); return 2; }
    int w, h;
    uint8_t *rvba = image_decoder(d + pos, taille, &w, &h);
    if (!rvba || w != h) { free(rvba); free(d); return 3; }
    for (int i = 0; i < w * h; i++) rvba[i] = rvba[4 * i];                /* un seul gris */
    g->pixels = image_mips_r8(rvba, w, h, &g->nmips, &g->taille); g->cote = w;
    free(rvba);
    g->l = calloc(nn, sizeof *g->l);
    if (!g->pixels || !g->l) { free(d); return 4; }
    g->n = (int)nn; g->nt = (int)nt; g->d = d;
    for (size_t i = 0; i < nn; i++) {
        const uint8_t *e = d + 32 + 80 * i;
        Nuage *q = &g->l[i];
        q->c = v3(lf(e + 48), lf(e + 52), lf(e + 56)); q->R = lf(e + 60); q->lum = lf(e + 64);
        q->t = d + 32 + 80 * nn + 12 * nt * i;
        for (size_t j = 0; j < nt; j++) {
            const uint8_t *t = q->t + 12 * j;
            double r = l16(t + 6) / 65535.0, m = fmax(t[8], fmax(t[9], t[10])) / 255.0;
            q->poids[j + 1] = q->poids[j] + (float)((m * m + 1e-5) * r * r);
        }
    }
    return 0;
}

static double doux3(double x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
typedef struct { double z; int j; } Rang;
static int plus_loin(const void *a, const void *b) { double x = ((const Rang *)a)->z, y = ((const Rang *)b)->z; return x < y ? 1 : x > y ? -1 : 0; }

/* Les taches de l'image, du fond vers l'avant : 8 flottants chacune (x, y, rayon en pixels, allure ; rouge, vert, bleu, opacité).
   part : 0 à 1, la part des 640 taches qu'une nébuleuse proche a le droit de montrer (niveau de qualité). Rend leur nombre. */
int gaz_image(const Gaz *g, const Camera *cam, double W, double H, double focale, double eclat, double part, float *o, int max) {
    Rang vu[200], ordre[GAZ_TACHES];
    int nv = 0, no = 0, nt = (int)fmax(24, g->nt * part);
    double ech = H / 1080, coin = hypot(W, H) * 0.5 / focale;
    for (int i = 0; i < g->n; i++) {
        V3 d = v3_sub(g->l[i].c, cam->pos);
        double l = v3_len(d), z = v3_dot(d, cam->avant), R = g->l[i].R, px = R * focale / (l + 0.3 * R) / ech;
        if (z < -1.5 * R || px < 2.5 || sqrt(fmax(l * l - z * z, 0)) - 1.9 * R > fmax(z, 0) * coin + R * coin) continue;
        vu[nv].z = l; vu[nv++].j = i;
    }
    qsort(vu, (size_t)nv, sizeof *vu, plus_loin);
    for (int v = 0; v < nv; v++) {
        const Nuage *q = &g->l[vu[v].j];
        double R = q->R, px = R * focale / (vu[v].z + 0.3 * R) / ech, poids[GAZ_TACHES], lum = 0;
        /* nf taches, un nombre à virgule qui grandit quand on approche ; une tache naît à 7 % de son opacité (Alex) et monte en
           fondu ; la lumière qui manque encore est rendue par les autres : rien n'apparaît d'un coup */
        double nf = 5 + 1.35 * px * part, large = fmin(0.6 * nf + 3, 0.4 * nt);
        int n = nf > nt ? nt : (int)nf, m = 0;
        for (int j = 0; j < n; j++) {
            double a = (nf - j) / large;
            poids[j] = a >= 1 ? 1 : 0.07 + 0.93 * doux3(a);
            lum += poids[j] * (q->poids[j + 1] - q->poids[j]);
        }
        double gain = fmin(q->poids[g->nt] / lum, 1.6), e = GAZ_OPACITE * gain * (px < 8 ? (px - 2.5) / 5.5 : 1);
        V3 dc = v3_sub(q->c, cam->pos);
        for (int j = 0; j < n; j++) {
            const uint8_t *t = q->t + 12 * j;
            V3 p = v3_add(dc, v3_mul(v3((int16_t)l16(t), (int16_t)l16(t + 2), (int16_t)l16(t + 4)), R / 32767));
            double z = v3_dot(p, cam->avant), r = l16(t + 6) * R / 65535;
            if (z > 0.45 * r) { ordre[m].z = v3_len(p); ordre[m++].j = j; }      /* par distance : tourner la tête ne change pas l'ordre */
        }
        qsort(ordre, (size_t)m, sizeof *ordre, plus_loin);
        for (int k = 0; k < m && no < max; k++) {
            int j = ordre[k].j;
            const uint8_t *t = q->t + 12 * j;
            V3 p = v3_add(dc, v3_mul(v3((int16_t)l16(t), (int16_t)l16(t + 2), (int16_t)l16(t + 4)), R / 32767));
            double z = v3_dot(p, cam->avant), s = focale / z, r = l16(t + 6) * R / 65535, a = e * poids[j];
            double X = W * 0.5 + v3_dot(p, cam->droite) * s, Y = H * 0.5 - v3_dot(p, cam->haut) * s;
            if (z < 1.6 * r) a *= (z / r - 0.45) / 1.15;                  /* la caméra entre dedans : elle s'efface */
            r *= s;
            if (X + r < 0 || Y + r < 0 || X - r > W || Y - r > H) continue;
            double c = a * eclat * q->lum * GAZ_TEX / 65025;
            uint32_t h = (uint32_t)(j + 700 * vu[v].j) * 2654435761u;
            float *w = o + 8 * no++;
            w[0] = (float)X; w[1] = (float)Y; w[2] = (float)r; w[3] = (float)(t[11] & 1 ? h >> 27 : 32 + (h >> 16) % 96);      /* 8 sens ; 4 volutes lisses, 12 fouillées */
            w[4] = (float)(c * t[8] * t[8]); w[5] = (float)(c * t[9] * t[9]); w[6] = (float)(c * t[10] * t[10]);
            w[7] = (float)fmin(a * t[11] / 255 * 1.4, 1);
        }
    }
    return no;
}
