// Aperçu 0.16 (Outils/essais_shaders/apercu.cpp) : le vrai code des shaders (gv_exec.cpp, converti de GaiaVoyage.metal) exécuté sur processeur, avec
// les paramètres calculés comme Rendu.swift 0.16 (fonctions portées ci-dessous). Étoile principale vue à plusieurs
// distances (x = distance / distance d'arrivée), décentrée (pour que la traînée horizontale apparaisse).
// Passes : taches (vsEtoile, vsAigrette -> fsTache, addition), disque (fsDisque, mélange « par-dessus »), finale
// (fond caché selon l'alpha, gamma, reflet_objectif, courbe film, sRGB).
//   python3 convertir.py && clang++ -O2 -std=c++17 -w -I. apercu.cpp -o apercu
//   ./apercu soleil          8 images de l'approche du Soleil (ap_soleil_00.ppm ...), 960 × 540
//   ./apercu autres          Rigel, Arcturus, Bételgeuse à x = 2,2 et 1
//   ./apercu 3 hd            le Soleil à x = 3, en 1 920 × 1 080
//   ./apercu serie           mesures sur 65 images de x = 60 à 0,9 (mesures_serie.txt) : pas de flash ?
#include "gv_exec.cpp"
#include <vector>
#include <string>
#include <algorithm>
#include <random>

static const double PC_PAR_AL = 0.306601, RSOL_PC = 2.25461e-8;
static float4 LUT[256];
static bool q_effets = true;

// ---------- réglages par défaut (reglages.txt 0.16)
struct Reg {
    double seuil = 0.001, luminosite = 6, sigmaCoeur = 0.605, magnitudeLimite = 10, h1p = 0.04, h1s = 3.6,
           h2p = 0.006, h2s = 16.8, haloLum = 0.35, haloLumRef = 3, haloLumMax = 8, contraste = 1.06,
           diametreMax = 5, tailleRefAL = 3, aigrettes = 0.002, aigrettesLongueur = 14, aigrettesMagnitude = 0,
           aigrettesAngle = 45, saturationHalos = 1, trainee = 1, reflets = 0.012, refletsMagnitude = -1.5,
           saturation = 1.6, rougeur = 0.5, gainDiffus = 100, champ = 60, tailleEtoiles = 1, opaciteGlobe = 0.9;
} R;

// ---------- portages de Rendu.swift / Ciel.swift 0.16
static double lisse01(double x) { double t = std::min(std::max(x, 0.0), 1.0); return t * t * (3 - 2 * t); }
static double morphRoman(double d) { return lisse01(std::log10(0.15330 / std::max(d, 1e-12)) / 1.80103); }
static double rotRoman(double d) { return 0.22 * std::log10(1 + d * 206264.8 / 500); }
static double partCoeur(double x) { double c = lisse01(std::log10(20 / x) / std::log10(5.0)); return 1 - (1 - c) * std::pow(10.0, -3.2 * c); }
static double partHalos(double x) { double h = lisse01(std::log10(2.5 / x) / std::log10(2.0)); return 1 - (1 - h) * std::pow(10.0, -0.8 * h); }
static double fractionEtoile(double m, double t) { return std::min(std::max(0.12 * std::pow(std::max(m, 0.05), 0.25), 0.06), 0.30) * std::min(std::max(t, 0.2), 3.0); }
static int indiceCouleur(double bv) { return (int)std::min(std::max(std::round((bv + 0.4) / 2.4 * 255), 0.0), 255.0); }
static double interpole(double x, std::vector<double> xs, std::vector<double> ys) {
    if (x <= xs[0]) return ys[0];
    for (size_t k = 1; k < xs.size(); k++) if (x <= xs[k]) return ys[k - 1] + (ys[k] - ys[k - 1]) * (x - xs[k - 1]) / (xs[k] - xs[k - 1]);
    return ys.back();
}
static float3 couleurSaturee(float3 c, float S) {
    float3 lum = mk_float3(0.2126f, 0.7152f, 0.0722f); float l = dot(c, lum);
    float3 d = max(mk_float3(l) + S * (c - mk_float3(l)), 0.0f);
    return d / std::max(dot(d, lum), 1e-4f);
}
static float3 teinteVive(double bv, double force) {
    double b[7] = {-0.30, 0.00, 0.36, 0.65, 1.00, 1.40, 1.90};
    float3 c[7] = {mk_float3(0.08f, 0.25f, 1.0f), mk_float3(0.30f, 0.55f, 1.0f), mk_float3(1.0f), mk_float3(1.0f, 0.64f, 0.16f),
                   mk_float3(1.0f, 0.52f, 0.10f), mk_float3(1.0f, 0.30f, 0.05f), mk_float3(1.0f, 0.10f, 0.02f)};
    float3 t = c[0];
    for (int k = 0; k < 6; k++) if (bv > b[k]) { float f = (float)std::min(std::max((bv - b[k]) / (b[k + 1] - b[k]), 0.0), 1.0); t = c[k] * (1 - f) + c[k + 1] * f; }
    t = t / dot(t, mk_float3(0.2126f, 0.7152f, 0.0722f));
    double chroma = std::max(lisse01((0.32 - bv) / 0.57), lisse01((bv - 0.40) / 0.30));
    return couleurSaturee(t, (float)((1 + (bv < 0.36 ? 0.5 : 0.35) * chroma) * std::max(force, 1.0)));
}
static float3 couleurSurface(double bv) {
    int i = indiceCouleur(bv);
    float3 c = LUT[i].xyz, lum = mk_float3(0.2126f, 0.7152f, 0.0722f);
    float x = std::min(std::max(((float)i - 170) / 85, 0.0f), 1.0f); x = x * x * (3 - 2 * x);
    float s = (float)R.saturation * (1 + (float)R.rougeur * x) * 1.2f;
    float l = dot(c, lum);
    float3 d = max(mk_float3(l) + s * (c - mk_float3(l)), 0.0f);
    float r = (float)std::min(std::max(R.rougeur * 2, 0.0), 1.0) * x;
    d.y *= 1 - 0.55f * r; d.z *= 1 - 0.7f * r;
    return d / std::max(dot(d, lum), 1e-6f);
}
struct Surf { float3 col; float eclat; float4 p, r, m; double bleu; };
static Surf surface(double bv, double rayon, double graine, double temps) {
    Surf s; s.col = couleurSurface(bv);
    double bleu = lisse01((0.55 - bv) / 0.55);
    double taches = (bv > 0.45 && bv < 1.05 && rayon < 2.5) ? 1 : 0;
    double rouge = lisse01((bv - 1.25) / 0.45);
    double teinte = taches > 0 ? 0.85 : rouge;
    s.eclat = bv < 0.3 ? 2.0f : (bv > 1.6 ? 0.9f : (bv > 1.3 ? 1.0f : (taches > 0 ? 1.15f : 1.6f)));
    bool sg = rayon > 300;
    double kBV = interpole(bv, {-0.1, 0.3, 0.65, 1.0, 1.5}, {22, 18, 12, 11, 10});
    float cel = sg ? 1.8f : (rayon > 15 ? (float)(4 + 5 * bleu) : (float)kBV);
    float irr = sg ? 0.07f : (rayon > 15 ? 0.02f : 0);
    double viv = interpole(bv, {0.0, 0.3, 0.65, 1.0, 1.5}, {3.0, 2.2, 1.0, 0.6, 0.4}) * (sg ? 1.5 : 1);
    double horloge = std::fmod(temps, 7200.0) * viv;
    double spin = interpole(bv, {0.0, 0.3, 0.65, 1.0, 1.5}, {0.05, 0.04, 0.025, 0.015, 0.008}) * (sg ? 0.3 : (rayon > 15 ? 0.5 : 1));
    double cour = taches > 0 ? 1.0 : (rouge > 0 ? 0.8 : (bleu > 0.5 ? 0.4 : 0.7));
    s.p = mk_float4(cel, (float)horloge, bv > 1.0 ? 0.62f : 0.45f, irr);
    s.r = mk_float4((float)std::fmod(temps * spin, 2 * M_PI), (float)taches, (float)teinte, (float)cour);
    s.m = mk_float4((float)graine, 2.0f, (float)(1 + 0.6 * bleu), taches > 0 ? 1.0f : 0.0f);
    s.bleu = bleu;
    return s;
}
static float3 traineeBleue() { return couleurSaturee(mk_float3(0.10f, 0.30f, 1.0f), 1.6f); }
static float3 traineeCuivre() { return couleurSaturee(mk_float3(1.0f, 0.47f, 0.10f), 1.5f); }
static void reflet(float4* f, double pcx, double pcy, double rpx, double bv, double bleu, float3 col, double F, double T,
                   double sat, double wA, double wC, double rot, int W, int H, double ech) {
    for (int i = 0; i < 8; i++) f[i] = mk_float4(0.0f);
    double I = (0.25 + 0.6 * bleu) * F;
    f[0] = mk_float4((float)pcx, (float)pcy, (float)I, (float)(0.012 * W));
    float3 cf = 0.7f * col + 0.3f * mk_float3(0.8f, 0.9f, 1.0f);
    f[1] = mk_float4(cf.x, cf.y, cf.z, (float)(R.aigrettesAngle * M_PI / 180));
    f[2] = mk_float4((float)(0.8 + 0.3 * bleu), 0.6f, 1.0f, (float)rot);
    double forceS = std::max(R.saturationHalos, 0.0);
    float kS = (float)std::min(sat * forceS, 1.0);
    float3 cs = (0.9f * col + mk_float3(0.1f)) * (1 - kS) + teinteVive(bv, forceS) * kS;
    double vc = lisse01((bv - 0.2) / 1.0);
    double w0 = std::min(std::max(1.3, 0.22 * rpx), 18.0) * ech;
    double L = std::min((170 + 1.7 * rpx) * ech, 0.95 * H);
    float3 ctr = bv >= 0.80 ? traineeCuivre() : traineeBleue();
    double It = (0.10 + 0.25 * sat) * F * std::max(R.trainee, 0.0);
    double Rd = rpx * ech;
    f[4] = mk_float4((float)wA, (float)wC, (float)(T * (1 - vc)), (float)(T * vc));
    f[5] = mk_float4(cs.x, cs.y, cs.z, (float)w0);
    f[6] = mk_float4(ctr.x, ctr.y, ctr.z, (float)Rd);
    f[7] = mk_float4((float)L, (float)It, (float)Rd, 1.0f);
}
static uint motEtoile(double m, double bv, double rayon) {
    uint qm = (uint)std::min(std::max(std::round((m + 20) * 1000), 0.0), 65535.0);
    uint qr = (uint)std::min(std::max(std::round((std::log2(std::max(rayon, 1e-3)) + 4) * 8), 0.0), 127.0);
    return qm | ((uint)indiceCouleur(bv) << 16) | (qr << 24);
}

// ---------- tramage : parallélogramme du triangle strip (coins vid 0, 1, 2, 3) -> pixels
template<class F> static void quad(const float4* cl, int W, int H, F f) {
    float2 c[4];
    for (int i = 0; i < 4; i++) c[i] = mk_float2((cl[i].x + 1) * 0.5f * W, (1 - cl[i].y) * 0.5f * H);
    float2 o = c[0], a = c[1] - c[0], b = c[2] - c[0];
    float det = a.x * b.y - a.y * b.x;
    if (std::fabs(det) < 1e-9f) return;
    float x0 = W, x1 = 0, y0 = H, y1 = 0;
    for (auto& q : c) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    int ix0 = std::max(0, (int)std::floor(x0)), ix1 = std::min(W - 1, (int)std::ceil(x1));
    int iy0 = std::max(0, (int)std::floor(y0)), iy1 = std::min(H - 1, (int)std::ceil(y1));
    for (int y = iy0; y <= iy1; y++) for (int x = ix0; x <= ix1; x++) {
        float2 p = mk_float2(x + 0.5f, y + 0.5f) - o;
        float s = (p.x * b.y - p.y * b.x) / det, t = (a.x * p.y - a.y * p.x) / det;
        if (s >= 0 && s <= 1 && t >= 0 && t <= 1) f(x, y);
    }
}

struct Etoile0 { const char* nom; double R, bv, mv, masse; };
struct Image { int W, H; std::vector<float4> hdr; std::vector<float3> fond; std::vector<float3> sortie; };

static void fond_ciel(Image& im, unsigned graine) {           // Voie lactée (bande) + étoiles faibles, fixes
    std::mt19937 g(graine);
    std::uniform_real_distribution<float> U(0, 1);
    for (int y = 0; y < im.H; y++) for (int x = 0; x < im.W; x++) {
        float v = (y - 0.62f * im.H - 0.25f * (x - 0.5f * im.W)) / (0.16f * im.H);
        float b = 0.035f * std::exp(-v * v) * (0.7f + 0.3f * std::sin(x * 0.013f + y * 0.007f));
        im.fond[y * im.W + x] = mk_float3(b * 1.05f, b * 0.98f, b * 0.9f);
    }
    for (int k = 0; k < 900; k++) {
        float cx = U(g) * im.W, cy = U(g) * im.H, e = 0.01f + 0.4f * std::pow(U(g), 4.0f);
        float3 c = U(g) < 0.5f ? mk_float3(1.0f, 0.9f, 0.8f) : mk_float3(0.8f, 0.9f, 1.0f);
        for (int y = (int)cy - 2; y <= (int)cy + 2; y++) for (int x = (int)cx - 2; x <= (int)cx + 2; x++) {
            if (x < 0 || y < 0 || x >= im.W || y >= im.H) continue;
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            im.fond[y * im.W + x] += c * (e * std::exp(-(dx * dx + dy * dy) / (2 * 0.45f)));
        }
    }
}

// rend une image : étoile e, à x distances d'arrivée, centre de l'étoile à (fx, fy) de l'image
static void rendre(Image& im, const Etoile0& E, double xd, double fx, double fy, double temps) {
    int W = im.W, H = im.H;
    im.hdr.assign(W * H, mk_float4(0.0f));
    double ech = H / 1080.0;
    double gamma = std::pow(0.97, R.luminosite), seuilLin = std::pow(R.seuil, 1 / gamma);
    double sigma = R.sigmaCoeur * ech, var0 = sigma * sigma + 1.0 / 12;
    double var0Ref = R.sigmaCoeur * R.sigmaCoeur + 1.0 / 12;
    double expoRef = R.seuil * 2 * M_PI * var0Ref / std::pow(10, -0.4 * R.magnitudeLimite) * std::pow(1.25, R.luminosite);
    double expo = expoRef * ech * ech;
    double focale = W * 0.5 / std::tan(R.champ * M_PI / 360);
    // étoile : direction du point (fx, fy) de l'image
    double px = (fx - 0.5) * W, py = (0.5 - fy) * H;
    double dir[3] = {px / focale, py / focale, 1.0};
    double nd = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + 1);
    double tanDemi = W / 2.0 / focale;
    double Rpc = E.R * RSOL_PC;
    double vue = Rpc / std::sin(std::atan(fractionEtoile(E.masse, R.tailleEtoiles) * tanDemi));
    double dist = xd * vue;
    double rel[3] = {dir[0] / nd * dist, dir[1] / nd * dist, dir[2] / nd * dist};
    // ---- comme Rendu.cibles (étoile principale 0)
    double fR = std::max(1.0, E.R / 18);
    double morph = morphRoman(dist / fR);
    double T = lisse01(std::log10(30 / xd) / std::log10(12.0));
    double mApp = E.mv + 5 * std::log10(dist / 10);
    double sat = std::max(lisse01((R.aigrettesMagnitude - mApp - 4) / 6), morph);
    double coeur = partCoeur(xd), halos = partHalos(xd);
    double cc[3] = {rel[0] / Rpc, rel[1] / Rpc, rel[2] / Rpc};
    double dn = std::sqrt(cc[0] * cc[0] + cc[1] * cc[1] + cc[2] * cc[2]);
    double rpx = focale * Rpc / dist / ech;
    uint mot = motEtoile(E.mv, E.bv, E.R);
    mot = (mot & ~(3u << 16)) | (3u << 16);
    Uniformes u = {};
    u.pos = mk_float4(0.0f); u.posAv = u.pos;
    u.droite = mk_float4(1.0f, 0.0f, 0.0f, 0.0f); u.haut = mk_float4(0.0f, 1.0f, 0.0f, 0.0f); u.avant = mk_float4(0.0f, 0.0f, 1.0f, 0.0f);
    u.droiteAv = u.droite; u.hautAv = u.haut; u.avantAv = u.avant;
    u.p0 = mk_float4((float)W, (float)H, (float)focale, (float)expo);
    u.p1 = mk_float4((float)seuilLin, (float)var0, (float)R.h1p, (float)std::pow(R.h1s * ech, 2));
    u.p2 = mk_float4((float)R.h2p, (float)std::pow(R.h2s * ech, 2), (float)R.gainDiffus, (float)R.saturation);
    u.p3 = mk_float4((float)(R.tailleRefAL * PC_PAR_AL * ech), (float)(R.diametreMax * ech), (float)(400 * ech), 1.0f);
    u.p4 = mk_float4((float)R.haloLum, (float)R.haloLumRef, (float)R.haloLumMax, (float)R.contraste);
    u.p5 = mk_float4((float)R.aigrettes, (float)(R.aigrettesLongueur * ech), (float)R.aigrettesMagnitude, (float)(R.aigrettesAngle * M_PI / 180));
    u.p6 = mk_float4((float)R.reflets, (float)R.refletsMagnitude, (float)(2e-4 * ech * ech), (float)R.rougeur);
    u.p11 = mk_float4(0.0f, 100.0f, (float)ech, (float)coeur);
    u.p13 = mk_float4(-1.0f, (float)std::max(R.saturationHalos, 0.0), (float)sat, 0.0f);
    u.n0 = mk_uint4(0u, 1000u, 0u, 0u);
    u.n1 = mk_uint4(0u, (uint)W, (uint)H, mot);
    if (halos < 0.999) {
        u.p9 = mk_float4((float)rel[0], (float)rel[1], (float)rel[2], (float)(2 + halos));
        u.p17 = mk_float4(cc[2] > 0 ? (float)(rpx * ech) : 0.0f, 0.0f, 0.0f, 0.0f);
        u.p18 = mk_float4((float)T, 0.0f, 0.0f, 0.0f);
    }
    Etoile liste[1]; liste[0].p = mk_float3((float)rel[0], (float)rel[1], (float)rel[2]); liste[0].k = mot;
    // ---- passe des taches : tache + 8 aigrettes (addition)
    if (halos < 0.999) {
        float4 cl[4]; Tache t0;
        for (uint v = 0; v < 4; v++) { Tache t = vsEtoile(v, 0u, u, LUT, liste); cl[v] = t.position; if (v == 0) t0 = t; }
        quad(cl, W, H, [&](int x, int y) { Tache t = t0; t.position = mk_float4(x + 0.5f, y + 0.5f, 0.0f, 1.0f);
                                          float4 c = fsTache(t); im.hdr[y * W + x] += mk_float4(c.x, c.y, c.z, 0.0f); });
        for (uint k = 0; k < 8; k++) {
            for (uint v = 0; v < 4; v++) { Tache t = vsAigrette(v, k, u, LUT, liste); cl[v] = t.position; if (v == 0) t0 = t; }
            quad(cl, W, H, [&](int x, int y) { Tache t = t0; t.position = mk_float4(x + 0.5f, y + 0.5f, 0.0f, 1.0f);
                                              float4 c = fsTache(t); im.hdr[y * W + x] += mk_float4(c.x, c.y, c.z, 0.0f); });
        }
    }
    // ---- reflet d'objectif (passe finale) et disque
    double temps2 = temps;
    Surf sf = surface(E.bv, E.R, 0.618, temps2);
    float4 fl[8];
    double pcx = W / 2.0 + focale * cc[0] / cc[2], pcy = H / 2.0 - focale * cc[1] / cc[2];
    reflet(fl, pcx, pcy, rpx, E.bv, sf.bleu, sf.col, morph, T, sat, 0, 0, rotRoman(dist / fR), W, H, ech);
    if (T > 0.001) {
        float4 carre = mk_float4(W / 2.0f, H / 2.0f, (float)std::max(W, H), (float)T);
        if (cc[2] > 0.3 * dn) {
            double th = std::asin(std::min(4.4 / dn, 1.0));
            double demi = focale * std::tan(std::min(th, 1.3)) * 1.25 + 450 * ech;
            carre = mk_float4((float)pcx, (float)pcy, (float)demi, (float)T);
        }
        double forceS = std::max(R.saturationHalos, 0.0);
        double kS = std::min(sat * forceS, 1.0);
        double rougeSG = lisse01((E.bv - 1.0) / 0.4) * lisse01((E.R - 150) / 250);
        double opa = std::min(std::max(R.opaciteGlobe, 0.0), 1.0) * (1 - rougeSG);
        Disque d = {};
        d.c = mk_float4((float)cc[0], (float)cc[1], (float)cc[2], 0.0f);
        d.col = mk_float4(sf.col.x, sf.col.y, sf.col.z, sf.eclat * (float)(2 - T));
        d.p = sf.p; d.e = carre; d.r = sf.r; d.m = sf.m;
        d.s = mk_float4((float)kS, (float)E.bv, (float)forceS, (float)opa);
        float4 cl[4];
        for (uint v = 0; v < 4; v++) { Ecran e = vsDisque(v, u, d); cl[v] = e.position; }
        quad(cl, W, H, [&](int x, int y) {
            Ecran s; s.position = mk_float4(x + 0.5f, y + 0.5f, 0.0f, 1.0f);
            float4 c = fsDisque(s, u, d);
            float4& h = im.hdr[y * W + x];
            h = mk_float4(c.x + (1 - c.w) * h.x, c.y + (1 - c.w) * h.y, c.z + (1 - c.w) * h.z, c.w + (1 - c.w) * h.w);
        });
    }
    // ---- passe finale (comme fsFinal hors trou noir ; fond = étoiles faibles + Voie lactée)
    UniformesFinal uf = {};
    uf.p0 = mk_float4(0.0f, 0.0f, (float)W, (float)H); uf.p1 = mk_float4((float)gamma, (float)focale, 0.0f, 2.0f);
    uf.avant = mk_float4(0.0f, 0.0f, 1.0f, (float)temps);
    uf.fl0 = fl[0]; uf.fl1 = fl[1]; uf.fl2 = fl[2]; uf.fl4 = fl[4]; uf.fl5 = fl[5]; uf.fl6 = fl[6]; uf.fl7 = fl[7];
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float4 h = im.hdr[y * W + x];
        float cache = 1.0f - std::min(std::max(h.w, 0.0f), 1.0f);
        float3 f = im.fond[y * W + x];
        float3 v = gamma_lum(max(h.xyz + f * cache, 0.0f), (float)gamma);
        float2 p = mk_float2(x + 0.5f, y + 0.5f);
        if (q_effets) v += reflet_objectif(p, uf.fl0.xy, reflet8(uf.fl0, uf.fl1, uf.fl2, uf.fl4, uf.fl5, uf.fl6, uf.fl7), uf);
        im.sortie[y * W + x] = v;
    }
    printf("%-10s x = %5.2f : T %.2f cœur effacé %.4f halos effacés %.3f Roman %.2f sat %.2f disque %.1f px (calcul) opacité %s\n",
           E.nom, xd, T, coeur, halos, morph, sat, rpx * ech,
           T > 0.001 ? std::to_string(std::min(std::max(R.opaciteGlobe, 0.0), 1.0) * (1 - lisse01((E.bv - 1.0) / 0.4) * lisse01((E.R - 150) / 250))).substr(0, 4).c_str() : "-");
}
static float vsrgb(float x) { x = x < 0 ? 0 : (x > 1 ? 1 : x); return x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f; }
static void ecrire_ppm(const char* nom, const Image& im) {
    FILE* f = fopen(nom, "wb"); fprintf(f, "P6\n%d %d\n255\n", im.W, im.H);
    int nan = 0;
    for (auto& c : im.sortie) for (int i = 0; i < 3; i++) {
        float x = c[i]; if (!std::isfinite(x)) { nan++; x = 0; }
        fputc((unsigned char)(vsrgb(1 - std::exp(-x)) * 255 + 0.5f), f);
    }
    fclose(f);
    if (nan) printf("  %s : %d valeurs non finies\n", nom, nan);
}

int main(int argc, char** argv) {
    // table des couleurs de ciel.bin (en-tête : position du bloc à l'octet 16 ; 256 × 4 flottants)
    FILE* fc = fopen("../../Donnees/ciel.bin", "rb");        // lancé depuis Outils/essais_shaders
    if (!fc) { printf("ciel.bin introuvable (../../Donnees)\n"); return 1; }
    uint oL = 0; fseek(fc, 16, SEEK_SET); fread(&oL, 4, 1, fc);
    fseek(fc, oL, SEEK_SET); float lut[1024]; fread(lut, 4, 1024, fc); fclose(fc);
    for (int i = 0; i < 256; i++) LUT[i] = mk_float4(lut[4 * i], lut[4 * i + 1], lut[4 * i + 2], lut[4 * i + 3]);
    int W = argc > 2 ? 1920 : 960, H = argc > 2 ? 1080 : 540;
    Image im; im.W = W; im.H = H; im.fond.assign(W * H, mk_float3(0.0f)); im.sortie.assign(W * H, mk_float3(0.0f));
    fond_ciel(im, 7);
    Etoile0 soleil = {"Soleil", 1.0, 0.65, 4.83, 1.0}, rigel = {"Rigel", 78.9, -0.03, -7.84, 21.0},
            arcturus = {"Arcturus", 25.4, 1.23, -0.31, 1.08}, betel = {"Betelgeuse", 764, 1.85, -5.85, 16.5};
    std::string quoi = argc > 1 ? argv[1] : "soleil";
    std::vector<std::pair<Etoile0, double>> liste;
    if (quoi == "soleil") for (double x : {40.0, 20.0, 12.0, 8.0, 5.0, 3.0, 2.0, 1.0}) liste.push_back({soleil, x});
    else if (quoi == "autres") liste = {{rigel, 2.2}, {arcturus, 2.2}, {betel, 2.2}, {rigel, 1.0}, {arcturus, 1.0}, {betel, 1.0}};
    else if (quoi == "serie" || quoi == "serieR") {
        Etoile0 e = quoi == "serie" ? soleil : rigel;
        for (int i = 0; i <= 64; i++) liste.push_back({e, 60.0 * std::pow(0.9 / 60.0, i / 64.0)});
    }
    else liste.push_back({soleil, atof(argv[1])});
    int n = 0;
    for (auto& [E, x] : liste) {
        rendre(im, E, x, 0.37, 0.46, 123.4);
        char nom[128]; snprintf(nom, sizeof nom, "ap_%s_%02d.ppm", quoi.c_str(), n++);
        if (quoi.rfind("serie", 0) == 0) {           // mesures : lumière (écran, 0-1) au centre, en couronne, en tout
            int W = im.W, H = im.H; double cx = 0.37 * W, cy = 0.46 * H, c0 = 0, n0 = 0, tot = 0, an = 0, nan_ = 0;
            for (int y = 0; y < H; y++) for (int xx = 0; xx < W; xx++) {
                float3 v = im.sortie[y * W + xx];
                double l = 0.2126 * (1 - std::exp(-v.x)) + 0.7152 * (1 - std::exp(-v.y)) + 0.0722 * (1 - std::exp(-v.z));
                double r = std::hypot(xx + 0.5 - cx, y + 0.5 - cy);
                if (r < 2.5) { c0 += l; n0++; }
                if (r > 60 && r < 140) { an += l; nan_++; }
                tot += l;
            }
            FILE* m = fopen(("mesures_" + quoi + ".txt").c_str(), n == 1 ? "w" : "a");
            fprintf(m, "%.4f %.4f %.4f %.5f\n", x, c0 / n0, an / nan_, tot / (W * H));
            fclose(m);
        } else ecrire_ppm(nom, im);
    }
    return 0;
}
