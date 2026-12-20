/* La Théière — essai sous Linux de la forme et de sa mise en image (Portable/theiere_forme.h), sans RAVE : les
   triangles sont remplis ici, avec un tampon de profondeur, et l'image est écrite en PPM.
   gcc -O1 -g -fsanitize=address,undefined -I Portable Outils/essai_theiere.c Portable/maths.c -o /tmp/essai_theiere -lm
   /tmp/essai_theiere image.ppm [angle en degrés] [1 = damier] */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "theiere_forme.h"
#define W 512
#define H 384
static unsigned char img[W * H * 3];
static float zb[W * H];
int main(int argc, char **argv) {
    static ThVu vu[TH_MAX_S];
    float angle = argc > 2 ? (float)atof(argv[2]) * 0.0174533f : 0.6f;
    int damier = argc > 3 && atoi(argv[3]), i, x, y, dehors = 0;
    th_construire();
    th_voir(angle, W, H, vu);
    for (i = 0; i < W * H; i++) { zb[i] = 2.0f; img[3 * i] = 20; img[3 * i + 1] = 24; img[3 * i + 2] = 46; }
    for (i = 0; i < th_ns; i++)
        if (vu[i].x < 0 || vu[i].x >= W || vu[i].y < 0 || vu[i].y >= H || vu[i].z < 0 || vu[i].z > 1) dehors++;
    for (i = 0; i < th_nt; i++) {
        const ThVu *a = &vu[th_t[i][0]], *b = &vu[th_t[i][1]], *c = &vu[th_t[i][2]];
        float aire = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
        int x0 = (int)fminf(a->x, fminf(b->x, c->x)), x1 = (int)fmaxf(a->x, fmaxf(b->x, c->x)) + 1;
        int y0 = (int)fminf(a->y, fminf(b->y, c->y)), y1 = (int)fmaxf(a->y, fmaxf(b->y, c->y)) + 1;
        if (fabsf(aire) < 1e-6f) continue;
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
        for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float wa = ((b->x - px) * (c->y - py) - (c->x - px) * (b->y - py)) / aire;
            float wb = ((c->x - px) * (a->y - py) - (a->x - px) * (c->y - py)) / aire;
            float wc = 1.0f - wa - wb, z, r, g, bl;
            if (wa < 0 || wb < 0 || wc < 0) continue;
            z = wa * a->z + wb * b->z + wc * c->z;
            if (z >= zb[y * W + x]) continue;
            zb[y * W + x] = z;
            r = wa * a->r + wb * b->r + wc * c->r; g = wa * a->g + wb * b->g + wc * c->g; bl = wa * a->b + wb * b->b + wc * c->b;
            if (damier) {
                float iw = wa * a->invW + wb * b->invW + wc * c->invW;
                float u = (wa * a->u * a->invW + wb * b->u * b->invW + wc * c->u * c->invW) / iw;
                float v = (wa * a->v * a->invW + wb * b->v * b->invW + wc * c->v * c->invW) / iw;
                if ((((int)floorf(u * 8.0f)) + ((int)floorf(v * 8.0f))) & 1) { r *= 0.55f; g *= 0.55f; bl *= 0.7f; }
            }
            img[3 * (y * W + x)] = (unsigned char)(255 * r); img[3 * (y * W + x) + 1] = (unsigned char)(255 * g);
            img[3 * (y * W + x) + 2] = (unsigned char)(255 * bl);
        }
    }
    printf("sommets %d, triangles %d, sommets hors de l'image ou de la profondeur : %d\n", th_ns, th_nt, dehors);
    { FILE *f = fopen(argv[1], "wb"); if (!f) return 1; fprintf(f, "P6\n%d %d\n255\n", W, H); fwrite(img, 1, sizeof img, f); fclose(f); }
    return dehors ? 2 : 0;
}
