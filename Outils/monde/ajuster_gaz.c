/* GaiaVoyage r35 — gaz.py : approche une image U (G x G x 3, une lumière) par n taches gaussiennes allongées (descente de gradient, méthode Adam).
   P : n x 6 : x, y, ln(écart type moyen), lumière (avant ln(1 + e^c)), ln du plus petit écart type permis (le plus grand : + smax), force de l'allongement ; à la sortie, 3 à 5 : la
   couleur. H : l'image adoucie, qui donne la teinte (libres, les couleurs se compensent entre voisines : vert sur rouge). O : G x G x 3 : la
   direction des filaments (cosinus, sinus) et leur netteté (0 à 1) : la tache est couchée selon ce qu'il y a sous elle ; Q : l'allongement rendu
   (cosinus, sinus, rapport des deux axes). On compare les racines carrées (l'œil). Rend l'écart quadratique moyen. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
static int place(int G, float x) { int a = (int)x; return a < 0 ? 0 : a >= G ? G - 1 : a; }
static void lire(const float *H, const float *O, int G, const float *p, float *C, float *q) {
    long i = 3 * ((long)place(G, p[1]) * G + place(G, p[0]));
    float m = fmaxf(H[i], fmaxf(H[i + 1], H[i + 2])) + 1e-6f, A = log1pf(expf(p[3]));
    for (int c = 0; c < 3; c++) C[c] = A * H[i + c] / m;
    q[0] = O[i]; q[1] = O[i + 1]; q[2] = 1 + p[5] * O[i + 2];
}
float ajuster(const float *U, const float *H, const float *O, int G, int n, float *P, float *Q, int tours, float smax, float e0) {
    static const float pas[4] = {.3f, .3f, .02f, .05f};
    float *E = malloc(sizeof(float) * G * G * 3), *M = calloc(n * 4, 4), *V = calloc(n * 4, 4), *g = malloc(sizeof(float) * n * 4), w[1024];
    double e = 0;
    int k, i, a, b, t, q;
    for (t = 1; t <= tours; t++) {
        float f = 3 * (1 - (float)t / tours) + .05f, m1 = 1 - powf(.9f, t), v1 = 1 - powf(.99f, t);
        if (f > 1) f = 1;
        for (i = 0; i < G * G * 3; i++) E[i] = -U[i];
        for (q = 0; q < 2; q++) {                       /* 0 : l'image et l'écart ; 1 : les dérivées */
            if (q) for (i = 0; i < G * G * 3; i++) { float r = sqrtf(E[i] + U[i] + e0); E[i] = (r - sqrtf(U[i] + e0)) / r; }
            for (k = 0; k < n; k++) {
                float *p = P + 6 * k, s = expf(p[2]), C[3], l[3], D[4] = {0}, L, T, ux, uy, vx, vy, hx, hy;
                lire(H, O, G, p, C, l);
                L = s * sqrtf(l[2]); T = s / sqrtf(l[2]);                      /* les deux écarts types ; même surface */
                ux = l[0] / L; uy = l[1] / L; vx = -l[1] / T; vy = l[0] / T;   /* pixels -> repère de la tache */
                hx = 3.6f * sqrtf(L * L * l[0] * l[0] + T * T * l[1] * l[1]); hy = 3.6f * sqrtf(L * L * l[1] * l[1] + T * T * l[0] * l[0]);
                int x0 = (int)fmaxf(p[0] - hx, 0), x1 = (int)fminf(p[0] + hx + 1, G), y0 = (int)fmaxf(p[1] - hy, 0), y1 = (int)fminf(p[1] + hy + 1, G);
                for (b = y0; b < y1; b++) {
                    float *z = E + 3 * ((long)b * G), dy = b + .5f - p[1], d0 = 0, d1 = 0, d2 = 0, d3 = 0;
                    for (a = x0; a < x1; a++) { float dx = a + .5f - p[0], u = dx * ux + dy * uy, v = dx * vx + dy * vy; w[a] = expf(-.5f * (u * u + v * v)); }
                    if (!q) { for (a = x0; a < x1; a++) { z[3 * a] += w[a] * C[0]; z[3 * a + 1] += w[a] * C[1]; z[3 * a + 2] += w[a] * C[2]; } continue; }
                    for (a = x0; a < x1; a++) {
                        float dx = a + .5f - p[0], u = dx * ux + dy * uy, v = dx * vx + dy * vy, h = w[a] * (z[3 * a] * C[0] + z[3 * a + 1] * C[1] + z[3 * a + 2] * C[2]);
                        d0 += h * u; d1 += h * v; d2 += h * (u * u + v * v); d3 += h;
                    }
                    D[0] += d0 * ux + d1 * vx; D[1] += d0 * uy + d1 * vy; D[2] += d2; D[3] += d3;
                }
                if (q) { D[3] = D[3] / (log1pf(expf(p[3])) + 1e-9f) / (1 + expf(-p[3])); memcpy(g + 4 * k, D, sizeof D); }
            }
        }
        for (i = 0; i < n * 4; i++) { M[i] += .1f * (g[i] - M[i]); V[i] += .01f * (g[i] * g[i] - V[i]); P[i / 4 * 6 + i % 4] -= f * pas[i % 4] * M[i] / m1 / (sqrtf(V[i] / v1) + 1e-9f); }
        for (k = 0; k < n; k++) { float *p = P + 6 * k + 2; if (*p < p[2]) *p = p[2]; if (*p > p[2] + smax) *p = p[2] + smax; }
    }
    for (k = 0; k < n; k++) { float C[3]; lire(H, O, G, P + 6 * k, C, Q + 3 * k); memcpy(P + 6 * k + 3, C, sizeof C); }
    for (i = 0; i < G * G * 3; i++) e += (double)E[i] * E[i];
    free(E); free(M); free(V); free(g);
    return (float)sqrt(e / (G * G * 3));
}
