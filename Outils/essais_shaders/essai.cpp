#include "gv_exec.cpp"
#include <vector>
#include <string>
static float vsrgb(float x) { x = x < 0 ? 0 : (x > 1 ? 1 : x); return x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f; }
static void ecrire(const char* nom, const std::vector<float3>& im, int W, int H) {
    FILE* f = fopen(nom, "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
    int nan = 0;
    for (auto& c : im) for (int i = 0; i < 3; i++) {
        float x = c[i]; if (!std::isfinite(x)) { nan++; x = 0; }
        unsigned char b = (unsigned char)(vsrgb(1 - std::exp(-x)) * 255 + 0.5f); fputc(b, f);
    }
    fclose(f);
    printf("%s : %d valeurs non finies\n", nom, nan);
}
int main(int argc, char** argv) {
    const int W = 640, H = 360; float f = 0.5f * W / std::tan(0.5236f);
    // ---------- 1. disque d'une étoile (Spica A) en partie caché par son compagnon (éclipse), transition T = 0,7
    {
        Uniformes u = {}; u.p0 = mk_float4((float)W, (float)H, f, 1.0f); u.p11 = mk_float4(0.0f, 100.0f, 0.5f, 0.0f);
        Disque d = {};
        d.c = mk_float4(0.0f, 0.0f, 9.0f, 0.0f);                       // à 9 rayons : disque de 61 px de rayon
        d.col = mk_float4(0.75f, 0.85f, 1.25f, 2.0f * (2.0f - 0.7f));   // bleue
        d.p = mk_float4(21.0f, 123.4f, 0.45f, 0.0f);
        d.e = mk_float4(W * 0.5f, H * 0.5f, (float)W, 0.7f);
        d.r = mk_float4(0.4f, 0.0f, 0.0f, 0.4f);
        d.m = mk_float4(0.3f, 2.0f, 1.6f, 0.0f);
        d.s = mk_float4(0.9f, -0.23f, 1.0f, 0.0f);
        d.o1 = mk_float4(0.55f, -0.25f, 7.5f, 0.5f);                    // compagnon devant, un peu décalé
        std::vector<float3> im(W * H);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            Ecran s; s.position = mk_float4(x + 0.5f, y + 0.5f, 0.0f, 1.0f);
            float4 c = fsDisque(s, u, d);
            im[y * W + x] = c.xyz;
        }
        // le compagnon lui-même (disque à part, lui devant : rien ne le cache)
        Disque e = d; e.c = mk_float4(0.55f, -0.25f, 7.5f, 0.0f) / 0.5f; e.c.w = 0; e.col = mk_float4(0.8f, 0.88f, 1.2f, 2.0f * 1.3f);
        e.o1 = mk_float4(0.0f, 0.0f, 18.0f, 2.0f);                     // Spica A, derrière lui (en rayons de B)
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            Ecran s; s.position = mk_float4(x + 0.5f, y + 0.5f, 0.0f, 1.0f);
            im[y * W + x] += fsDisque(s, u, e).xyz;
        }
        ecrire("essai_eclipse.ppm", im, W, H);
    }
    // ---------- 2. trou noir (calme) et son compagnon, étoile résolue (T = 0,8) avec surface, couronne, éjection
    {
        UniformesFinal uf = {};
        uf.p0 = mk_float4(0.0f, 0.0f, (float)W, (float)H); uf.p1 = mk_float4(1.0f, f, 0.0f, 0.0f); uf.ha = mk_float4(0.0f, 0.0f, (float)W, (float)H);
        uf.avant = mk_float4(0.0f, 0.0f, 1.0f, 17.0f);
        uf.tn0 = mk_float4(0.0f, 0.0f, 120.0f, 2.0f);                   // trou à 120 r_s devant, style calme
        uf.tn1 = mk_float4(0.0f, 0.985f, -0.17f, 0.9f);
        uf.tn2 = mk_float4(3.0f, 11.0f, 0.35f, 0.75f);
        uf.tn3 = mk_float4(-22.0f, 6.0f, -50.0f, 3.0f);                 // compagnon (géante) devant, à gauche
        uf.tn4 = mk_float4(1.0f, 0.6f, 0.3f, 300.0f);
        uf.cs1 = mk_float4(1.0f, 0.62f, 0.32f, 1.0f); uf.cs2 = mk_float4(5.0f, 40.0f, 0.62f, 0.02f);
        uf.cs3 = mk_float4(7.2f, 0.45f, 0.8f, 30.45f);              // 0.16 : cœur, variance, halo, variance totale
        uf.cs4 = mk_float4(0.3f, 0.0f, 0.4f, 0.8f); uf.cs5 = mk_float4(0.37f, 2.0f, 1.0f, 0.0f);
        uf.cs6 = mk_float4(0.8f, 1.2f, 1.0f, 0.8f);
        std::vector<float3> im(W * H);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            float2 cc = mk_float2(x + 0.5f - W * 0.5f, y + 0.5f - H * 0.5f);
            float3 dc = normalize(mk_float3(cc.x / f, -cc.y / f, 1.0f));
            Lentille L = lentille(dc, 17.0f, uf);
            im[y * W + x] = L.emis;
        }
        ecrire("essai_trou_noir.ppm", im, W, H);
    }
    // ---------- 3. reflets d'objectif : étoile visée (rayons divins, T = 0,7) et un compagnon lointain (point)
    {
        UniformesFinal uf = {};
        uf.p0 = mk_float4(0.0f, 0.0f, (float)W, (float)H); uf.p1 = mk_float4(1.0f, f, 0.0f, 0.0f); uf.ha = mk_float4(0.0f, 0.0f, (float)W, (float)H);
        uf.avant = mk_float4(0.0f, 0.0f, 1.0f, 17.0f);
        Reflet8 A = reflet8(mk_float4(260.0f, 170.0f, 0.85f, 7.7f), mk_float4(0.8f, 0.9f, 1.0f, 0.785f),
                            mk_float4(1.1f, 0.6f, 1.0f, 0.3f), mk_float4(0.0f, 0.0f, 0.7f * 0.97f, 0.7f * 0.03f),
                            mk_float4(0.5f, 0.7f, 1.0f, 3.0f), mk_float4(0.4f, 0.6f, 1.0f, 30.0f),
                            mk_float4(110.0f, 0.3f, 30.0f, 1.0f));
        Reflet8 B = reflet8(mk_float4(520.0f, 90.0f, 0.25f, 7.7f), mk_float4(1.0f, 0.8f, 0.6f, 0.785f),
                            mk_float4(0.8f, 0.6f, 1.0f, 0.1f), mk_float4(0.0f, 0.0f, 0.0f, 0.0f),
                            mk_float4(1.0f, 0.7f, 0.4f, 0.65f), mk_float4(1.0f, 0.75f, 0.4f, 0.1f),
                            mk_float4(85.0f, 0.35f, 0.1f, 1.0f));
        std::vector<float3> im(W * H);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            float2 p = mk_float2(x + 0.5f, y + 0.5f);
            im[y * W + x] = reflet_objectif(p, A.f0.xy, A, uf) + reflet_objectif(p, B.f0.xy, B, uf);
        }
        ecrire("essai_reflets.ppm", im, W, H);
    }
    return 0;
}
