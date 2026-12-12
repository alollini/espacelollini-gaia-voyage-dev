// Prototype (processeur) de fsDisque 0.8 : étoile vue de près, avec taches solaires, teinte rouge, couronne,
// protubérances, éjections de masse coronale et halo ; plus le reflet d'objectif (flare) de la passe finale.
// Usage : disque2 sortie.ppm largeur hauteur fraction temps taches rouge couronne lueur cellules limbe irreg r g b eclat flare bleu graine
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { float x, y, z; } f3;
static f3 v3(float x, float y, float z) { f3 r = {x, y, z}; return r; }
static f3 add(f3 a, f3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static f3 sub(f3 a, f3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static f3 mul(f3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static f3 mulv(f3 a, f3 b) { return v3(a.x * b.x, a.y * b.y, a.z * b.z); }
static float dot(f3 a, f3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static f3 cross(f3 a, f3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float len(f3 a) { return sqrtf(dot(a, a)); }
static f3 nrm(f3 a) { return mul(a, 1.0f / len(a)); }
static f3 mix3(f3 a, f3 b, float t) { return add(a, mul(sub(b, a), t)); }
static float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static float fractf(float x) { return x - floorf(x); }
static float doux(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }
static float hache3(f3 p) {
    p = v3(fractf(p.x * 0.3183099f + 0.71f) * 17.0f, fractf(p.y * 0.3183099f + 0.113f) * 17.0f, fractf(p.z * 0.3183099f + 0.419f) * 17.0f);
    return fractf(p.x * p.y * p.z * (p.x + p.y + p.z));
}
static float bruit3(f3 p) {
    f3 i = v3(floorf(p.x), floorf(p.y), floorf(p.z)), f = sub(p, i);
    f3 w = v3(f.x * f.x * (3 - 2 * f.x), f.y * f.y * (3 - 2 * f.y), f.z * f.z * (3 - 2 * f.z));
    float a = mixf(hache3(i), hache3(add(i, v3(1, 0, 0))), w.x);
    float b = mixf(hache3(add(i, v3(0, 1, 0))), hache3(add(i, v3(1, 1, 0))), w.x);
    float c = mixf(hache3(add(i, v3(0, 0, 1))), hache3(add(i, v3(1, 0, 1))), w.x);
    float d = mixf(hache3(add(i, v3(0, 1, 1))), hache3(add(i, v3(1, 1, 1))), w.x);
    return mixf(mixf(a, b, w.y), mixf(c, d, w.y), w.z);
}
static float fbm3(f3 p, int n) {
    float s = 0, a = 0.5f, t = 0;
    for (int i = 0; i < n; i++) { s += a * bruit3(p); t += a; p = add(mul(p, 2.03f), v3(1.7f, 9.2f, 3.1f)); a *= 0.5f; }
    return s / t;
}
static float cellules(f3 p, float t) {
    f3 i = v3(floorf(p.x), floorf(p.y), floorf(p.z)), f = sub(p, i);
    float dmin = 8;
    for (int z = -1; z <= 1; z++) for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        f3 g = v3(x, y, z);
        f3 h = v3(hache3(add(i, g)), hache3(add(add(i, g), v3(31.7f, 31.7f, 31.7f))), hache3(add(add(i, g), v3(71.3f, 71.3f, 71.3f))));
        f3 c = v3(g.x + 0.5f + 0.4f * sinf(t * (0.6f + h.x) + 6.2831853f * h.x),
                  g.y + 0.5f + 0.4f * sinf(t * (0.6f + h.y) + 6.2831853f * h.y),
                  g.z + 0.5f + 0.4f * sinf(t * (0.6f + h.z) + 6.2831853f * h.z));
        f3 dc = sub(c, f);
        float d2 = dot(dc, dc); if (d2 < dmin) dmin = d2;
    }
    return sqrtf(dmin);
}
static f3 rotY(f3 n, float a) { float c = cosf(a), s = sinf(a); return v3(c * n.x + s * n.z, n.y, -s * n.x + c * n.z); }

typedef struct { f3 c; f3 col; float eclat; float k, t, limbe, irr; float rot, taches, rouge, couronne; float graine, detail, lueur, palette, ech; } Disque;

// ---- même calcul que fsDisque (0.8)
static f3 disque(f3 v, float f, const Disque *d) {
    f3 c = d->c;
    float b = dot(v, c);
    if (b <= 0) return v3(0, 0, 0);
    float h2 = fmaxf(dot(c, c) - b * b, 0), h = sqrtf(h2);
    float pix = len(c) / f;
    f3 wb = sub(mul(v, b), c);
    f3 dirb = mul(wb, 1.0f / fmaxf(len(wb), 1e-6f));
    float t = d->t;
    int detail = (int)(d->detail + 0.5f);
    float bord = 1.0f + d->irr * (fbm3(add(mul(dirb, 2.5f), v3(t * 0.02f, t * 0.02f, t * 0.02f)), 3) - 0.5f);
    f3 L = v3(0, 0, 0);
    if (h < bord) {
        float tt = b - sqrtf(fmaxf(bord * bord - h2, 0));
        f3 n = nrm(sub(mul(v, tt), c));
        float mu = clampf(-dot(n, v), 0, 1);
        f3 m = rotY(n, d->rot);
        float k = d->k;
        float cel = cellules(mul(m, k), t * 0.25f);
        float gr = detail >= 1 ? fbm3(add(mul(m, k * 3.0f), v3(t * 0.04f, t * 0.04f, t * 0.04f)), 3) : 0.5f;
        float conv = clampf(1.15f - 1.1f * cel, 0, 1) * 0.75f + 0.45f * gr;
        float limb = fmaxf(1.0f - d->limbe * (1.0f - mu) - 0.2f * (1.0f - mu) * (1.0f - mu), 0.05f);
        float ctr = k < 3.0f ? 1.0f : 0.75f;
        float I = limb * (1.3f - ctr + ctr * conv);
        if (d->taches > 0.5f && detail >= 1) {                 // taches solaires : groupes épars, en deux ceintures
            float lat = fabsf(m.y);
            float ceinture = doux((lat - 0.05f) / 0.08f) * (1.0f - doux((lat - 0.40f) / 0.10f));
            float act = doux((fbm3(add(mul(m, 1.6f), v3(d->graine * 37.0f, 0, 0)), 2) - 0.48f) / 0.10f) * ceinture;
            float s = fbm3(add(mul(m, 9.0f), v3(0, d->graine * 13.0f, 0)), 3) * act;
            float pen = doux((s - 0.47f) / 0.04f);
            float omb = doux((s - 0.56f) / 0.03f);
            float fil = detail >= 2 ? 0.75f + 0.25f * bruit3(mul(m, 120.0f)) : 0.85f;
            I *= mixf(1.0f, mixf(0.55f * fil, 0.06f, omb), pen);
            float fac = doux((s - 0.36f) / 0.08f) * (1.0f - pen) * (1.0f - mu);   // facules près du bord
            I *= 1.0f + 0.8f * fac;
        }
        f3 col = mul(d->col, I);
        if (d->rouge > 0) {                                     // palette rouge (vues du SDO à 30,4 nm)
            float fl = detail >= 2 ? (1.0f - fabsf(2.0f * fbm3(add(mul(m, 5.0f), v3(t * 0.01f, 0, 0)), 3) - 1.0f))
                                     * doux((fbm3(add(mul(m, 1.3f), v3(7.0f, d->graine * 3.0f, 0)), 2) - 0.52f) / 0.08f) : 0.0f;
            float mo = detail >= 2 ? 0.80f + 0.40f * fbm3(add(mul(m, 14.0f), v3(0, 0, t * 0.03f)), 2) : 1.0f;   // marbrures
            float pl = detail >= 1 ? doux((fbm3(add(mul(m, 2.2f), v3(0, d->graine * 11.0f, 0)), 2) - 0.55f) / 0.12f) : 0.0f;
            float J;
            f3 sombre, orange, jaune;
            if (d->palette > 0.5f) {                                // soleil : orangé, granulation et taches
                J = I * 0.85f * (1.0f + 0.5f * pl);
                sombre = v3(0.40f, 0.10f, 0.0f); orange = v3(1.0f, 0.55f, 0.10f); jaune = v3(1.0f, 0.92f, 0.62f);
            } else {                                                // rouge : marbrures, filaments sombres, plages vives
                J = (0.30f + 0.32f * I) * mo * (1.0f + 0.9f * pl) * (1.0f - 0.45f * doux((fl - 0.90f) / 0.05f));
                sombre = v3(0.20f, 0.008f, 0.0f); orange = v3(0.95f, 0.10f, 0.005f); jaune = v3(1.0f, 0.45f, 0.12f);
            }
            f3 p = J < 0.6f ? mix3(sombre, orange, J / 0.6f) : mix3(orange, jaune, clampf((J - 0.6f) / 0.7f, 0, 1));
            col = mix3(col, mul(p, 1.25f), d->rouge);
        }
        L = mul(col, d->eclat * clampf((bord - h) / fmaxf(pix, 1e-5f), 0, 1));
    }
    float ex = fmaxf(h - bord, 0);
    float dehors = clampf((h - bord) / fmaxf(pix, 1e-5f) + 1.0f, 0, 1);
    // atmosphère (en rayons) et halo de l'objectif (en pixels de l'écran, à 1080 lignes) : un peu surexposé
    float epx = ex / fmaxf(pix, 1e-6f) / d->ech;
    f3 ch = mix3(d->col, v3(1, 1, 1), 0.35f);                // halo : couleur un peu adoucie (sinon tout vire au rouge)
    L = add(L, mul(ch, d->eclat * (0.25f * expf(-ex / 0.05f) + d->lueur * (0.14f * expf(-epx / 28.0f) + 0.03f * expf(-epx / 140.0f))) * dehors));
    if (detail >= 1 && d->couronne > 0) {
        f3 e1 = nrm(cross(v3(0, 1, 0), c)), e2 = cross(nrm(c), e1);
        float alpha = atan2f(dot(dirb, e2), dot(dirb, e1));
        f3 m3 = rotY(dirb, d->rot);
        float ray = fbm3(add(mul(m3, 4.0f), v3(0, t * 0.01f, 0)), 3);
        L = add(L, mul(ch, d->eclat * d->couronne * (0.5f + ray) * expf(-ex / 0.35f) * expf(-epx / 400.0f) * 0.06f * dehors));
        if (detail >= 2 && ex < 0.6f) {                         // protubérances
            float act = doux((fbm3(add(mul(m3, 1.7f), v3(d->graine * 5.0f, 0, 0)), 2) - 0.50f) / 0.08f);
            if (act > 0.001f) {
                f3 q = add(mul(m3, 6.0f), v3(0, 0, ex * 9.0f - t * 0.06f));
                float cr = 1.0f - fabsf(2.0f * fbm3(q, 4) - 1.0f);
                float pr = powf(cr, 8.0f) * expf(-ex / 0.10f) * act;
                f3 cp = mix3(d->col, v3(1.0f, 0.30f, 0.12f), 0.6f);
                L = add(L, mul(cp, d->eclat * pr * 1.5f * d->couronne * dehors));
            }
        }
        if (detail >= 2) {                                      // éjection de masse coronale
            float cyc = (t + d->graine * 40.0f) / 40.0f;
            float ph = fractf(cyc);
            if (ph < 0.6f) {
                float a0 = 6.2831853f * fractf(sinf(floorf(cyc) * 12.9898f + d->graine * 78.233f) * 43758.5453f);
                float da = alpha - a0; da = da - 6.2831853f * floorf(da / 6.2831853f + 0.5f);
                float s = ph / 0.6f;
                float rf = 1.0f + 3.0f * powf(s, 0.7f);
                float rr = 1.0f + ex;
                float ep = 0.04f + 0.12f * s;
                float coq = expf(-(rr - rf) * (rr - rf) / ep) * expf(-da * da / (0.18f + 0.25f * s));
                float tex = 0.5f + 0.9f * (1.0f - fabsf(2.0f * fbm3(add(mul(m3, 5.0f), v3(s * 2.0f, 0, 0)), 3) - 1.0f));
                float rem = (rr < rf ? 0.25f * expf(-da * da / 0.3f) * doux((rr - 1.0f) / 0.3f) : 0.0f);
                f3 cc = mix3(d->col, v3(1.0f, 0.55f, 0.35f), 0.3f);
                L = add(L, mul(cc, d->eclat * (coq * tex + rem) * (1.0f - s) * (1.0f - s) * 0.55f * d->couronne * dehors));
            }
        }
    }
    return L;
}

// ---- reflet d'objectif (passe finale) : coeur, rayons, traînée horizontale, fantômes
static f3 reflet(float x, float y, float W, float H, float cx, float cy, float I, float taille, f3 col, float angle, float pr, float lg) {
    if (I <= 0) return v3(0, 0, 0);
    float dx = x - cx, dy = y - cy, r = sqrtf(dx * dx + dy * dy), s = taille;
    float g = expf(-r * r / (2.0f * s * s)) + 0.25f * expf(-r / (2.5f * s));
    float a = atan2f(dy, dx) - angle;
    float rayons = (powf(fabsf(cosf(2.0f * a)), 120.0f) + 0.35f * powf(fabsf(sinf(2.0f * a)), 160.0f)) * expf(-r / (9.0f * s * lg));
    float trainee = expf(-fabsf(dy) / (0.06f * s)) * expf(-fabsf(dx) / (14.0f * s * lg)) * 0.6f;
    float gh = 0;
    f3 tg = v3(0, 0, 0);
    float kk[3] = {0.45f, 0.8f, 1.35f}, rk[3] = {0.7f, 1.3f, 0.45f};
    f3 tk[3] = {v3(0.5f, 1.0f, 0.6f), v3(1.0f, 0.6f, 0.9f), v3(0.6f, 0.8f, 1.0f)};
    for (int i = 0; i < 3; i++) {
        float gx = W * 0.5f + (W * 0.5f - cx) * kk[i], gy = H * 0.5f + (H * 0.5f - cy) * kk[i];
        float dd = sqrtf((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (rk[i] * s * 2.0f);
        float disc = doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd);
        tg = add(tg, mul(tk[i], disc * 0.05f));
    }
    (void)gh;
    return add(mul(col, I * (g + pr * rayons + trainee)), mul(tg, I));
}

static float srgb(float x) { x = clampf(x, 0, 1); return x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f; }

int main(int argc, char **argv) {
    if (argc < 22) { fprintf(stderr, "arguments\n"); return 1; }
    int W = atoi(argv[2]), H = atoi(argv[3]);
    float frac = atof(argv[4]);
    Disque d;
    d.t = atof(argv[5]); d.taches = atof(argv[6]); d.rouge = atof(argv[7]); d.couronne = atof(argv[8]); d.lueur = atof(argv[9]);
    d.k = atof(argv[10]); d.limbe = atof(argv[11]); d.irr = atof(argv[12]);
    d.col = v3(atof(argv[13]), atof(argv[14]), atof(argv[15])); d.eclat = atof(argv[16]);
    float flare = atof(argv[17]), bleu = atof(argv[18]); d.graine = atof(argv[19]);
    float detail = atof(argv[20]); d.detail = detail;
    float fond = atof(argv[21]); d.palette = argc > 22 ? atof(argv[22]) : 0; d.ech = H / 1080.0f;
    d.rot = d.t * 0.01f;
    float f = W * 0.5f / tanf(30.0f * (float)M_PI / 180);
    float th = frac * 60.0f * (float)M_PI / 180 * 0.5f;      // demi-angle du disque
    float dist = 1.0f / sinf(th);
    d.c = v3(0, 0, dist);
    FILE *o = fopen(argv[1], "wb"); fprintf(o, "P6 %d %d 255\n", W, H);
    unsigned char *lig = malloc(3 * W);
    srand(7);
    for (int j = 0; j < H; j++) {
        for (int i = 0; i < W; i++) {
            f3 v = nrm(v3((i + 0.5f - 0.5f * W) / f, -(j + 0.5f - 0.5f * H) / f, 1));
            f3 L = disque(v, f, &d);
            L = add(L, reflet(i + 0.5f, j + 0.5f, W, H, 0.5f * W, 0.5f * H, flare * (0.5f + bleu), W * 0.012f, mix3(d.col, v3(0.8f, 0.9f, 1.0f), 0.3f), 0.785f, 0.35f + 0.8f * bleu, 1.0f + 0.8f * bleu));
            // fond d'étoiles très simple
            float hs = hache3(v3(i * 0.37f, j * 0.61f, 3.3f));
            if (hs > 0.9985f) L = add(L, mul(v3(0.9f, 0.9f, 1.0f), fond * (hs - 0.9985f) * 600.0f));
            lig[3 * i] = (unsigned char)(255 * srgb(1 - expf(-L.x)) + 0.5f);
            lig[3 * i + 1] = (unsigned char)(255 * srgb(1 - expf(-L.y)) + 0.5f);
            lig[3 * i + 2] = (unsigned char)(255 * srgb(1 - expf(-L.z)) + 0.5f);
        }
        fwrite(lig, 3, W, o);
    }
    fclose(o);
    return 0;
}
