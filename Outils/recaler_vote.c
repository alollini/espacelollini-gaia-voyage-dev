// GaiaVoyage 0.9 — recalage par vote (Outils/preparer_centre_galactique.py --vote) : pour chaque rotation, échelle et
// parité, chaque couple (étoile Gaia, pic de l'image) vote pour la position de Sgr A* ; la bonne transformation
// donne un pic de votes très net. Compilation : cc -O3 -fopenmp -o recaler_vote recaler_vote.c -lm
// vote gaia.bin ng img.bin ni smin smax pas_ech pas_theta case x0min x0max y0min y0max
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
typedef struct { int n; double th, s; int par; double x0, y0; } Res;
static double *lire(const char *f, int n, int k) {
    double *a = malloc(sizeof(double)*n*k); FILE *F = fopen(f, "rb");
    if (fread(a, sizeof(double)*k, n, F) != (size_t)n) { fprintf(stderr, "lecture %s\n", f); exit(1); }
    fclose(F); return a;
}
int main(int argc, char **argv) {
    int ng = atoi(argv[2]), ni = atoi(argv[4]);
    double *G = lire(argv[1], ng, 2), *I = lire(argv[3], ni, 2);
    double smin = atof(argv[5]), smax = atof(argv[6]), ps = atof(argv[7]), pt = atof(argv[8]), cs = atof(argv[9]);
    double x0a = atof(argv[10]), x0b = atof(argv[11]), y0a = atof(argv[12]), y0b = atof(argv[13]);
    int nx = (int)((x0b - x0a)/cs) + 1, ny = (int)((y0b - y0a)/cs) + 1;
    int nth = (int)(360.0/pt);
    Res meilleurs[2][4096]; memset(meilleurs, 0, sizeof meilleurs);
    #pragma omp parallel for schedule(dynamic)
    for (int it = 0; it < nth*2; it++) {
        int par = it % 2 ? -1 : 1; double th = (it/2)*pt*M_PI/180;
        int *cnt = calloc(nx*ny, sizeof(int)); int *tamp = calloc(nx*ny, sizeof(int)); int gen = 0;
        double *a = malloc(sizeof(double)*ng*2);
        Res best = {0};
        for (double s = smin; s <= smax; s *= 1 + ps) {
            gen++;
            double c = cos(th), sn = sin(th);
            for (int i = 0; i < ng; i++) {
                double xi = par*G[2*i], et = G[2*i+1];
                a[2*i] = s*(c*xi - sn*et); a[2*i+1] = s*(sn*xi + c*et);
            }
            int bmax = 0, bk = -1;
            for (int i = 0; i < ng; i++) for (int j = 0; j < ni; j++) {
                double ox = I[2*j] - a[2*i], oy = I[2*j+1] - a[2*i+1];
                if (ox < x0a || ox >= x0b || oy < y0a || oy >= y0b) continue;
                int k = (int)((oy - y0a)/cs)*nx + (int)((ox - x0a)/cs);
                if (tamp[k] != gen) { tamp[k] = gen; cnt[k] = 0; }
                if (++cnt[k] > bmax) { bmax = cnt[k]; bk = k; }
            }
            if (bmax > best.n) { best.n = bmax; best.th = th*180/M_PI; best.s = s; best.par = par;
                                 best.x0 = x0a + (bk % nx + 0.5)*cs; best.y0 = y0a + (bk / nx + 0.5)*cs; }
        }
        meilleurs[it % 2][it/2] = best;
        free(cnt); free(tamp); free(a);
    }
    // les 12 meilleurs essais
    for (int r = 0; r < 12; r++) {
        int bi = -1, bp = 0, bn = -1;
        for (int p = 0; p < 2; p++) for (int t = 0; t < nth; t++) if (meilleurs[p][t].n > bn) { bn = meilleurs[p][t].n; bi = t; bp = p; }
        Res x = meilleurs[bp][bi];
        printf("votes %d  theta %.2f  echelle %.2f px/deg  parite %d  SgrA* (%.1f, %.1f)\n", x.n, x.th, x.s, x.par, x.x0, x.y0);
        meilleurs[bp][bi].n = -1;
    }
    return 0;
}
