// Aperçu 0.16 (Outils/essais_shaders/apercu_tn.cpp) : trou noir actif (il se nourrit) : traînée doré cuivré ; compagnon (étoile principale) en transition
#include "gv_exec.cpp"
#include <vector>
static float vsrgb(float x) { x = x < 0 ? 0 : (x > 1 ? 1 : x); return x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f; }
static float3 couleurSaturee(float3 c, float S) {
    float3 lum = mk_float3(0.2126f, 0.7152f, 0.0722f); float l = dot(c, lum);
    float3 d = max(mk_float3(l) + S * (c - mk_float3(l)), 0.0f);
    return d / std::max(dot(d, lum), 1e-4f);
}
int main(int argc, char** argv) {
    const int W = 960, H = 540; float f = 0.5f * W / std::tan(0.5236f);
    double ech = H / 1080.0, var0 = std::pow(0.605 * ech, 2) + 1.0 / 12, h1v = std::pow(3.6 * ech, 2);
    float TC = argc > 1 ? atof(argv[1]) : 0.8f;
    UniformesFinal uf = {};
    uf.p0 = mk_float4(0.0f, 0.0f, (float)W, (float)H); uf.p1 = mk_float4(1.0f, f, 0.0f, 0.0f); uf.ha = mk_float4(0.0f, 0.0f, (float)W, (float)H);
    uf.avant = mk_float4(0.0f, 0.0f, 1.0f, 17.0f);
    uf.tn0 = mk_float4(0.0f, 0.0f, 120.0f, 1.0f);                   // trou à 120 r_s devant, style actif
    uf.tn1 = mk_float4(0.0f, 0.985f, -0.17f, 2.2f);
    uf.tn2 = mk_float4(3.0f, 16.0f, 0.85f, 1.0f);
    uf.tn3 = mk_float4(-22.0f, 6.0f, -50.0f, 3.0f);                 // compagnon (géante orangée) devant, à gauche
    uf.tn4 = mk_float4(1.0f, 0.6f, 0.3f, 300.0f);
    uf.cs1 = mk_float4(1.0f, 0.62f, 0.32f, 1.0f); uf.cs2 = mk_float4(5.0f, 40.0f, 0.62f, 0.02f);
    // point de loin 0.16 : cœur effacé (x ≈ 6), halo agrandi avec le disque (rayon 34 px)
    double fP = 2000, eH = fP * 0.04, eC = fP * 0.96, vaT = var0 + h1v;
    double paC = eH / (2 * M_PI * vaT), saC = std::sqrt(vaT) * (paC > 0.5 ? std::sqrt(2 * std::log(paC / 0.35)) : 0.845);
    double rd = f * 3.0 / std::sqrt(22.0 * 22 + 6 * 6 + 70 * 70), k1 = 1 + std::pow(1.05 * rd / saC, 2);
    uf.cs3 = mk_float4((float)(eC * 0.002), (float)var0, (float)(eH * k1), (float)(vaT * k1));
    uf.cs4 = mk_float4(0.3f, 0.0f, 0.4f, 0.8f); uf.cs5 = mk_float4(0.37f, 2.0f, 1.0f, 0.0f);
    uf.cs6 = mk_float4(1.0f, 1.2f, 1.0f, TC);
    // reflet du point chaud (branche « trou noir ») : traînée cuivrée (actif)
    float3 cu = couleurSaturee(mk_float3(1.0f, 0.47f, 0.10f), 1.5f);
    uf.fl0 = mk_float4(W * 0.5f - 52.0f, H * 0.5f + 4.0f, 0.30f, (float)(12 * ech));
    uf.fl1 = mk_float4(1.0f, 0.85f, 0.6f, 0.4f); uf.fl2 = mk_float4(0.7f, 0.8f, 1.0f, 2.5f);
    uf.fl6 = mk_float4(cu.x, cu.y, cu.z, 0.0f);
    printf("compagnon : disque %.1f px, halo × %.1f (variance %.0f px²)\n", rd, std::sqrt(k1), vaT * k1);
    FILE* o = fopen("ap_trou_noir.ppm", "wb"); fprintf(o, "P6\n%d %d\n255\n", W, H);
    int nan = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float2 cc = mk_float2(x + 0.5f - W * 0.5f, y + 0.5f - H * 0.5f);
        float3 dc = normalize(mk_float3(cc.x / f, -cc.y / f, 1.0f));
        Lentille L = lentille(dc, 17.0f, uf);
        float3 v = L.emis + reflet_objectif(mk_float2(x + 0.5f, y + 0.5f), uf.fl0.xy,
                                            reflet8(uf.fl0, uf.fl1, uf.fl2, uf.fl4, uf.fl5, uf.fl6, uf.fl7), uf);
        for (int i = 0; i < 3; i++) { float a = v[i]; if (!std::isfinite(a)) { nan++; a = 0; } fputc((unsigned char)(vsrgb(1 - std::exp(-a)) * 255 + 0.5f), o); }
    }
    fclose(o);
    printf("valeurs non finies : %d\n", nan);
    return 0;
}
