/* GaiaVoyage 0.14 — maquette sur processeur des aigrettes des taches (vsAigrette) : une étoile vue de loin, coeur et
   halos comme vsEtoile, croix A puis Roman C comme vsAigrette 0.14 (croix de proximité sous 30 AL, réglée sur le halo
   visible ; passage à Roman C de 0,5 AL à 500 UA ; rotation de Roman C). Mêmes réglages que reglages.txt
   (luminosité 6), à 1 080 lignes. Courbe finale : gamma sur la luminance, 1 - exp(-x), sRGB.
   usage : prototype_croix sortie.ppm taille M rayon_Rsol distance_pc vise(0/1) r g b vr vg vb
           (r g b : couleur de l'étoile ; vr vg vb : teinte vive des halos) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static float doux(float x) { x = x < 0 ? 0 : (x > 1 ? 1 : x); return x * x * (3 - 2 * x); }
static float srgb(float x) { return x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f; }

#define PC_30AL 9.1980f
#define PC_05AL 0.15330f
static float morph_roman(float d) { return doux(log10f(PC_05AL / fmaxf(d, 1e-9f)) / 1.8010300f); }
static float rot_roman(float d) { return 0.22f * log10f(1.0f + d * (206264.8f / 500.0f)); }

int main(int argc, char **argv) {
    if (argc < 13) { fprintf(stderr, "usage : prototype_croix sortie.ppm taille M rayon dist_pc vise r g b vr vg vb\n"); return 1; }
    int N = atoi(argv[2]);
    float M = atof(argv[3]), Rs = atof(argv[4]), dist = atof(argv[5]);
    int vise = atoi(argv[6]);
    float col[3] = {atof(argv[7]), atof(argv[8]), atof(argv[9])}, viv[3] = {atof(argv[10]), atof(argv[11]), atof(argv[12])};
    /* réglages (reglages.txt), niveau de luminosité 6, 1 080 lignes */
    float gamma = powf(0.97f, 6), seuilLin = powf(0.001f, 1 / gamma);
    float var0 = 0.605f * 0.605f + 1.0f / 12, expo = 0.001f * 2 * (float)M_PI * var0 / powf(10, -4) * powf(1.25f, 6);
    float h1p = 0.040f, h1v = 3.6f * 3.6f, h2p = 0.0060f, h2v = 16.8f * 16.8f;
    float aig = 0.002f, aigL = 14, aigM = 0, ang0 = 45 * (float)M_PI / 180;
    /* evaluer */
    float flux0 = powf(10, -0.4f * M) * 100 / (dist * dist), mapp = -2.5f * log10f(flux0), flux = flux0 * expo;
    float fs = seuilLin * 2 * (float)M_PI * var0;
    if (flux > fs) flux *= powf(flux / fs, 0.06f);
    if (vise && (flux > 100 || dist < PC_05AL) && flux > 400) flux = 400 * (1 + 0.25f * logf(flux / 400));
    flux = fminf(flux, 3e4f);
    float D = fminf(5.0f, 3 * 0.3066f * cbrtf(Rs) / dist), v0 = var0 + D * D * 0.0625f;
    float g = fminf(fmaxf(powf(10, 0.4f * (3 - M) * 0.35f), 1), 8), l = sqrtf(g);
    float va = h1v * l, vb = h2v * l, w[3] = {flux * (1 - h1p - h2p), flux * h1p * g, flux * h2p * g};
    float exces = aigM - mapp, taille = doux((exces - 4) / 6);
    float ch[3];
    for (int c = 0; c < 3; c++) ch[c] = col[c] * (1 - taille) + viv[c] * taille;
    /* vsAigrette 0.14 : 8 droites */
    float ax[8], vl8[8], vc8[8], w8[8];
    int n8 = 0;
    float forceM = doux(exces / 2), forceD = doux((PC_30AL - dist) / (0.2f * PC_30AL));
    float m = doux((exces - 6) / 4) * (1 - forceD) + morph_roman(dist) * forceD;
    for (int k = 0; k < 8; k++) {
        if (forceM <= 0 && forceD <= 0) break;
        float part = k < 2 ? 1 - m : 0.55f * m;
        if (part <= 0.002f) continue;
        float s1 = seuilLin, s = s1 * 0.2f;
        float vc = (k < 2 ? 0.36f : 0.22f) + v0, lg = k < 2 ? 1.0f : 1.25f;
        float Ls = fminf(aigL * (1 + 0.25f * exces), 150) * lg, vl = Ls * Ls + v0;
        float ww = flux * aig * forceM * part * 1.4f;
        float pic = ww / (2 * (float)M_PI * sqrtf(vl * vc)), s4 = 4 * s1;
        float xm = pic > s4 ? sqrtf(2 * vl * logf(pic / s4)) : 0;
        if (forceD > 0) {
            float vA = v0 + va, vB = v0 + vb, pa = w[1] / (2 * (float)M_PI * vA), pb = w[2] / (2 * (float)M_PI * vB);
            float rh = 2 * sqrtf(v0);
            if (pa > s4) rh = fmaxf(rh, sqrtf(2 * vA * logf(pa / s4)));
            if (pb > s4) rh = fmaxf(rh, sqrtf(2 * vB * logf(pb / s4)));
            float gg = doux(log10f(PC_30AL / dist) / 1.7781513f);
            float b = doux((7.5f - mapp) / 3.5f);
            float Q0 = 1 + (50 + 150 * gg) * (0.25f + 0.75f * b), xd = fmaxf(rh * (1.4f + 1.2f * gg), (12 + 50 * gg) * b) * lg;
            float vld = xd * xd / (2 * logf(Q0 / 4)), picd = Q0 * s1 * forceD * part;
            float xdn = picd > s4 ? sqrtf(2 * vld * logf(picd / s4)) : 0;
            if (xdn > xm) { vl = vld; pic = picd; ww = pic * 2 * (float)M_PI * sqrtf(vl * vc); }
        }
        if (pic <= s) continue;
        float an;
        if (k < 2) an = ang0 + k * 0.5f * (float)M_PI;
        else {
            int q = k - 2;
            const float axe[3] = {90, 30, 150};
            an = ang0 - 0.25f * (float)M_PI + (axe[q / 2] + ((q & 1) ? 12.5f : -12.5f)) * (float)M_PI / 180 + rot_roman(dist);
        }
        ax[n8] = an; vl8[n8] = vl; vc8[n8] = vc; w8[n8] = ww; n8++;
    }
    unsigned char *img = malloc(3 * N * N);
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            float x = i + 0.5f - 0.5f * N, y = j + 0.5f - 0.5f * N, r2 = x * x + y * y, L[3];
            float coeur = w[0] * expf(-0.5f * r2 / v0) / (2 * (float)M_PI * v0);
            float halo = w[1] * expf(-0.5f * r2 / (v0 + va)) / (2 * (float)M_PI * (v0 + va))
                       + w[2] * expf(-0.5f * r2 / (v0 + vb)) / (2 * (float)M_PI * (v0 + vb));
            float sp = 0;
            for (int k = 0; k < n8; k++) {
                float ca = cosf(ax[k]), sa = sinf(ax[k]), le = x * ca + y * sa, tr = -x * sa + y * ca;
                sp += w8[k] * expf(-0.5f * (le * le / vl8[k] + tr * tr / vc8[k])) / (2 * (float)M_PI * sqrtf(vl8[k] * vc8[k]));
            }
            for (int c = 0; c < 3; c++) L[c] = col[c] * coeur + ch[c] * (halo + sp);
            float lum = 0.2126f * L[0] + 0.7152f * L[1] + 0.0722f * L[2];
            float f = lum > 1e-20f ? powf(lum, gamma - 1) : 0;
            for (int c = 0; c < 3; c++) img[3 * (j * N + i) + c] = (unsigned char)(255 * srgb(1 - expf(-L[c] * f)) + 0.5f);
        }
    FILE *fo = fopen(argv[1], "wb");
    fprintf(fo, "P6 %d %d 255\n", N, N); fwrite(img, 3, N * N, fo); fclose(fo);
    fprintf(stderr, "dist %.4f pc  mapp %.2f  flux %.1f  aigrettes %d  morph %.2f  rotation %.1f deg\n",
            dist, mapp, flux, n8, m, rot_roman(dist) * 57.29578f);
    return 0;
}
