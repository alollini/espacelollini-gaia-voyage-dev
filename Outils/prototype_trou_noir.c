// Prototype (processeur) du trou noir de GaiaVoyage 0.9 (point chaud mesuré comme sur le GPU) : même calcul que lentille() et reflet_objectif() du shader,
// pour vérifier l'aspect avant l'essai sur le Mac. Usage : tn style largeur hauteur fond.f32 sortie.ppm [distance]
// [inclinaison°] [temps]
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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
    p = v3(fractf(p.x * 0.3183099f + 0.71f) * 17.0f, fractf(p.y * 0.3183099f + 0.113f) * 17.0f,
           fractf(p.z * 0.3183099f + 0.419f) * 17.0f);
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

typedef struct { f3 tn0; float style; f3 n; float eclat; float rin, rout, dop, opa; f3 C; float rc; f3 cc; } TN;
static float *fond; static int FW, FH;
static f3 ciel(f3 d) {                       // repère caméra -> repère « galactique » de l'essai, puis carte
    f3 g = v3(d.z, -d.x, d.y);
    float u = 0.5f - atan2f(g.y, g.x) * (0.5f / (float)M_PI), v = 0.5f - asinf(clampf(g.z, -1, 1)) / (float)M_PI;
    float x = u * FW - 0.5f, y = v * FH - 0.5f;
    int x0 = (int)floorf(x), y0 = (int)floorf(y); float fx = x - x0, fy = y - y0;
    f3 r = v3(0, 0, 0);
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
        int xx = ((x0 + i) % FW + FW) % FW, yy = y0 + j; if (yy < 0) yy = 0; if (yy >= FH) yy = FH - 1;
        float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
        float *p = fond + 3 * (yy * FW + xx);
        r = add(r, mul(v3(p[0], p[1], p[2]), w * 0.25f));
    }
    return r;
}

static f3 couleur_disque(float t, float calme) {
    f3 chaud = mix3(v3(1.0f, 0.80f, 0.45f), v3(1.0f, 0.80f, 0.70f), calme);
    f3 tiede = mix3(v3(1.0f, 0.46f, 0.07f), v3(1.0f, 0.45f, 0.32f), calme);
    f3 froid = mix3(v3(0.85f, 0.17f, 0.02f), v3(0.75f, 0.16f, 0.16f), calme);
    f3 c = t > 0.6f ? mix3(tiede, chaud, clampf((t - 0.6f) / 0.4f, 0, 1)) : mix3(froid, tiede, clampf((t - 0.25f) / 0.35f, 0, 1));
    return mix3(c, v3(0.82f, 0.88f, 1.0f), clampf((t - 1.0f) / 0.6f, 0, 1));
}

static void lumiere_disque(f3 xh, f3 dv, float rh, float temps, const TN *u, f3 *c_out, float *a_out) {
    f3 n = u->n;
    f3 e1 = nrm(cross(n, fabsf(n.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0)));
    f3 e2 = cross(n, e1);
    float phi = atan2f(dot(xh, e2), dot(xh, e1));
    float rin = u->rin, rout = u->rout, calme = u->style > 1.5f ? 1.0f : 0.0f;
    float y = rin / rh;
    float prof = y * y * y * fmaxf(1.0f - sqrtf(y), 0.0f) * 17.6f;
    float bords = clampf((rh - rin) / (0.06f * rin), 0, 1) * (1.0f - doux((rh - 0.6f * rout) / (0.4f * rout)));
    int actif = u->style < 1.5f;
    float om = 0.5f * powf(3.0f / rh, 1.5f) * (actif ? 1.6f : 1.0f);
    float t1 = fmodf(temps, 40.0f), t2 = fmodf(temps + 20.0f, 40.0f);
    float w1 = 1.0f - fabsf(t1 - 20.0f) / 20.0f;
    float lr = logf(rh) * 7.0f;
    int oct = actif ? 5 : 4;
    float n1 = fbm3(v3(cosf(phi - om * t1) * 3.0f, sinf(phi - om * t1) * 3.0f, lr), oct);
    float n2 = fbm3(v3(cosf(phi - om * t2) * 3.0f, sinf(phi - om * t2) * 3.0f, lr + 17.0f), oct);
    float fil = mixf(n2, n1, w1);
    fil = mixf(actif ? 0.15f + 1.9f * fil * fil * fil * 1.6f : 0.25f + 1.5f * fil * fil, 0.45f + 1.1f * fil, calme);
    if (actif) {                                         // points chauds qui s'allument et s'éteignent (nerveux)
        float pc = phi - om * temps;
        float hs = bruit3(v3(cosf(pc) * 4.0f + 9.0f, sinf(pc) * 4.0f, lr * 0.8f + temps * 2.2f));
        fil *= 1.0f + 1.6f * doux((hs - 0.62f) / 0.12f);
    }
    float v = fminf(sqrtf(0.5f / fmaxf(rh - 1.0f, 0.05f)), 0.95f);
    f3 vphi = nrm(cross(n, xh));
    float mu = dot(vphi, mul(nrm(dv), -1));
    float g = sqrtf(1.0f - v * v) / (1.0f - v * mu) * sqrtf(fmaxf(1.0f - 1.0f / rh, 0.0f));
    g = mixf(1.0f, g, u->dop);
    float tr = sqrtf(prof) * g;
    *c_out = mul(couleur_disque(tr, calme), u->eclat * prof * fil * bords * g * g * g);
    *a_out = clampf((0.25f + 0.7f * prof) * bords * u->opa, 0.0f, 0.95f);
}

typedef struct { f3 dir, emis; float trans; int capture; f3 disque; } Lentille;   // disque : sa seule lumière (0.9)
static float erfa(float x) {                 // erf approchée (Winitzki), erreur < 1e-3
    float x2 = x * x, a = 0.147f;
    float r = sqrtf(1.0f - expf(-x2 * (1.2732395f + a * x2) / (1.0f + a * x2)));
    return x < 0 ? -r : r;
}
static Lentille lentille(f3 v, float temps, const TN *u) {
    Lentille L; L.dir = v; L.emis = v3(0, 0, 0); L.trans = 1; L.capture = 0; L.disque = v3(0, 0, 0);
    f3 P = u->tn0;
    float D = len(P);
    f3 ub = mul(P, 1.0f / D);
    float ct = dot(v, ub);
    float st = sqrtf(fmaxf(1.0f - ct * ct, 0.0f));
    float b = D * st;
    float style = u->style;
    if (!(ct > -0.3f && b < 30.0f && D < 5.0e4f)) {
        if (u->rc > 0) {
            f3 oc = sub(mul(P, -1), u->C);
            float bq = dot(oc, v), cq = dot(oc, oc) - u->rc * u->rc, dq = bq * bq - cq;
            if (dq > 0 && -bq - sqrtf(dq) > 0) {
                f3 hit = add(mul(P, -1), mul(v, -bq - sqrtf(dq)));
                float mu = fmaxf(dot(nrm(sub(hit, u->C)), mul(v, -1)), 0);
                L.emis = mul(u->cc, 0.35f + 0.65f * mu); L.trans = 0; L.capture = 1; return L;
            }
        }
        if (ct > -0.999f && st > 1e-7f) {
            float a = (1.0f + ct) * (1.0f / b + 1.4726216f / (b * b));
            float th = atan2f(st, ct) - a;
            f3 w = mul(sub(v, mul(ub, ct)), 1.0f / st);
            L.dir = add(mul(ub, cosf(th)), mul(w, sinf(th)));
        }
        return L;
    }
    f3 x = mul(P, -1), dv = v;
    f3 hv = cross(x, dv);
    float h2 = dot(hv, hv);
    f3 n = u->n;
    float rfin = fmaxf(1.2f * D, 40.0f);
    int sorti = 0;
    for (int i = 0; i < 600; i++) {
        float r = len(x);
        float dl = fminf(0.11f * r, 40.0f);
        float r5 = r * r * r * r * r;
        f3 v1 = sub(dv, mul(x, 0.75f * dl * h2 / r5));
        f3 xn = add(x, mul(v1, dl));
        float rn = len(xn);
        float rn5 = rn * rn * rn * rn * rn;
        dv = sub(v1, mul(xn, 0.75f * dl * h2 / rn5));
        if (style < 2.5f) {                                  // lueur épaisse du disque (gaz chaud au-dessus et au-dessous)
            float s0 = dot(x, n), s1 = dot(xn, n);
            f3 xm = mul(add(x, xn), 0.5f);
            float sm = 0.5f * (s0 + s1);
            float rp = len(sub(xm, mul(n, sm)));
            if (rp > u->rin && rp < 1.3f * u->rout) {
                float hz = 0.35f + 0.06f * rp;
                float yv = u->rin / rp;
                float pr = yv * yv * yv * fmaxf(1.0f - sqrtf(yv), 0.0f) * 17.6f;
                float fade = 1.0f - doux((rp - 0.7f * u->rout) / (0.6f * u->rout));
                float I = fabsf(s1 - s0) > 1e-4f * hz
                    ? dl * hz * 0.8862269f * (erfa(s1 / hz) - erfa(s0 / hz)) / (s1 - s0)
                    : dl * expf(-s0 * s0 / (hz * hz));
                float cal = style > 1.5f ? 1.0f : 0.0f;
                float k = cal > 0.5f ? 0.08f : 0.04f;
                L.emis = add(L.emis, mul(couleur_disque(sqrtf(pr), cal), L.trans * u->eclat * k * pr * fade * I / hz));
            }
            if (s0 * s1 < 0) {
                f3 xh = mix3(x, xn, s0 / (s0 - s1));
                float rh = len(xh);
                if (rh > u->rin && rh < u->rout) {
                    f3 c; float a;
                    lumiere_disque(xh, dv, rh, temps, u, &c, &a);
                    L.emis = add(L.emis, mul(c, L.trans * a));
                    L.disque = add(L.disque, mul(c, L.trans * a));
                    L.trans *= 1 - a;
                }
            }
        }
        if (u->rc > 0) {
            f3 C = u->C, seg = sub(xn, x);
            float tt = clampf(dot(sub(C, x), seg) / fmaxf(dot(seg, seg), 1e-12f), 0, 1);
            f3 pc = sub(add(x, mul(seg, tt)), C);
            if (dot(pc, pc) < u->rc * u->rc) {
                f3 dn = nrm(seg), oc = sub(x, C);
                float bq = dot(oc, dn), cq = dot(oc, oc) - u->rc * u->rc;
                f3 hit = add(x, mul(dn, fmaxf(-bq - sqrtf(fmaxf(bq * bq - cq, 0)), 0)));
                float mu = fmaxf(dot(nrm(sub(hit, C)), mul(dn, -1)), 0);
                L.emis = add(L.emis, mul(u->cc, L.trans * (0.35f + 0.65f * mu)));
                L.trans = 0; L.capture = 1;
                return L;
            }
        }
        x = xn;
        if (rn < 1.0f) { L.capture = 1; break; }
        if (L.trans < 0.02f) { L.capture = 1; break; }
        if (rn > rfin && dot(xn, dv) > 0) { sorti = 1; break; }
    }
    f3 du = nrm(dv);
    if (sorti) {
        f3 xu = nrm(x);
        float c0 = dot(xu, du);
        float bb = sqrtf(h2) / fmaxf(len(dv), 1e-6f);
        float a = (1.0f - c0) / fmaxf(bb, 1e-3f);
        f3 vers = mul(sub(xu, mul(du, c0)), -1);
        float lv = len(vers);
        if (lv > 1e-6f) du = nrm(add(du, mul(vers, a / lv)));
        if (u->rc > 0) {
            f3 oc = sub(x, u->C);
            float bq = dot(oc, du), cq = dot(oc, oc) - u->rc * u->rc, dq = bq * bq - cq;
            if (dq > 0 && -bq - sqrtf(dq) > 0) {
                f3 hit = add(x, mul(du, -bq - sqrtf(dq)));
                float mu = fmaxf(dot(nrm(sub(hit, u->C)), mul(du, -1)), 0);
                L.emis = add(L.emis, mul(u->cc, L.trans * (0.35f + 0.65f * mu)));
                L.trans = 0; L.capture = 1;
            }
        }
    } else if (!L.capture) L.capture = 1;
    L.dir = du;
    float calme = style > 1.5f && style < 2.5f ? 1.0f : 0.0f;
    f3 ca = mix3(v3(1.0f, 0.86f, 0.66f), v3(0.62f, 0.80f, 1.0f), calme);
    float bc = 2.598076f * sqrtf(fmaxf(1.0f - 1.0f / D, 0.0f));          // bord de l'ombre vu d'ici
    float q1 = (b - bc) / 0.035f, q2 = (b - bc) / 0.2f;
    float anneau2 = expf(-q1 * q1) + 0.3f * expf(-q2 * q2);
    L.emis = add(L.emis, mul(ca, L.trans * anneau2 * (calme > 0.5f ? 1.3f : 0.7f) * fmaxf(u->eclat, 0.6f)));
    if (L.capture && calme > 0.5f)
        L.emis = add(L.emis, mul(v3(0.006f, 0.016f, 0.11f), L.trans * (0.3f + 0.7f * doux((b / bc - 0.4f) / 0.6f)) * u->eclat));
    return L;
}

// reflet d'objectif au point le plus chaud du disque, crépitant comme un néon usé
static float neon(float t, float graine) {
    float k = floorf(t * 14.0f);
    float h1 = fractf(sinf(k * 12.9898f + graine * 78.233f) * 43758.5453f);
    float h2 = fractf(sinf(k * 39.3468f + graine * 11.135f) * 24634.6345f);
    float v = 0.86f + 0.14f * h1;
    if (h2 < 0.07f) v *= 0.15f + 0.3f * h1;                  // coupure brève
    float b = floorf(t / 7.0f);
    if (fractf(sinf(b * 91.7f + graine) * 4375.85f) < 0.4f && fractf(t / 7.0f) < 0.09f) v *= h1 < 0.5f ? 0.25f : 1.15f;
    return v;
}
static f3 reflet(float x, float y, float W, float H, float cx, float cy, float I, float s, f3 col, float angle, float pr, float lg) {
    if (I <= 0) return v3(0, 0, 0);
    float dx = x - cx, dy = y - cy, r = sqrtf(dx * dx + dy * dy);
    float g = expf(-r * r / (2.0f * s * s)) + 0.25f * expf(-r / (2.5f * s));
    float a = atan2f(dy, dx) - angle;
    float rayons = (powf(fabsf(cosf(2.0f * a)), 120.0f) + 0.35f * powf(fabsf(sinf(2.0f * a)), 160.0f)) * expf(-r / (9.0f * s * lg));
    float trainee = expf(-fabsf(dy) / (0.06f * s)) * expf(-fabsf(dx) / (14.0f * s * lg)) * 0.6f;
    f3 tg = v3(0, 0, 0);
    float kk[3] = {0.45f, 0.8f, 1.35f}, rk[3] = {0.7f, 1.3f, 0.45f};
    f3 tk[3] = {v3(0.5f, 1.0f, 0.6f), v3(1.0f, 0.6f, 0.9f), v3(0.6f, 0.8f, 1.0f)};
    for (int i = 0; i < 3; i++) {
        float gx = W * 0.5f + (W * 0.5f - cx) * kk[i], gy = H * 0.5f + (H * 0.5f - cy) * kk[i];
        float dd = sqrtf((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (rk[i] * s * 2.0f);
        tg = add(tg, mul(tk[i], doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd) * 0.05f));
    }
    return add(mul(col, I * (g + pr * rayons + trainee)), mul(tg, I));
}

static float srgb(float x) { x = clampf(x, 0, 1); return x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f; }

int main(int argc, char **argv) {
    int style = atoi(argv[1]), W = atoi(argv[2]), H = atoi(argv[3]);
    FW = 2000; FH = 1000;
    fond = malloc(sizeof(float) * 3 * FW * FH);
    FILE *f = fopen(argv[4], "rb"); fread(fond, sizeof(float), 3 * FW * FH, f); fclose(f);
    float D = argc > 6 ? atof(argv[6]) : 30.0f, inc = argc > 7 ? atof(argv[7]) : 10.0f;
    float temps = argc > 8 ? atof(argv[8]) : 7.0f;
    TN u;
    u.tn0 = v3(0, 0, D); u.style = style;
    float si = sinf(inc * (float)M_PI / 180), ci = cosf(inc * (float)M_PI / 180);
    u.n = v3(0, ci, -si);                                    // 0.1736 o + 0.9848 w, o = (0,0,-1), w = haut
    int actif = style == 1;
    u.eclat = actif ? 2.2f : 0.9f;
    u.rin = 3; u.rout = actif ? 16 : 11; u.dop = actif ? 0.8f : 0.35f; u.opa = actif ? 1.0f : 0.75f;
    // compagnon : à 55 r_s, devant à droite, un peu au-dessus du disque
    f3 e1 = v3(1, 0, 0), e2 = cross(u.n, e1);
    float ph = -1.2f;
    f3 e2i = add(mul(e2, cosf(0.26f)), mul(u.n, sinf(0.26f)));
    u.C = mul(add(mul(e1, cosf(ph)), mul(e2i, sinf(ph))), 55.0f);
    u.rc = 1.3f; u.cc = mul(v3(1.0f, 0.93f, 0.82f), 1.2f);
    float focale = W * 0.5f / tanf(30.0f * (float)M_PI / 180);
    // point le plus chaud : sur l'anneau de 4,1 rayons, là où le gaz vient vers nous
    float fx = -1, fy = -1, fI = 0;
    if (style < 2.5f) {
        f3 a1 = nrm(cross(u.n, fabsf(u.n.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0))), a2 = cross(u.n, a1);
        float gm = 0; f3 Xm = v3(0, 0, 0);
        for (int k = 0; k < 96; k++) {
            float ph = 6.2831853f * k / 96.0f;
            f3 rr = add(mul(a1, cosf(ph) * 4.1f), mul(a2, sinf(ph) * 4.1f));
            f3 X = add(u.tn0, rr);
            f3 tt = nrm(cross(u.n, rr)), cv = nrm(mul(X, -1));
            float vv = sqrtf(0.5f / 3.1f), mu = dot(tt, cv);
            float g = sqrtf(1 - vv * vv) / (1 - vv * mu) * sqrtf(1 - 1 / 4.1f);
            if (g > gm) { gm = g; Xm = X; }
        }
        if (Xm.z > 0) { fx = 0.5f * W + focale * Xm.x / Xm.z; fy = 0.5f * H - focale * Xm.y / Xm.z;
                        fI = (actif ? 0.4f : 0.08f) * powf(gm, 4.0f) * neon(temps, 0.3f); }
    }
    // 0.9 : point chaud mesuré comme sur le GPU (noyau point_chaud) : 64 x 64 rayons décalés au hasard sur le carré
    // du cœur du disque, barycentre pondéré par l'éclat du disque puissance 8 ; il remplace l'estimation ci-dessus
    if (style < 2.5f) {
        float cx = 0.5f * W + focale * u.tn0.x / u.tn0.z, cy = 0.5f * H - focale * u.tn0.y / u.tn0.z;
        float demi = fminf(fmaxf(focale * tanf(asinf(fminf(9.0f / D, 0.95f))) * 1.15f, 40.0f * H / 1080.0f), 0.5f * W);
        double sx = 0, sy = 0, sw = 0; unsigned g = 12345u;
        for (int j = 0; j < 64; j++) for (int i = 0; i < 64; i++) {
            g = g * 1664525u + 1013904223u; float ja = (g >> 8) / 16777216.0f;
            g = g * 1664525u + 1013904223u; float jb = (g >> 8) / 16777216.0f;
            float px = cx + ((i + ja) / 64.0f * 2 - 1) * demi, py = cy + ((j + jb) / 64.0f * 2 - 1) * demi;
            f3 dc = nrm(v3((px - 0.5f * W) / focale, -(py - 0.5f * H) / focale, 1));
            Lentille L = lentille(dc, temps, &u);
            double l = 0.2126 * L.disque.x + 0.7152 * L.disque.y + 0.0722 * L.disque.z, w = l * l; w *= w; w *= w;
            sx += w * px; sy += w * py; sw += w;
        }
        if (sw > 1e-30) {
            fprintf(stderr, "point chaud : estimation (%.0f, %.0f), mesure (%.0f, %.0f)\n", fx, fy, sx / sw, sy / sw);
            fx = (float)(sx / sw); fy = (float)(sy / sw);
        }
    }
    FILE *o = fopen(argv[5], "wb"); fprintf(o, "P6 %d %d 255\n", W, H);
    unsigned char *ligne = malloc(3 * W);
    for (int j = 0; j < H; j++) {
        for (int i = 0; i < W; i++) {
            f3 dc = nrm(v3((i + 0.5f - 0.5f * W) / focale, -(j + 0.5f - 0.5f * H) / focale, 1));
            Lentille L = lentille(dc, temps, &u);
            f3 x = L.emis;
            if (!L.capture) x = add(x, mul(ciel(L.dir), L.trans));
            x = add(x, reflet(i + 0.5f, j + 0.5f, W, H, fx, fy, fI, (actif ? 12.0f : 7.0f) * H / 1080.0f, v3(1.0f, 0.85f, 0.6f), 0.4f, 0.7f, 2.5f));
            ligne[3 * i] = (unsigned char)(255 * srgb(1 - expf(-x.x)) + 0.5f);
            ligne[3 * i + 1] = (unsigned char)(255 * srgb(1 - expf(-x.y)) + 0.5f);
            ligne[3 * i + 2] = (unsigned char)(255 * srgb(1 - expf(-x.z)) + 0.5f);
        }
        fwrite(ligne, 3, W, o);
    }
    fclose(o);
    return 0;
}
