/* GaiaVoyage (Windows, Linux) — le gaz des nébuleuses (r34 ; même calcul : Sources/Gaz.swift ; né dans Gaia pour Mac OS 9,
   devenu GaiaBench : visuel3d.inc, dépôt classic-mac-tools). Donnees/nebules.bin (Outils/monde/gaz.py) : par nébuleuse, quelques centaines de taches placées dans l'espace,
   rangées de la plus importante à la moins importante. Chaque tache est un rectangle face à la caméra, couché le long des filaments (r35), avec
   la texture qui convient à sa zone : floue, bouclée, droite ou en fils fins ; du fond vers l'avant, elle ajoute sa lumière et voile ce
   qui est derrière. r36 (Alex) : des taches de poussière, sans lumière, qui assombrissent ce qui est derrière elles (gaz, Voie lactée, étoiles).
   Le processeur place et trie, le GPU ne fait que ces rectangles, au lieu de 128 pas de calcul par pixel. */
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
    if (!bon || memcmp(d, "GVGZ", 4) || l32(d + 4) != 3 || nn < 1 || nn > 200 || nt < nn || nt > nn * GAZ_TACHES
        || pos != 32 + 80 * nn + 16 * nt || taille > (size_t)n || pos + taille != (size_t)n) { free(d); return 2; }
    for (size_t i = 0; i < nn; i++) {                                      /* r36 : chaque nébuleuse a ses taches : la première, le nombre */
        size_t t0 = l32(d + 32 + 80 * i + 68), m = l32(d + 32 + 80 * i + 72);
        if (m < 1 || m > GAZ_TACHES || t0 > nt || t0 + m > nt) { free(d); return 2; }
    }
    int w, h;
    uint8_t *rvba = image_decoder(d + pos, taille, &w, &h);
    if (!rvba || w != h) { free(rvba); free(d); return 3; }
    for (int i = 0; i < w * h; i++) rvba[i] = rvba[4 * i];                /* un seul gris */
    g->pixels = image_mips_r8(rvba, w, h, &g->nmips, &g->taille); g->cote = w;
    free(rvba);
    g->l = calloc(nn, sizeof *g->l);
    if (!g->pixels || !g->l) { free(d); return 4; }
    g->n = (int)nn; g->d = d;
    for (int i = 0; i < 64; i++) g->allonge[i] = (float)pow(12, i / 63.0);
    for (size_t i = 0; i < nn; i++) {
        const uint8_t *e = d + 32 + 80 * i;
        Nuage *q = &g->l[i];
        q->c = v3(lf(e + 48), lf(e + 52), lf(e + 56)); q->R = lf(e + 60); q->lum = lf(e + 64);
        q->t = d + 32 + 80 * nn + 16 * (size_t)l32(e + 68); q->nt = (int)l32(e + 72); q->flou = lf(e + 76);
        for (int j = 0; j < q->nt; j++) {
            const uint8_t *t = q->t + 16 * j;
            double r = l16(t + 6) / 65535.0, m = fmax(t[8], fmax(t[9], t[10])) / 255.0;
            q->poids[j + 1] = q->poids[j] + (float)((m * m + 1e-5) * r * r);
        }
    }
    return 0;
}

/* place d'un calque autour du centre de la nébuleuse : la tache, plus un écart au hasard, toujours le même, à l'opposé pour le calque suivant */
static V3 tache_place(const Nuage *q, int j, int k, int calques, double ecart) {
    const uint8_t *t = q->t + 16 * j;
    double u = q->R / 32767, e = ecart * l16(t + 6) * q->R / 65535;
    V3 p = v3((int16_t)l16(t) * u, (int16_t)l16(t + 2) * u, (int16_t)l16(t + 4) * u);
    if (calques < 2) return p;
    uint32_t h = (uint32_t)(j + 1) * 0x9E3779B1u;
    double a = (h >> 16) * (6.283185307 / 65536) + k * 6.283185307 / calques, z = ((h & 0xFFFF) / 32768.0 - 1) * (k & 1 ? -1 : 1), r = sqrt(1 - z * z);
    return v3(p.x + e * r * cos(a), p.y + e * r * sin(a), p.z + e * z);
}

static double doux3(double x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
typedef struct { double z; int j; } Rang;
static int plus_loin(const void *a, const void *b) { double x = ((const Rang *)a)->z, y = ((const Rang *)b)->z; return x < y ? 1 : x > y ? -1 : 0; }

/* Les taches de l'image, du fond vers l'avant : GAZ_F flottants chacune (centre, demi-axe le long du fil ; demi-axe en travers, allure, flou ;
   rouge, vert, bleu, opacité), en pixels. part : 0 à 1, la part des taches qu'une nébuleuse proche a le droit de montrer (niveau de
   qualité). devant : distance du devant de la nébuleuse la plus grande à l'écran, et l'inverse de l'épaisseur où les étoiles passent
   derrière elle (0 : aucune). calques (r35, Alex : plus de calques, plus transparents, dans les grands jeux de données) : TEST et MINIMAL 1, MEDIUM 2, ENORME 3 :
   chaque tache est dédoublée en calques plus petits, un peu écartés dans l'espace, de textures différentes, qui se partagent sa
   lumière et son voile. Rend le nombre de calques. */
int gaz_image(const Gaz *g, const Camera *cam, double W, double H, double focale, double eclat, double part, int calques, float *o, int max, double devant[2]) {
    static const double TAILLE[4] = { 0, 1, 0.86, 0.80 }, ECART[4] = { 0, 0, 0.42, 0.55 };
    static Rang ordre[GAZ_TACHES * 3];
    Rang vu[200];
    calques = calques < 1 ? 1 : calques > 3 ? 3 : calques;
    devant[0] = devant[1] = 0;
    int nv = 0, no = 0;
    double grande = 0, ech = H / 1080, coin = hypot(W, H) * 0.5 / focale, taille = TAILLE[calques], lumiere = 1 / (calques * taille * taille);
    for (int i = 0; i < g->n; i++) {
        V3 d = v3_sub(g->l[i].c, cam->pos);
        double l = v3_len(d), z = v3_dot(d, cam->avant), R = g->l[i].R, px = R * focale / (l + 0.3 * R) / ech;
        if (z < -1.5 * R || px < 2.5 || sqrt(fmax(l * l - z * z, 0)) - 1.9 * R > fmax(z, 0) * coin + R * coin) continue;
        vu[nv].z = l; vu[nv++].j = i;
        if (px > grande) { grande = px; devant[0] = fmax(l - 0.25 * R, 0); devant[1] = 2 / R; }
    }
    qsort(vu, (size_t)nv, sizeof *vu, plus_loin);
    for (int v = 0; v < nv; v++) {
        const Nuage *q = &g->l[vu[v].j];
        double R = q->R, px = R * focale / (vu[v].z + 0.3 * R) / ech, poids[GAZ_TACHES], lum = 0;
        /* nf taches, un nombre à virgule qui grandit quand on approche ; une tache naît à 7 % de son opacité (Alex) et monte en
           fondu ; la lumière qui manque encore est rendue par les autres : rien n'apparaît d'un coup */
        int nt = (int)fmin(fmax(24, q->nt * part), q->nt);
        double nf = 5 + 1.35 * px * part * q->nt / 640, large = fmin(0.6 * nf + 3, 0.4 * nt);
        int n = nf > nt ? nt : (int)nf, m = 0;
        for (int j = 0; j < n; j++) {
            double a = (nf - j) / large;
            poids[j] = a >= 1 ? 1 : 0.07 + 0.93 * doux3(a);
            lum += poids[j] * (q->poids[j + 1] - q->poids[j]);
        }
        double gain = fmin(q->poids[q->nt] / lum, 1.6), e = GAZ_OPACITE * (px < 8 ? (px - 2.5) / 5.5 : 1);
        /* de loin (r35, Alex), un gaz flou et fondu : textures adoucies, taches plus larges et moins étirées ; le contraste vient peu à
           peu quand on approche, entier quand la nébuleuse a 850 lignes de rayon sur un écran de 1080 */
        double loin = 1 - doux3(log2(px / 220) / 1.95), large2 = 1 + 1.1 * loin, grand = taille * large2, clair = lumiere * (1 + 0.08 * loin) / (large2 * large2);
        V3 dc = v3_sub(q->c, cam->pos);
        for (int j = 0; j < n; j++) for (int k = 0; k < calques; k++) {
            V3 p = v3_add(dc, tache_place(q, j, k, calques, ECART[calques]));
            double z = v3_dot(p, cam->avant), r = l16(q->t + 16 * j + 6) * R * grand / 65535;
            if (z > 0.45 * r) { ordre[m].z = v3_len(p); ordre[m++].j = 4 * j + k; }      /* par distance : tourner la tête ne change pas l'ordre */
        }
        qsort(ordre, (size_t)m, sizeof *ordre, plus_loin);
        for (int i = 0; i < m && no < max; i++) {
            int j = ordre[i].j >> 2, k = ordre[i].j & 3;
            const uint8_t *t = q->t + 16 * j;
            V3 p = v3_add(dc, tache_place(q, j, k, calques, ECART[calques])), f = v3((int8_t)t[12] / 127.0, (int8_t)t[13] / 127.0, (int8_t)t[14] / 127.0);
            double z = v3_dot(p, cam->avant), s = focale / z, r = l16(t + 6) * R * grand / 65535, a = e * poids[j];
            double X = W * 0.5 + v3_dot(p, cam->droite) * s, Y = H * 0.5 - v3_dot(p, cam->haut) * s;
            if (z < 1.6 * r) a *= (z / r - 0.45) / 1.15;                  /* la caméra entre dedans : elle s'efface */
            r *= s;
            /* la tache est couchée le long de son fil ; vu en bout, il raccourcit */
            double al = 1 + (g->allonge[t[15] >> 2] - 1) * (1 - 0.5 * loin), fx = v3_dot(f, cam->droite), fy = -v3_dot(f, cam->haut), l2 = fx * fx + fy * fy, l = sqrt(l2) + 1e-6;
            double lon = r * sqrt(al * l2 + fmax(1 - l2, 0) / al), lar = r / sqrt(al), net = lon * lar;
            lon = fmax(lon, 1.5); lar = fmax(lar, 1.5); net /= lon * lar;      /* jamais plus mince que 3 pixels : sinon elle scintille */
            double D = lon + lar;
            if (X + D < 0 || Y + D < 0 || X - D > W || Y - D > H) continue;
            fx /= l; fy /= l;
            a *= clair * net;
            int noire = !(t[8] | t[9] | t[10]);                          /* r36 : de la poussière : t[11] est son épaisseur (255 = 6), pas une opacité */
            double c = a * gain * eclat * q->lum * GAZ_TEX / 65025;
            uint32_t h = (uint32_t)(j + 700 * vu[v].j) * 2654435761u;
            float *w = o + GAZ_F * no++;
            w[0] = (float)X; w[1] = (float)Y; w[2] = (float)(fx * lon); w[3] = (float)(fy * lon);
            w[4] = (float)(-fy * lar); w[5] = (float)(fx * lar); w[7] = (float)(loin + (1 - loin) * q->flou);        /* flou : au moins celui de la nébuleuse (r36) */
            w[6] = (float)((t[15] & 3) * 4 + (((h >> 30) + k) & 3) + (((h >> 28) + k) & 3) * 16);                /* 4 textures par matière, 4 sens */
            w[8] = (float)(c * t[8] * t[8]); w[9] = (float)(c * t[9] * t[9]); w[10] = (float)(c * t[10] * t[10]);
            w[11] = (float)(noire ? -a / GAZ_OPACITE * t[11] * 6 / 255 : fmin(a * gain * t[11] / 255 * 1.4, 1));       /* négative : le shader en fait 1 - exp(-x) */
        }
    }
    return no;
}
