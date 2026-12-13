// Prototype 0.13 (processeur, maquettes envoyées à Alex) : aigrettes A -> C -> rayons divins / couronne selon la couleur, halos saturés,
// reflet anamorphique. Mêmes calculs que ceux qui iront dans le shader.
// Reprend le calcul de fsDisque (Outils/prototype_etoile.c) et du reflet d'objectif de la passe finale ;
// ajoute les nouvelles aigrettes effilées qui partent du bord, les rayons divins et la couronne d'éclipse.
// Usage : maquette sortie.ppm W H rpx temps petit proche
//   rpx    rayon apparent du disque (px, à 1080 lignes)
//   petit  aigrettes de l'étoile encore petite : 0 actuel, 1 croix 4 branches, 2 Webb 6+2, 3 Roman 12
//   proche tout près : 0 actuel, 1 aigrettes depuis le bord, 2 rayons divins, 3 couronne d'éclipse
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { float x, y, z; } f3;
static f3 v3(float x, float y, float z) { f3 r = {x, y, z}; return r; }
static f3 add(f3 a, f3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static f3 sub(f3 a, f3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static f3 mul(f3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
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

typedef struct { f3 c; f3 col; float eclat; float k, t, limbe, irr; float rot, couronne; float graine, detail, lueur, ech; float sat; f3 vive; } Disque;
// 0.13 : couleur saturée (S = 0 : blanc pur ; 1 : la couleur de l'étoile ; plus : au-delà), luminance gardée à 1
static f3 couleur_sat(f3 c, float S) {
    float l = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
    f3 d = v3(fmaxf(l + S * (c.x - l), 0), fmaxf(l + S * (c.y - l), 0), fmaxf(l + S * (c.z - l), 0));
    float m = 0.2126f * d.x + 0.7152f * d.y + 0.0722f * d.z;
    return mul(d, 1.0f / fmaxf(m, 1e-4f));
}

// ---- même calcul que fsDisque (0.12), sans les palettes rouge et taches (étoile bleue)
static f3 disque(f3 v, float f, const Disque *d, float *dehors_sortie) {
    f3 c = d->c;
    *dehors_sortie = 1;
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
        L = mul(d->col, I * d->eclat * clampf((bord - h) / fmaxf(pix, 1e-5f), 0, 1));
    }
    float ex = fmaxf(h - bord, 0);
    float dehors = clampf((h - bord) / fmaxf(pix, 1e-5f) + 1.0f, 0, 1);
    *dehors_sortie = dehors;
    float epx = ex / fmaxf(pix, 1e-6f) / d->ech;
    // 0.13 : halo blanc près du bord, de plus en plus saturé vers l'extérieur (d->sat : type d'étoile et taille apparente)
    f3 ch = mix3(mix3(d->col, v3(1, 1, 1), 0.35f), d->vive, d->sat * (0.35f + 0.65f * doux(epx / 90.0f)));
    L = add(L, mul(ch, d->eclat * (0.25f * expf(-ex / 0.05f) + d->lueur * (0.14f * expf(-epx / 28.0f) + 0.03f * expf(-epx / 140.0f))) * dehors));
    if (detail >= 1 && d->couronne > 0) {
        f3 e1 = nrm(cross(v3(0, 1, 0), c)), e2 = cross(nrm(c), e1);
        float alpha = atan2f(dot(dirb, e2), dot(dirb, e1));
        f3 m3 = rotY(dirb, d->rot);
        float ray = fbm3(add(mul(m3, 4.0f), v3(0, t * 0.01f, 0)), 3);
        L = add(L, mul(ch, d->eclat * d->couronne * (0.5f + ray) * expf(-ex / 0.35f) * expf(-epx / 400.0f) * 0.06f * dehors));
        if (detail >= 2 && ex < 0.6f) {
            float act = doux((fbm3(add(mul(m3, 1.7f), v3(d->graine * 5.0f, 0, 0)), 2) - 0.50f) / 0.08f);
            if (act > 0.001f) {
                f3 q = add(mul(m3, 6.0f), v3(0, 0, ex * 9.0f - t * 0.06f));
                float cr = 1.0f - fabsf(2.0f * fbm3(q, 4) - 1.0f);
                float pr = powf(cr, 8.0f) * expf(-ex / 0.10f) * act;
                f3 cp = mix3(d->col, v3(1.0f, 0.30f, 0.12f), 0.6f);
                L = add(L, mul(cp, d->eclat * pr * 1.5f * d->couronne * dehors));
            }
        }
        if (detail >= 2) {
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

// ---- reflet d'objectif actuel (passe finale 0.12) : coeur, rayons en croix, traînée, fantômes
static float h2(int i, int j) {
    unsigned h = (unsigned)i * 374761393u + (unsigned)j * 668265263u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return (float)(h & 0xFFFFFF) / 16777215.0f;
}
static float bruit_ang(float u, float v, int N) {
    float fu0 = floorf(u), fv0 = floorf(v);
    int i0 = (int)fu0, j0 = (int)fv0;
    float fu = u - fu0, fv = v - fv0;
    fu = fu * fu * (3 - 2 * fu); fv = fv * fv * (3 - 2 * fv);
    int ia = ((i0 % N) + N) % N, ib = (ia + 1) % N;
    float a = h2(ia, j0), b = h2(ib, j0), c = h2(ia, j0 + 1), d = h2(ib, j0 + 1);
    return mixf(mixf(a, b, fu), mixf(c, d, fu), fv);
}

// ---- rayons divins : beaucoup de rayons tout autour du bord, de longueurs inégales, qui naissent et s'éteignent
static float rayons_divins(float dx, float dy, float R, float t, float e) {
    float r = sqrtf(dx * dx + dy * dy), x = r - R;
    if (x <= -1.0f * e) return 0;
    float u = atan2f(dy, dx) * (0.5f / (float)M_PI) + 0.5f + t * 0.0015f;   // tour très lent
    float n1 = bruit_ang(u * 56.0f, t * 0.10f, 56);                        // rayons principaux
    float n2 = bruit_ang(u * 128.0f, t * 0.17f + 40.0f, 128);              // rayons fins
    float n3 = bruit_ang(u * 300.0f, t * 0.25f + 90.0f, 300);              // filaments
    float A = 0.75f * doux((n1 - 0.50f) / 0.45f) + 0.35f * doux((n2 - 0.60f) / 0.40f) + 0.12f * powf(n3, 4.0f) + 0.06f;
    float nl = bruit_ang(u * 18.0f, t * 0.05f + 7.0f, 18);
    float lo = R * (0.10f + 0.85f * nl * nl) + 22.0f * e;                 // longueurs très inégales
    float xx = fmaxf(x, 0);
    return A * expf(-xx / lo) * (R / fmaxf(r, R)) * doux((x + 1.0f * e) / (4.0f * e));
}

// ---- couronne d'éclipse : jets (streamers) effilés, fines stries, lumière nacrée qui décroît vite
static float couronne_eclipse(float dx, float dy, float R, float t, float e) {
    float r = sqrtf(dx * dx + dy * dy), x = (r - R) / R;
    if (x <= -1.0f * e / R) return 0;
    float xx = fmaxf(x, 0);
    float th = atan2f(dy, dx);
    float u = th * (0.5f / (float)M_PI) + 0.5f;
    float fines = 0.65f + 0.7f * bruit_ang(u * 360.0f, xx * 1.5f + t * 0.02f, 360);   // fines stries partout
    float base = powf(1 + xx, -5.0f);                   // couronne intérieure : vive au bord, s'éteint vite
    float jets = 0;
    for (int k = 0; k < 6; k++) {                       // jets en casque : pétales larges au pied, pointus au bout
        float tk = 6.2831853f * h2(k, 71) + 0.02f * sinf(t * 0.03f + k);
        float wk = 0.20f + 0.22f * h2(k, 72), xk = 0.9f + 1.4f * h2(k, 73), ak = 0.5f + 0.7f * h2(k, 74);
        if (xx >= xk) continue;
        float q = 1 - xx / xk;
        float da = th - tk; da -= 6.2831853f * floorf(da / 6.2831853f + 0.5f);
        float sg = wk * powf(q, 0.9f) + 0.01f;
        jets += ak * expf(-0.5f * da * da / (sg * sg)) * powf(q, 1.6f) * expf(-xx / 0.9f);
    }
    float pole = 0;                                     // panaches fins et courts près de deux pôles opposés
    for (int k = 0; k < 2; k++) {
        float da = th - (1.2f + 3.14159265f * k); da -= 6.2831853f * floorf(da / 6.2831853f + 0.5f);
        pole += expf(-0.5f * da * da / (0.32f * 0.32f));
    }
    float stries = bruit_ang(u * 220.0f, t * 0.03f, 220);
    float panaches = pole * stries * stries * stries * expf(-xx / 0.35f);
    float I = 0.6f * base * fines + 1.1f * jets * fines + 0.9f * panaches;
    return I * doux((x * R + 1.0f * e) / (3.0f * e));
}

static float srgb(float x) { x = clampf(x, 0, 1); return x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f; }

// ---- fond : étoiles et un léger voile (déterministe)
static void fond(float *buf, int W, int H, float e) {
    srand(12345);
    for (int i = 0; i < W * H; i++) { buf[3 * i] = 0.0016f; buf[3 * i + 1] = 0.0018f; buf[3 * i + 2] = 0.0026f; }
    // voile rougeâtre (nébulosité H-alpha), très discret
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) {
        float x = (float)i / W, y = (float)j / H;
        float n = fbm3(v3(x * 3.0f * W / H, y * 3.0f, 1.7f), 4);
        float v = 0.010f * doux((n - 0.45f) / 0.25f) * doux((x - 0.45f) / 0.4f);
        buf[3 * (j * W + i)] += v; buf[3 * (j * W + i) + 1] += 0.15f * v; buf[3 * (j * W + i) + 2] += 0.2f * v;
    }
    int n = (int)(5200 * (W * (float)H) / (1920.0f * 1080.0f));
    for (int s = 0; s < n; s++) {
        float x = (rand() / (float)RAND_MAX) * W, y = (rand() / (float)RAND_MAX) * H;
        float u = rand() / (float)RAND_MAX;
        float fl = 0.35f * powf(u, 9.0f) + 0.035f * powf(u, 2.0f) + 0.004f;   // beaucoup de faibles, quelques vives
        float c = rand() / (float)RAND_MAX;
        f3 col = c < 0.25f ? v3(0.75f, 0.85f, 1.25f) : (c < 0.6f ? v3(1.0f, 0.97f, 0.92f) : (c < 0.85f ? v3(1.2f, 0.95f, 0.65f) : v3(1.35f, 0.75f, 0.45f)));
        float sg = 0.65f * e;
        int x0 = (int)floorf(x - 3 * sg - 1), x1 = (int)ceilf(x + 3 * sg + 1), y0 = (int)floorf(y - 3 * sg - 1), y1 = (int)ceilf(y + 3 * sg + 1);
        float k = fl * e * e / (2 * 3.1415926f * sg * sg) * 3.0f;
        for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) {
            if (i < 0 || j < 0 || i >= W || j >= H) continue;
            float ddx = i + 0.5f - x, ddy = j + 0.5f - y;
            float g = k * expf(-(ddx * ddx + ddy * ddy) / (2 * sg * sg));
            buf[3 * (j * W + i)] += g * col.x; buf[3 * (j * W + i) + 1] += g * col.y; buf[3 * (j * W + i) + 2] += g * col.z;
        }
    }
}


// ======================================================================= 0.13
// Taille apparente D : diamètre (px à 1 080 lignes) de la tache, puis du disque quand il prend le relais.
//   D < 6       croix A (4 branches à 45°), couleurs naturelles
//   6 à 24      la croix s'efface, Roman C (12 branches) apparaît ; la saturation monte jusqu'à 64 px
//   24 à 64     Roman C
//   64 à 160    Roman C s'efface ; rayons divins (bleues), couronne d'éclipse (rouges), mélange entre les deux
// Chroma selon B-V : 0 pour les blanches (B-V 0,32 à 0,45), 1 pour les bleues franches et les orangées/rouges.
static float chroma_bv(float bv) {
    float b = doux((0.32f - bv) / 0.57f), r = doux((bv - 0.40f) / 0.30f);
    return fmaxf(b, r);
}
// teinte vive (artistique) selon B-V : bleu profond, bleu clair, blanc, jaune, or, orangé, rouge profond ; luminance 1
static f3 teinte_vive(float bv) {
    static const float b[7] = {-0.30f, 0.00f, 0.36f, 0.65f, 1.00f, 1.40f, 1.90f};
    static const float c[7][3] = {{0.08f, 0.25f, 1.0f}, {0.30f, 0.55f, 1.0f}, {1, 1, 1}, {1.0f, 0.64f, 0.16f},
                                  {1.0f, 0.52f, 0.10f}, {1.0f, 0.30f, 0.05f}, {1.0f, 0.10f, 0.02f}};
    f3 r = v3(c[0][0], c[0][1], c[0][2]);
    for (int k = 0; k < 6; k++) if (bv > b[k]) {
        float t = clampf((bv - b[k]) / (b[k + 1] - b[k]), 0, 1);
        r = v3(mixf(c[k][0], c[k + 1][0], t), mixf(c[k][1], c[k + 1][1], t), mixf(c[k][2], c[k + 1][2], t));
    }
    float l = 0.2126f * r.x + 0.7152f * r.y + 0.0722f * r.z;
    return couleur_sat(mul(r, 1.0f / l), 1.0f + (bv < 0.36f ? 0.5f : 0.35f) * chroma_bv(bv));   // plus franche encore
}
// une aigrette effilée : part du bord (R0), large à la base (w0), pointue au bout (L)
static float effilee(float dx, float dy, float ang, float R0, float w0, float L, float e) {
    float ca = cosf(ang), sa = sinf(ang);
    float le = dx * ca + dy * sa, tr = -dx * sa + dy * ca;
    float sl = le - R0;
    if (sl < -2.0f * e) return 0;
    float t = fmaxf(sl, 0) / L;
    if (t >= 1) return 0;
    float w = w0 * powf(1 - t, 1.8f) + 0.55f * e;
    return expf(-0.5f * tr * tr / (w * w)) * (1 - t) * (1 - t) * (0.30f + 0.70f * expf(-t * 5.0f)) * doux((sl + 2.0f * e) / (5.0f * e));
}
static float croix_A(float dx, float dy, float R0, float w0, float L, float e) {
    float s = 0;
    for (int k = 0; k < 4; k++) s += effilee(dx, dy, (45.0f + 90.0f * k) * (float)M_PI / 180, R0, w0, L, e);
    return s;
}
static float rotation_roman = 0;              /* 0.14 : rotation de Roman C (radians), selon la distance */
static float roman_C(float dx, float dy, float R0, float w0, float L, float e) {
    float s = 0, ax[3] = {90, 30, 150};
    for (int k = 0; k < 6; k++) {
        float a = (ax[k / 2] + (k & 1 ? 12.5f : -12.5f)) * (float)M_PI / 180 + rotation_roman, lg = (k & 1) ? 1.0f : 0.9f;
        s += effilee(dx, dy, a, R0, w0, L * lg, e) + effilee(dx, dy, a + (float)M_PI, R0, w0, L * lg, e);
    }
    return s;
}
// rayons divins pour une graine (g) : bruit angulaire, longueurs inégales
static float divins_g(float u, float x, float R, float t, float e, float g) {
    float o = g * 37.0f;
    float n1 = bruit_ang(u * 56.0f + o, t * 0.10f + g * 11.0f, 56);
    float n2 = bruit_ang(u * 128.0f + o * 2.1f, t * 0.17f + 40.0f + g * 7.0f, 128);
    float n3 = bruit_ang(u * 300.0f + o * 4.3f, t * 0.25f + 90.0f, 300);
    float A = 0.75f * doux((n1 - 0.50f) / 0.45f) + 0.35f * doux((n2 - 0.60f) / 0.40f) + 0.12f * powf(n3, 4.0f) + 0.06f;
    float nl = bruit_ang(u * 18.0f + o * 0.7f, t * 0.05f + 7.0f + g * 3.0f, 18);
    float lo = R * (0.10f + 0.85f * nl * nl) + 22.0f * e;
    return A * expf(-x / lo);
}
// couronne d'éclipse pour une graine : jets en pétales, panaches, fines stries
static float couronne_g(float th, float u, float xx, float t, float g) {
    float fines = 0.65f + 0.7f * bruit_ang(u * 360.0f + g * 50.0f, xx * 1.5f + t * 0.02f, 360);
    float base = powf(1 + xx, -5.0f);
    float jets = 0;
    for (int k = 0; k < 6; k++) {
        int kk = k + (int)(g * 16.0f);
        float tk = 6.2831853f * h2(kk, 71), wk = 0.20f + 0.22f * h2(kk, 72), xk = 0.9f + 1.4f * h2(kk, 73), ak = 0.5f + 0.7f * h2(kk, 74);
        if (xx >= xk) continue;
        float q = 1 - xx / xk;
        float da = th - tk; da -= 6.2831853f * floorf(da / 6.2831853f + 0.5f);
        float sg = wk * powf(q, 0.9f) + 0.01f;
        jets += ak * expf(-0.5f * da * da / (sg * sg)) * powf(q, 1.6f) * expf(-xx / 0.9f);
    }
    float pole = 0, p0 = 1.2f + 6.2831853f * h2((int)(g * 16.0f), 75);
    for (int k = 0; k < 2; k++) {
        float da = th - (p0 + 3.14159265f * k); da -= 6.2831853f * floorf(da / 6.2831853f + 0.5f);
        pole += expf(-0.5f * da * da / (0.32f * 0.32f));
    }
    float stries = bruit_ang(u * 220.0f + g * 30.0f, t * 0.03f, 220);
    return 0.6f * base * fines + 1.1f * jets * fines + 0.9f * pole * stries * stries * stries * expf(-xx / 0.35f);
}
// trois pas de graines, fondu de 2,5 s toutes les 9 s (« kit » de 3 états qu'on enchaîne en fondu)
static void pas_graines(float t, float *g0, float *g1, float *f) {
    float T = 9.0f, k = floorf(t / T), ph = t / T - k;
    int i0 = ((int)k) % 3, i1 = (i0 + 1) % 3;
    float G[3] = {0.13f, 0.47f, 0.81f};
    *g0 = G[i0]; *g1 = G[i1];
    *f = doux((ph - (1.0f - 2.5f / T)) / (2.5f / T));
}
static f3 spectre(float h) {                  // h de 0 (rouge) à 1 (violet) : teinte pleine, luminance ramenée à 0,35
    float H6 = clampf(h, 0, 1) * 4.6f;                 // rouge -> jaune -> vert -> cyan -> bleu -> violet
    f3 c = v3(clampf(fabsf(H6 - 3.0f) - 1.0f, 0, 1), clampf(2.0f - fabsf(H6 - 2.0f), 0, 1), clampf(2.0f - fabsf(H6 - 4.0f), 0, 1));
    float l = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
    return mul(c, 0.35f / fmaxf(l, 0.08f));
}

int main(int argc, char **argv) {
    if (argc < 12) { fprintf(stderr, "usage : maquette2 sortie.ppm W H D_px temps bv r g b rayon style\n"); return 1; }
    int W = atoi(argv[2]), H = atoi(argv[3]);
    float Dpx = atof(argv[4]), t = atof(argv[5]), bv = atof(argv[6]);
    f3 col = v3(atof(argv[7]), atof(argv[8]), atof(argv[9]));
    float rayon = atof(argv[10]);
    int style = atoi(argv[11]);                // 0 = 0.12, 1 = 0.13, 2 = 0.14 (traînée du reflet, surface animée)
    float e = H / 1080.0f;
    float bleu = doux((0.55f - bv) / 0.55f), rouge = doux((bv - 1.25f) / 0.45f);
    float rb = 5.0f;                           // rayon de la tache (px à 1 080 lignes) quand l'étoile est lointaine
    float rpx = 0.5f * Dpx;                    // rayon du disque
    float D = fmaxf(Dpx, 2 * rb);              // taille apparente : la tache, puis le disque
    Disque d;
    d.t = t; d.couronne = rouge > 0 ? 0.8f : (bleu > 0.5f ? 0.4f : 0.7f); d.lueur = 1.0f + 0.6f * bleu;
    d.k = rayon > 300 ? 1.8f : (rayon > 15 ? 4 : 12); d.limbe = bv > 1.0f ? 0.62f : 0.45f;
    if (style >= 2) {                          /* 0.14 : motifs serrés et vifs (bleues), lents (rouges) ; rotation */
        float xs[5] = {-0.1f, 0.3f, 0.65f, 1.0f, 1.5f}, ks[5] = {22, 18, 12, 11, 10};
        float xv[5] = {0.0f, 0.3f, 0.65f, 1.0f, 1.5f}, vs[5] = {3.0f, 2.2f, 1.0f, 0.6f, 0.4f}, ws[5] = {0.05f, 0.04f, 0.025f, 0.015f, 0.008f};
        float kk = ks[4], vv = vs[4], ww = ws[4];
        for (int q = 4; q >= 0; q--) if (bv <= xs[q]) kk = ks[q];
        for (int q = 1; q < 5; q++) if (bv > xs[q - 1] && bv <= xs[q]) kk = ks[q - 1] + (ks[q] - ks[q - 1]) * (bv - xs[q - 1]) / (xs[q] - xs[q - 1]);
        for (int q = 4; q >= 0; q--) if (bv <= xv[q]) { vv = vs[q]; ww = ws[q]; }
        for (int q = 1; q < 5; q++) if (bv > xv[q - 1] && bv <= xv[q]) {
            float f = (bv - xv[q - 1]) / (xv[q] - xv[q - 1]);
            vv = vs[q - 1] + (vs[q] - vs[q - 1]) * f; ww = ws[q - 1] + (ws[q] - ws[q - 1]) * f;
        }
        int sg = rayon > 300;
        d.k = sg ? 1.8f : (rayon > 15 ? 4 + 5 * doux((0.55f - bv) / 0.55f) : kk);
        vv *= sg ? 1.5f : 1.0f; ww *= sg ? 0.3f : (rayon > 15 ? 0.5f : 1.0f);
        d.t = t * vv; d.rot = t * ww;
    }
    d.irr = rayon > 300 ? 0.07f : (rayon > 15 ? 0.02f : 0);
    d.col = col; d.eclat = bv < 0.3f ? 2.0f : (bv > 1.6f ? 0.9f : (bv > 1.3f ? 1.0f : 1.6f));
    d.graine = 0.37f; d.detail = 2; d.ech = e;
    if (style < 2) d.rot = t * 0.01f;
    float chro = chroma_bv(bv), taille = doux((D - 6.0f) / 58.0f);
    d.sat = style ? taille : 0.0f; d.vive = teinte_vive(bv);    // 0 : comme avant (couleur mêlée de blanc)
    float f = W * 0.5f / tanf(30.0f * (float)M_PI / 180);
    float R = rpx * e;
    float dist = 1.0f / sinf(atanf(fmaxf(R, 1e-3f) / f));
    d.c = v3(0, 0, dist);
    float ox = argc > 13 ? atof(argv[12]) : 0, oy = argc > 13 ? atof(argv[13]) : 0;
    rotation_roman = argc > 14 ? atof(argv[14]) : 0;          /* 0.14 : rotation de Roman C (radians) */
    float cx = (0.5f + ox) * W, cy = (0.5f + oy) * H;
    d.c = mul(nrm(v3((cx - 0.5f * W) / f, -(cy - 0.5f * H) / f, 1)), dist);
    float a = doux((rpx - 0.8f * rb) / (0.4f * rb));             // le disque prend le relais de la tache
    f3 cf = add(mul(col, 0.7f), mul(v3(0.8f, 0.9f, 1.0f), 0.3f));
    float Ifl = (0.25f + 0.6f * bleu) * a, sz = 0.012f * W;
    // poids des aigrettes et des effets de près
    float wA = 1 - doux((D - 6.0f) / 18.0f), wN = doux((D - 64.0f) / 96.0f), wC = (1 - wA) * (1 - wN);
    float wDiv = wN * (1 - doux((bv - 0.2f) / 1.0f)), wCou = wN * doux((bv - 0.2f) / 1.0f);   // bleues -> rayons, rouges -> couronne
    float w0 = fminf(fmaxf(1.3f, 0.22f * fmaxf(rpx, rb)), 18.0f) * e;
    float Lg = fminf((170.0f + 1.7f * fmaxf(rpx, rb)) * e, 0.95f * H);
    f3 csat = mix3(mix3(col, v3(1, 1, 1), 0.1f), teinte_vive(bv), style ? taille : 0.0f);   // aigrettes, rayons, couronne
    f3 cgold = couleur_sat(v3(1.0f, 0.78f, 0.40f), 1.0f), cblue = couleur_sat(v3(0.45f, 0.70f, 1.0f), 1.3f);
    f3 ctr = mix3(cblue, cgold, doux((bv - 0.35f) / 0.35f));     // traînée anamorphique : bleue ou dorée
    float g0, g1, fg; pas_graines(t, &g0, &g1, &fg);
    float *buf = malloc(sizeof(float) * 3 * W * H);
    fond(buf, W, H, e);
    unsigned char *img = malloc(3 * W * H);
    #pragma omp parallel for schedule(dynamic, 4)
    for (int j = 0; j < H; j++) {
        for (int i = 0; i < W; i++) {
            float px = i + 0.5f, py = j + 0.5f;
            f3 v = nrm(v3((px - 0.5f * W) / f, -(py - 0.5f * H) / f, 1));
            float dehors;
            f3 L = disque(v, f, &d, &dehors);
            float dx = px - cx, dy = -(py - cy), r = sqrtf(dx * dx + dy * dy);
            if (!style) {
                // 0.12 : tache avec sa croix (masquée quand le disque prend le relais) + reflet en éventail
                float Ls = 45.0f * e, vc = 0.6f * e;
                for (int k = 0; k < 2; k++) {
                    float an = 0.785398f + k * 1.570796f, ca = cosf(an), sa = sinf(an);
                    float le = dx * ca + dy * sa, tr = -dx * sa + dy * ca;
                    L = add(L, mul(cf, 1.4f * expf(-0.5f * le * le / (Ls * Ls)) * expf(-0.5f * tr * tr / (vc * vc)) * (1 - a)));
                }
                if (Ifl > 0) {
                    float g = expf(-r * r / (2.0f * sz * sz)) + 0.25f * expf(-r / (2.5f * sz));
                    float an = atan2f(dy, dx) - 0.785398f, lg = 1.0f + 0.8f * bleu;
                    float ray = (powf(fabsf(cosf(2.0f * an)), 120.0f) + 0.35f * powf(fabsf(sinf(2.0f * an)), 160.0f)) * expf(-r / (9.0f * sz * lg));
                    float tr = expf(-fabsf(dy) / (0.06f * sz)) * expf(-fabsf(dx) / (14.0f * sz * lg)) * 0.6f;
                    L = add(L, mul(cf, Ifl * (g + (0.35f + 0.8f * bleu) * ray + tr)));
                }
            } else {
                float R0 = R * a;                                         // départ des aigrettes : le bord du disque
                float g = expf(-r * r / (2.0f * sz * sz)) + 0.25f * expf(-r / (2.5f * sz));
                L = add(L, mul(cf, Ifl * g * dehors));
                float s = 0;
                if (wA > 0.001f) s += wA * croix_A(dx, dy, R0, w0, Lg, e);
                if (wC > 0.001f) s += wC * 0.85f * roman_C(dx, dy, R0, w0 * 0.8f, Lg * 1.2f, e);
                L = add(L, mul(csat, 1.1f * s));
                float x = r - R;
                if (x > -e && (wDiv > 0.001f || wCou > 0.001f)) {
                    float th = atan2f(dy, dx), u = th * (0.5f / (float)M_PI) + 0.5f + t * 0.0015f, xx = fmaxf(x, 0);
                    float bord = doux((x + e) / (4.0f * e));
                    if (wDiv > 0.001f) {
                        float A = divins_g(u, xx, R, t, e, g0);
                        if (fg > 0.001f) A = mixf(A, divins_g(u, xx, R, t, e, g1), fg);
                        L = add(L, mul(csat, 0.55f * wDiv * A * (R / fmaxf(r, R)) * bord));
                    }
                    if (wCou > 0.001f) {
                        float xr = xx / R;
                        float C = couronne_g(th, u, xr, t, g0);
                        if (fg > 0.001f) C = mixf(C, couronne_g(th, u, xr, t, g1), fg);
                        L = add(L, mul(mix3(csat, v3(1, 0.97f, 0.93f), 0.3f * (1 - chro * taille * 0.6f)), 0.55f * wCou * C * bord));
                    }
                }
                // traînée anamorphique (bleue ou dorée), hors du disque ; un peu d'arc-en-ciel autour de l'étoile
                float It = (0.10f + 0.25f * taille) * fminf(1.0f, 0.3f + a);
                float trn = expf(-fabsf(dy) / (1.2f * e)) * 0.8f + expf(-fabsf(dy) / (7.0f * e)) * 0.2f;
                if (style < 2) L = add(L, mul(ctr, It * trn * expf(-fabsf(dx) / (0.45f * W)) * dehors));
                else {         /* 0.14 : fait partie du reflet : rien au centre ; passe par un fantôme (entre quand
                                  l'étoile sort) ; une plus faible passe par l'étoile */
                    float dsx = cx - 0.5f * W, dsy = cy - 0.5f * H;
                    float rho = sqrtf(dsx * dsx + dsy * dsy) / (0.5f * H);
                    float kOff = doux((rho - 0.12f) / 0.55f) * (1 - doux((rho - 1.9f) / 0.9f));
                    float qx = px - (0.5f * W - 0.7f * dsx), qy = py - (0.5f * H - 0.7f * dsy);
                    float t1 = expf(-fabsf(qy) / (1.2f * e)) * 0.8f + expf(-fabsf(qy) / (7.0f * e)) * 0.2f;
                    L = add(L, mul(ctr, It * kOff * (t1 * expf(-fabsf(qx) / (0.45f * W))
                                                     + 0.3f * trn * expf(-fabsf(dx) / (0.45f * W))) * dehors));
                }
                // fantômes sur la droite étoile -> centre, bord irisé (un peu d'arc-en-ciel), cachés par le disque
                float kk[3] = {0.45f, 0.8f, 1.35f}, rk[3] = {0.7f, 1.3f, 0.45f};
                f3 tk[3] = {v3(0.5f, 1.0f, 0.6f), v3(1.0f, 0.6f, 0.9f), v3(0.6f, 0.8f, 1.0f)};
                for (int q = 0; q < 3; q++) {
                    float gx = 0.5f * W + (0.5f * W - cx) * kk[q], gy = 0.5f * H + (0.5f * H - cy) * kk[q];
                    float dd = sqrtf((px - gx) * (px - gx) + (py - gy) * (py - gy)) / (rk[q] * sz * 2.0f);
                    float disc = doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd);
                    float bordI = expf(-(dd - 0.93f) * (dd - 0.93f) / (2 * 0.05f * 0.05f));
                    f3 gg = add(mul(tk[q], disc), mul(spectre(clampf((1.05f - dd) / 0.25f, 0, 1)), 0.9f * bordI));
                    L = add(L, mul(gg, Ifl * 0.05f * dehors));
                }
                {   // grand anneau fantôme irisé, de l'autre côté du centre
                    float gx = 0.5f * W + (0.5f * W - cx) * 0.25f, gy = 0.5f * H + (0.5f * H - cy) * 0.25f;
                    float dd = sqrtf((px - gx) * (px - gx) + (py - gy) * (py - gy)) / (0.16f * H);
                    float an = expf(-(dd - 1.0f) * (dd - 1.0f) / (2 * 0.06f * 0.06f));
                    L = add(L, mul(spectre(clampf((1.12f - dd) / 0.24f, 0, 1)), Ifl * 0.025f * an * dehors));
                }
            }
            float *b = buf + 3 * (j * W + i);
            L = add(L, v3(b[0] * dehors, b[1] * dehors, b[2] * dehors));
            unsigned char *o = img + 3 * (j * W + i);
            o[0] = (unsigned char)(255 * srgb(1 - expf(-L.x)) + 0.5f);
            o[1] = (unsigned char)(255 * srgb(1 - expf(-L.y)) + 0.5f);
            o[2] = (unsigned char)(255 * srgb(1 - expf(-L.z)) + 0.5f);
        }
    }
    FILE *fo = fopen(argv[1], "wb"); fprintf(fo, "P6 %d %d 255\n", W, H); fwrite(img, 3, W * H, fo); fclose(fo);
    return 0;
}
