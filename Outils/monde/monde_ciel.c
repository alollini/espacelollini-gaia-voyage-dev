/* Monde calculé, prototype du 26 déc. 2026 (docs/manual.txt § 12) : la carte du ciel calculee (modele de galaxie + bruit fractal), sans donnees */
#include "noyau.h"
#include "maths.h"
#include <stdlib.h>
/* la meme racine partout (m_sqrt prend l'instruction du processeur sur x86) : estimation puis 3 pas de Newton */
static float w_sqrt(float x) { union { float f; u32 u; } v; float y; if (x <= 0.f) return 0.f; v.f = x; v.u = 0x5f3759dfu - (v.u >> 1); y = v.f;
    y = y * (1.5f - .5f * x * y * y); y = y * (1.5f - .5f * x * y * y); y = y * (1.5f - .5f * x * y * y); return x * y; }
#define m_sqrt w_sqrt
#include <string.h>
#define NT 128                                  /* tuile de bruit : 128^3 octets, periodique */
static signed char *tuile;
static u32 hache(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static int octet_hasard(u32 g, int x, int y, int z) { return (int)(hache(g ^ (u32)(x + 131 * (y + 137 * z))) & 255) - 128; }
/* bruit de valeur fractal : 6 octaves de 4 a 128 cases par tuile, amplitude x 0,79 par octave (pente -11/3) ; tout en entiers */
static void faire_tuile(u32 graine) {
    static short t[NT * NT * NT];
    int o, x, y, z, amp = 256;
    memset(t, 0, sizeof t);
    for (o = 2; o <= 6; o++) {                     /* 4, 8, 16, 32, 64 noeuds */
        int n = 1 << o, pas = NT / n;
        static signed char g[65][65][65];
        for (z = 0; z <= n; z++) for (y = 0; y <= n; y++) for (x = 0; x <= n; x++)
            g[z][y][x] = (signed char)octet_hasard(graine + (u32)o * 7919u, x % n, y % n, z % n);
        for (z = 0; z < NT; z++) for (y = 0; y < NT; y++) for (x = 0; x < NT; x++) {
            int X = x / pas, Y = y / pas, Z = z / pas, fx = (x % pas) * 256 / pas, fy = (y % pas) * 256 / pas, fz = (z % pas) * 256 / pas;
            int a, b, c, d, e, f, v;
            fx = fx * fx * (768 - 2 * fx) >> 16; fy = fy * fy * (768 - 2 * fy) >> 16; fz = fz * fz * (768 - 2 * fz) >> 16;
            a = g[Z][Y][X] * (256 - fx) + g[Z][Y][X + 1] * fx; b = g[Z][Y + 1][X] * (256 - fx) + g[Z][Y + 1][X + 1] * fx;
            c = g[Z + 1][Y][X] * (256 - fx) + g[Z + 1][Y][X + 1] * fx; d = g[Z + 1][Y + 1][X] * (256 - fx) + g[Z + 1][Y + 1][X + 1] * fx;
            e = (a * (256 - fy) + b * fy) >> 8; f = (c * (256 - fy) + d * fy) >> 8;
            v = (e * (256 - fz) + f * fz) >> 16;
            t[z * NT * NT + y * NT + x] += (short)(v * amp >> 8);
        }
        amp = amp * 202 >> 8;
    }
    { double s = 0, k; long i; for (i = 0; i < NT * NT * NT; i++) s += (double)t[i] * t[i];
      k = 32.0 / __builtin_sqrt(s / (NT * NT * NT));       /* ecart type 32 (a passer en entiers) */
      for (i = 0; i < NT * NT * NT; i++) { double v = t[i] * k; tuile[i] = (signed char)(v > 127 ? 127 : v < -127 ? -127 : v); } }
}
static float bruit(float x, float y, float z) {   /* trilineaire, rend un nombre d'ecart type 1 environ */
    int X = (int)(x * 256.f + 1e6f * 0 + 8388608.f * 16), Y = (int)(y * 256.f + 8388608.f * 16), Z = (int)(z * 256.f + 8388608.f * 16);
    int fx = X & 255, fy = Y & 255, fz = Z & 255, a, b, c, d;
    const signed char *p; int x1;
    X = (X >> 8) & (NT - 1); Y = (Y >> 8) & (NT - 1); Z = (Z >> 8) & (NT - 1); x1 = (X + 1) & (NT - 1);
    p = tuile + (Z * NT + Y) * NT; a = p[X] * (256 - fx) + p[x1] * fx;
    p = tuile + (Z * NT + ((Y + 1) & (NT - 1))) * NT; b = p[X] * (256 - fx) + p[x1] * fx;
    Z = (Z + 1) & (NT - 1);
    p = tuile + (Z * NT + Y) * NT; c = p[X] * (256 - fx) + p[x1] * fx;
    p = tuile + (Z * NT + ((Y + 1) & (NT - 1))) * NT; d = p[X] * (256 - fx) + p[x1] * fx;
    a = (a * (256 - fy) + b * fy) >> 8; c = (c * (256 - fy) + d * fy) >> 8;
    return (float)((a * (256 - fz) + c * fz) >> 8) * (1.f / 8192.f);
}
/* parametres (ajustes sur le vrai ciel par ajuster.py) */
enum { P_JMINCE, P_HMINCE, P_LMINCE, P_JJEUNE, P_HJEUNE, P_JBULBE, P_ABULBE, P_CBULBE, P_KAPPA, P_HPOUS, P_LPOUS, P_SIG, P_ECH, P_BRAS, P_JHALO, P_SOLZ, P_SIG2, P_CVR, P_CVB, P_CBR, P_CBB, P_KR, P_KB, P_FILA, P_LOIN, P_N };
static float expneg[4096];                         /* e^-t, t de 0 a 16 */
static float en(float t) { return t >= 15.99f ? 0.f : expneg[(int)(t * 256.f)]; }
static float sech2(float t) { float a = en(m_abs(t)), b = 1.f + a * a; return 4.f * a * a / (b * b); }
/* bras : 4 spirales logarithmiques de 12,5 degres ; rend 0 a 1 */
static float bras(float x, float y, float R) {
    float a = m_atan2(y, x) - m_log2(R * (1.f / 8200.f)) * 0.6931f / 0.2217f, c = m_cos(4.f * a + 2.2f);
    c = 0.5f + 0.5f * c; return c * c;
}
void monde_carte(const float *P, int W, int H, u32 graine, const float *guide, int gw, int gh, float *out) {
    enum { NS = 26 };
    int u, v, k, c, i;
    float kc[3] = {P[P_KR], 1.f, P[P_KB]}, cj[3] = {P[P_CVR] * .9f, 1.f, P[P_CVB] * 1.12f}, cb[3] = {P[P_CBR], 1.f, P[P_CBB]};
    float s[NS], ds[NS];
    (void)guide; (void)gw; (void)gh;
    if (!tuile) { tuile = malloc(NT * NT * NT); for (i = 0; i < 4096; i++) expneg[i] = m_exp(-(i + .5f) / 256.f); faire_tuile(graine); }
    { float a = 70.f, q = m_pow(22000.f / 70.f, 1.f / (NS - 1)); for (k = 0; k < NS; k++) { s[k] = a; ds[k] = a * (q - 1.f / q) * .5f; a *= q; } ds[0] += 60.f; }
    #pragma omp parallel for private(u,k,c)
    for (v = 0; v < H; v++) for (u = 0; u < W; u++) {
        float cv[3] = {1.f, 1.f, 1.f}, l = M_PI_F * (1.f - 2.f * (u + .5f) / W), b = M_PI_F * (.5f - (v + .5f) / H);
        float cbv = m_cos(b), dx = cbv * m_cos(l), dy = cbv * m_sin(l), dz = m_sin(b), tau = 0, I[3] = {0, 0, 0};
        for (k = 0; k < NS; k++) {
            float x = s[k] * dx - 8200.f, y = s[k] * dy, z = s[k] * dz + P[P_SOLZ], R = m_sqrt(x * x + y * y), az = m_abs(z);
            float jm, jj, jb, br, dt, n1, n2, e;
            if (az > 4000.f && s[k] > 4000.f) break;
            br = R > 500.f ? bras(x, y, R) : 0.f;
            jm = P[P_JMINCE] * en(R / P[P_LMINCE]) * (R > 12000.f ? en((R - 12000.f) / 900.f) : 1.f) * sech2(z / (2.f * P[P_HMINCE]) ) + P[P_JHALO] * en(R / 3000.f) * en(az / 900.f);
            jj = P[P_JJEUNE] * en(R / 3500.f) * (R > 12500.f ? en((R - 12500.f) / 900.f) : 1.f) * sech2(z / P[P_HJEUNE]) * (0.35f + 1.9f * br) * (R < 3000.f ? (R / 3000.f) * (R / 3000.f) : 1.f);
            { float xb = x * 0.891f - y * 0.454f, yb = x * 0.454f + y * 0.891f, q;      /* barre a 27 degres */
              q = m_sqrt(xb * xb + (yb * yb) * 5.f + (z * z) / (P[P_CBULBE] * P[P_CBULBE])) / P[P_ABULBE]; jb = P[P_JBULBE] * en(q); }
            e = P[P_ECH];                                          /* taille d'une tuile (pc) : deux lectures, grande et petite echelle */
            n1 = bruit((x + 31.f) * NT / e, (y + 77.f) * NT / e, (z * 1.5f + 11.f) * NT / e);
            n2 = bruit((y + 5.f) * NT / (e * .137f), (x + 3.f) * NT / (e * .137f), (z * 1.2f + 7.f) * NT / (e * .137f));
            { float n3 = 1.f - 1.25f * m_abs(n2), n, g = .5f * (P[P_SIG] * P[P_SIG] + P[P_SIG2] * P[P_SIG2]);      /* log-normale, moyenne 1 ; n3 : filaments */
              n = P[P_SIG] * n1 + P[P_SIG2] * ((1.f - P[P_FILA]) * n2 + P[P_FILA] * n3) - g; n = n > 3.f ? 3.f : n;
              dt = P[P_KAPPA] * en(R / P[P_LPOUS]) * sech2(z / P[P_HPOUS]) * (0.45f + P[P_BRAS] * br) * m_exp2(n * 1.4427f) * ds[k] * .001f;
              if (R < 3000.f) dt *= .35f + .65f * (R / 3000.f); }
            tau += .5f * dt;
            jj *= m_exp2(.8f * n1 - .4f);
            { float w = s[k] * s[k]; w = w / (w + P[P_LOIN] * P[P_LOIN]); jm *= w; jj *= w; }      /* les etoiles proches sont dessinees une a une */
            { float w = s[k] / (s[k] + 1800.f); cv[0] = P[P_CVR] * (.60f + 1.55f * w); cv[2] = P[P_CVB] * (1.08f - .42f * w); }   /* au loin, il reste surtout des geantes rouges */
            for (c = 0; c < 3; c++) I[c] += (jm * cv[c] + (jj > 0 ? jj : 0) * cj[c] + jb * cb[c]) * en(tau * kc[c]) * ds[k] * .001f;
            tau += .5f * dt;
        }
        for (c = 0; c < 3; c++) out[(v * W + u) * 3 + c] = I[c];
    }
}
