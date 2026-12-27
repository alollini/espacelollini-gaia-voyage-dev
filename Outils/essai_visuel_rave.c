/* Gaia r32 — le visuel par RAVE (Portable/mac9/visuel3d.inc) essayé sans Mac : un petit moteur RAVE ici (triangles avec texture,
   perspective juste, filtre bilinéaire, points, mélanges ONE + ONE et ONE + (1 - opacité)), qui refuse tout sommet hors de l'image. À côté, la même vue par
   le processeur. gcc -g -O2 -fsanitize=address,undefined -ffp-contract=off -w -IPortable -IPortable/mac9 Outils/essai_visuel_rave.c \
   Outils/monde/pont.c Portable/monde.c Portable/noyau.c Portable/maths.c -o /tmp/vr && (cd DOSSIER && /tmp/vr CHEMIN/Monde.bin [145]) */
#include "noyau.h"
#include "monde.h"
#include "maths.h"
#include "plateforme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "visuel3d.inc"
enum { W = 1024, H = 768 };
typedef struct { int cote; u32 *p; } Tex;
static float img[H][W][3];
static long etat[200], n_tri, n_pts, hors;
static const Tex *tex; static int eclat = 100;                              /* 145 : comme SSS */
static void s_f(QAContexte *c, long t, float v) { }
static void s_i(QAContexte *c, long t, unsigned long v) { etat[t] = (long)v; }
static void s_p(QAContexte *c, long t, const void *v) { if (t == 13) tex = v; }
static void debut(const QAContexte *c, const void *a, const QAContexte *b) { memset(img, 0, sizeof img); }
static long fin(const QAContexte *c, const void *a) { return 0; }
static void ecrire(int x, int y, const float s[3], float a) { int k; for (k = 0; k < 3; k++) img[y][x][k] = etat[9] == 2 ? fminf(1, img[y][x][k] * (etat[110] == 0x303 ? 1 - a : 1) + s[k]) : s[k]; }
static void tri(const QAContexte *q, const QAVTexture *a, const QAVTexture *b, const QAVTexture *c, unsigned long f) {
    const QAVTexture *t[3] = {a, b, c};
    double A = (double)(b->x - a->x) * (c->y - a->y) - (double)(c->x - a->x) * (b->y - a->y);
    int x, y, k, x0 = W, x1 = 0, y0 = H, y1 = 0;
    n_tri++;
    for (k = 0; k < 3; k++) { if (t[k]->x < 0 || t[k]->y < 0 || t[k]->x > W || t[k]->y > H || !(t[k]->invW > 0)) hors++;
        if (t[k]->x < x0) x0 = t[k]->x; if (t[k]->x > x1) x1 = t[k]->x; if (t[k]->y < y0) y0 = t[k]->y; if (t[k]->y > y1) y1 = t[k]->y; }
    if (fabs(A) < 1e-9) return;
    for (y = y0; y <= y1 && y < H; y++) for (x = x0; x <= x1 && x < W; x++) {
        double px = x + .5, py = y + .5, u = ((b->x - px) * (double)(c->y - py) - (c->x - px) * (double)(b->y - py)) / A, v = ((c->x - px) * (double)(a->y - py) - (a->x - px) * (double)(c->y - py)) / A, w = 1 - u - v, iw, tu, tv;
        float s[4]; int X, Y;
        if (u < 0 || v < 0 || w < 0 || (u == 0 && A > 0) || (v == 0 && A > 0)) continue;
        iw = u * a->invW + v * b->invW + w * c->invW;
        tu = (u * a->uOverW + v * b->uOverW + w * c->uOverW) / iw * tex->cote - .5; tv = (1 - (u * a->vOverW + v * b->vOverW + w * c->vOverW) / iw) * tex->cote - .5;
        X = floor(tu); Y = floor(tv); tu -= X; tv -= Y;
        for (k = 0; k < 4; k++) { int m = tex->cote - 1, sh = k == 3 ? 24 : 16 - 8 * k;
            #define T(x, y) ((tex->p[((y) & m) * tex->cote + ((x) & m)] >> sh & 255) / 255.)
            s[k] = (T(X, Y) * (1 - tu) + T(X + 1, Y) * tu) * (1 - tv) + (T(X, Y + 1) * (1 - tu) + T(X + 1, Y + 1) * tu) * tv; if (etat[12] == 1) s[k] *= k == 0 ? a->kd_r : k == 1 ? a->kd_g : k == 2 ? a->kd_b : a->a; }
        ecrire(x, y, s, s[3]);
    }
}
/* r36 : les mêmes images par points ou par carrés d'un pixel, triangle par triangle ou par lots : au pixel près */
static void vtex(const QAContexte *c, unsigned long n, long mode, const QAVTexture *v, const unsigned long *f) { unsigned long i; if (mode != 3 || n % 3) { printf("FAUX : lot de %lu sommets, mode %ld\n", n, mode); hors++; } for (i = 0; i + 2 < n; i += 3) tri(c, v + i, v + i + 1, v + i + 2, 0); }
static void petits(unsigned long n, const QAVGouraud *v) {      /* un pixel : deux triangles, exactement son carré */
    if (n % 6) { printf("FAUX : %lu sommets\n", n); hors++; }
    for (; n >= 6; n -= 6, v += 6) { float x = floorf(v->x), y = floorf(v->y), s[3] = {v->r, v->g, v->b}; static const int c[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}; int k, bon = x >= 0 && y >= 0 && x < W && y < H;
        for (k = 0; k < 6; k++) if (v[k].x != x + c[k][0] || v[k].y != y + c[k][1] || v[k].r != v->r || v[k].g != v->g || v[k].b != v->b) bon = 0;
        if (!bon) { if (hors++ < 5) printf("FAUX : un pixel d'étoile n'est pas un carré (%g %g)\n", v->x, v->y); continue; } ecrire((int)x, (int)y, s, 0); }
}
static void pts(const QAContexte *c, unsigned long n, long mode, const QAVGouraud *v, const unsigned long *f) { if (mode == 3) { n_pts += n / 6; petits(n, v); return; } n_pts += n; for (; n; n--, v++) { float s[3] = {v->r, v->g, v->b}; int x = v->x, y = v->y; if (x < 0 || y < 0 || x >= W || y >= H) { hors++; continue; } ecrire(x, y, s, 0); } }
static void ppm(const char *n, int proc, const u32 *im) { FILE *f = fopen(n, "wb"); int i, k; fprintf(f, "P6 %d %d 255\n", W, H); for (i = 0; i < W * H; i++) for (k = 0; k < 3; k++) fputc(proc ? im[i] >> (16 - 8 * k) & 255 : (int)(powf(img[i / W][i % W][k], 100.f / eclat) * 255 + .5f), f); fclose(f); }
static float img1[H][W][3];
static void deux_facons(V3 *v, Rendu *r, const Ciel *c, const Camera *cam, Temps *t, const char *quoi) {
    long n = 0; int i; v->carres = v->lots = 0; v3_image(v, r, c, cam, t); memcpy(img1, img, sizeof img);
    v->carres = v->lots = 1; v3_image(v, r, c, cam, t);
    for (i = 0; i < W * H * 3; i++) if (fabsf(((float *)img)[i] - ((float *)img1)[i]) > 1e-6f) n++;
    if (n) { printf("FAUX : %s : %ld valeurs different entre les deux facons\n", quoi, n); hors++; }
}
int main(int ac, char **av) {
    static u8 m[400000]; static V3 v; static QAContexte q; Ciel c; MondeBilan b; Rendu r, s; Params p; Camera cam; Temps t; int i, k; FILE *f = fopen(av[1], "rb"); long n = fread(m, 1, sizeof m, f); fclose(f);
    static const float vues[5][5] = {{0, 0, 0, 167, -23}, {0, 0, 0, 0, 0}, {-117, 27, -52, 167, -24}, {-300, -180, -120, 211, -19}, {0, 0, 0, 90, 80}};
    static const float lieux[7][5] = {{-121.5, 28.85, -54.19, 10, 1.6}, {-282.8, 99.6, -64, 17, 1.6}, {-339.9, -188.5, -136.8, 12, 1.6}, {-359.8, -183, -121.7, 13, 1.6}, {-1428.3, -706.1, -57.6, 42, 1.6}, {87.4, 63.8, -167.4, 1.3, 1.6}, {345.1, 682.3, 190.3, .6, 1.6}};
    if (monde_creer(&c, m, n, 0, 0, &b)) return 1;
    q.setFloat = s_f; q.setInt = s_i; q.setPtr = s_p; q.drawTriTexture = tri; q.drawVGouraud = pts; q.drawVTexture = vtex; q.renderStart = debut; q.renderEnd = fin;
    memset(&p, 0, sizeof p); p.W = W; p.H = H; p.champ = 60; p.magLimite = 10; p.budget = 40000; p.K = 16; p.anim = 1; p.ciel = 1;
    rendu_creer(&r, &p); rendu_creer(&s, &p); anim_creer(&s, 0, 0);
    v.ctx = &q; v.W = W; v.H = H; v.ton = v.envoi = malloc(131072); anim_tons(v.ton); if (ac > 2) { eclat = atoi(av[2]); v.envoi = malloc(131072); v3_eclat(&v, eclat); } v.vues = malloc(sizeof(EtoileVue) * V3_ETOILES); v.points = malloc(sizeof(QAVGouraud) * V3_PAQUET); v3_preparer(&v, &r); v3_preparer_gaz(&v, &c, eclat); { Tex *x = malloc(sizeof *x); x->cote = V3_GAZ; x->p = malloc(4 * V3_GAZ * V3_GAZ); v3_pixels_gaz(x->p); v.gaz = x; }
    for (i = 0; i < V3_TUILES; i++) { Tex *x = malloc(sizeof *x); x->cote = 256; x->p = malloc(262144); v3_pixels_ciel(&v, &c, i, x->p); v.ciel[i] = x; }
    for (i = 0; i < V3_HALOS; i++) { Tex *x = malloc(sizeof *x); x->cote = 32; x->p = malloc(4096); v3_pixels_halo(&v, i, x->p); v.halo[i] = x; }
    { double ms[4]; printf("mesure %d : points %.1f ms, carrés %.1f ; un par un %.1f, par lots %.1f ; choix : %s, %s\n", v3_mesurer(&v, ms), ms[0], ms[1], ms[2], ms[3], v.carres ? "carrés" : "points", v.lots ? "lots" : "un par un"); }
    for (i = 0; i < 5; i++) { char nom[40]; camera_direction(&cam, vues[i], vues[i][3], vues[i][4]); n_tri = n_pts = 0;
        for (k = 0; k < 2; k++) v3_image(&v, &r, &c, &cam, &t); deux_facons(&v, &r, &c, &cam, &t, "vue"); sprintf(nom, "rave%d.ppm", i); ppm(nom, 0, 0);
        printf("vue %d : %ld etoiles, %ld triangles, %ld points, %ld taches de gaz par image ; hors de l'image : %ld\n", i, t.dessinees, n_tri / 4, n_pts / 4, v.taches, hors);
        anim_ciel(&s, &c, &cam, 60, 1, 0, H); anim_echanger(&s); for (k = 0; k < 3; k++) anim_image(&s, &c, &cam, &t); sprintf(nom, "proc%d.ppm", i); ppm(nom, 1, s.image); }
    for (i = 0; i < 14; i++) { char nom[40]; const float *l = lieux[i / 2]; float a = i & 1 ? l[4] : 0, q[3], pos[3], n = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);      /* vue du côté du Soleil, puis après l'orbite */
        for (k = 0; k < 3; k++) q[k] = -l[k] / n * l[3];
        pos[0] = l[0] + q[0] * cosf(a) - q[1] * sinf(a); pos[1] = l[1] + q[0] * sinf(a) + q[1] * cosf(a); pos[2] = l[2] + q[2]; camera_viser(&cam, pos, l); n_tri = n_pts = 0;
        for (k = 0; k < 2; k++) v3_image(&v, &r, &c, &cam, &t); deux_facons(&v, &r, &c, &cam, &t, "lieu"); sprintf(nom, "lieu%d.ppm", i); ppm(nom, 0, 0);
        printf("lieu %d : %ld etoiles, %ld triangles, %ld taches de gaz ; hors de l'image : %ld\n", i, t.dessinees, n_tri / 4, v.taches, hors); }
    return hors != 0; }
