/* Gaia r33 — nebules.py : approche une image U (G x G x 3) par n taches gaussiennes (descente de gradient, méthode Adam).
   P : n x 6 : x, y, ln(écart type), lumière (avant ln(1 + e^c)), ln du plus petit écart type permis à cette tache, un inutile ; à la sortie, 3 à 5 : la couleur. H : l'image adoucie, qui donne la teinte
   de chaque tache (libres, les couleurs se compensent entre voisines : vert sur rouge, et cela se voit de côté). Rend l'écart quadratique moyen.
   e0 > 0 : U est une lumière ; on compare les racines carrées (l'œil), sinon seuls les cœurs compteraient. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
static void teinte(const float *H, int G, const float *p, float *C) {
    int a = (int)p[0], b = (int)p[1], c;
    const float *h;
    float m, A = log1pf(expf(p[3]));
    a = a < 0 ? 0 : a >= G ? G - 1 : a; b = b < 0 ? 0 : b >= G ? G - 1 : b; h = H + 3 * (b * G + a);
    m = fmaxf(h[0], fmaxf(h[1], h[2])) + 1e-6f;
    for (c = 0; c < 3; c++) C[c] = A * h[c] / m;
}
float ajuster(const float *U, const float *H, int G, int n, float *P, int tours, float smax, float e0) {
    static const float pas[6] = {.25f, .25f, .02f, .05f, .05f, .05f};
    float *E = malloc(sizeof(float) * G * G * 3), *M = calloc(n * 6, 4), *V = calloc(n * 6, 4), *g = malloc(sizeof(float) * n * 6), gx[512], gy[512];
    double e = 0;
    int k, i, a, b, c, t, q;
    for (t = 1; t <= tours; t++) {
        float f = 3 * (1 - (float)t / tours) + .05f, m1 = 1 - powf(.9f, t), v1 = 1 - powf(.99f, t);
        if (f > 1) f = 1;
        for (i = 0; i < G * G * 3; i++) E[i] = -U[i];
        for (q = 0; q < 2; q++) {                       /* 0 : l'image et l'écart ; 1 : les dérivées */
            if (q && e0 > 0) for (i = 0; i < G * G * 3; i++) { float r = sqrtf(E[i] + U[i] + e0); E[i] = (r - sqrtf(U[i] + e0)) / r; }
            for (k = 0; k < n; k++) {
                float *p = P + 6 * k, s = expf(p[2]), C[3], D[6] = {0};
                int x0 = (int)(p[0] - 4 * s), x1 = (int)(p[0] + 4 * s) + 1, y0 = (int)(p[1] - 4 * s), y1 = (int)(p[1] + 4 * s) + 1;
                if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > G) x1 = G; if (y1 > G) y1 = G;
                teinte(H, G, p, C);
                for (a = x0; a < x1; a++) { float d = (a + .5f - p[0]) / s; gx[a] = expf(-.5f * d * d); }
                for (b = y0; b < y1; b++) { float d = (b + .5f - p[1]) / s; gy[b] = expf(-.5f * d * d); }
                for (b = y0; b < y1; b++) {
                    float *l = E + 3 * (b * G), dy = (b + .5f - p[1]) / s;
                    if (!q) for (a = x0; a < x1; a++) { float w = gx[a] * gy[b]; l[3 * a] += w * C[0]; l[3 * a + 1] += w * C[1]; l[3 * a + 2] += w * C[2]; }
                    else for (a = x0; a < x1; a++) {
                        float w = gx[a] * gy[b], dx = (a + .5f - p[0]) / s, h = w * (l[3 * a] * C[0] + l[3 * a + 1] * C[1] + l[3 * a + 2] * C[2]);
                        D[0] += h * dx; D[1] += h * dy; D[2] += h * (dx * dx + dy * dy); D[3] += w * l[3 * a]; D[4] += w * l[3 * a + 1]; D[5] += w * l[3 * a + 2];
                    }
                }
                if (q) { D[0] /= s; D[1] /= s; D[3] = (D[3] * C[0] + D[4] * C[1] + D[5] * C[2]) / (log1pf(expf(p[3])) + 1e-9f) / (1 + expf(-p[3])); D[4] = D[5] = 0; memcpy(g + 6 * k, D, sizeof D); }
            }
        }
        for (i = 0; i < n * 6; i++) { M[i] += .1f * (g[i] - M[i]); V[i] += .01f * (g[i] * g[i] - V[i]); if (i % 6 < 4) P[i] -= f * pas[i % 6] * M[i] / m1 / (sqrtf(V[i] / v1) + 1e-9f); }
        for (k = 0; k < n; k++) { float *p = P + 6 * k + 2; if (*p < p[2]) *p = p[2]; if (*p > smax) *p = smax; }
    }
    for (k = 0; k < n; k++) { float C[3]; teinte(H, G, P + 6 * k, C); memcpy(P + 6 * k + 3, C, sizeof C); }
    for (i = 0; i < G * G * 3; i++) e += (double)E[i] * E[i];
    free(E); free(M); free(V); free(g);
    return (float)sqrt(e / (G * G * 3));
}
