// GaiaVoyage 0.20 — shaders communs (Windows : HLSL 5 ; Linux : GLSL 4.30), traduits de Sources/GaiaVoyage.metal.
// Même déroulé et mêmes calculs que sur le Mac (voir l'en-tête de GaiaVoyage.metal). Ce texte est écrit dans un
// dialecte commun : types float2/float3/float4, uint2/uint4, int2 ; mix, fract, atan2, fmod (arguments positifs) ;
// V2(x), V3(x), V4(x) pour un vecteur aux composantes égales. glsl.inc et hlsl.inc définissent ces noms, les
// ressources (lire_..., ecrire_...) et les points d'entrée. Les fonctions qui lisent une ressource sont entre
// #if ... #endif : chaque étape ne compile que ce qu'elle déclare.
// Assemblage (rendu.c) : enveloppe jusqu'à @@TYPES@@, ce fichier jusqu'à @@SUITE@@, enveloppe jusqu'à @@SUITE@@,
// la suite de ce fichier, la fin de l'enveloppe.

#define PI 3.14159265f

// ------------------------------------------------------------------ structures
struct Etoile  { float3 p; uint k; };                       // 16 octets (forme décodée)
struct Feuille { float4 c; uint4 se; };                     // centre (pc), demi-côté ; début, nombre, drapeaux, -
struct Lueur   { float4 c; float4 l; };                     // centre des étoiles, dispersion ; lumière à 10 pc, couleur
struct Galaxie { float3 n; float f; float3 a; uint c; float3 b; uint x; };   // 3 × float4 (réordonné par le processeur)

struct Uniformes {
    float4 pos, droite, haut, avant, posAv, droiteAv, hautAv, avantAv;
    float4 p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12;
    uint4 n0, n1;
    float4 p13, p14, p15, p16;
    uint4 n2;
    float4 p17, p18;
    float4 p19;                 // r23 : ce que le catalogue du jeu a garde de Gaia DR4 : magnitude vue du Soleil, rayon
                                // autour du Soleil (pc), magnitude absolue, rayon des bulles (pc)
    float4 b0, b1, b2, b3;      // r23 : centres des 4 bulles les plus proches de la camera (w = 1 : presente)
};

struct Disque { float4 c, col, p, e, r, m, s, o1, o2; };

struct Nebuleuse { float4 centre, est, nord, visee, bmin, bmax, forme, epaisseur, ell0, ell1, ell2, rendu; };

struct UniformesFinal {
    float4 p0, texte, p1, droite, haut, avant, pos, ha, tn0, tn1, tn2, tn3, tn4, fl0, fl1, fl2, fl3, cg0, cg1, cg2;
    float4 fl4, fl5, fl6, fl7;
    float4 fm0, fm1, fm2, fm3, fm4, fm5, fm6, fm7;
    float4 fn0, fn1, fn2, fn3, fn4, fn5, fn6, fn7;
    float4 cs0, cs1, cs2, cs3, cs4, cs5, cs6;
};

// (fin des types : ici, glsl.inc et hlsl.inc déclarent les ressources qui s'en servent)
@@SUITE@@

// Compteurs (5 × 4 entiers ; les dessins indirects lisent [4..7], [8..11], [12..15]) :
//  [0] étoiles du complément ; [4..7] étoiles brillantes ; [8..11] aigrettes ; [12..15] reflets ; [16] faibles ;
//  [17] r36 : recul du seuil des reflets (1e-5 magnitude), gardé d'une image à l'autre
#define MAX_AIGRETTES 4096u
#define PC_50AL 15.3300f
#define PC_05AL 0.15330f
#define PC_500UA 0.0024241f
#define MAX_REFLETS 64u
#define ECHELLE_ACC 4194304.0f
#define PLAFOND_ACC 2.5e8f

// ------------------------------------------------------------------ outils
float erfA(float x) {                         // Abramowitz & Stegun 7.1.26 (erreur < 1,5e-7)
    float s = sign(x); x = abs(x);
    float t = 1.0f / (1.0f + 0.3275911f * x);
    float y = 1.0f - (((((1.061405429f * t - 1.453152027f) * t) + 1.421413741f) * t - 0.284496736f) * t + 0.254829592f) * t * exp(-x * x);
    return s * y;
}

// Gaussienne 2D (inverse de covariance A = a11, a12, a22) qui glisse de p0 à p0+d pendant la pose
float noyau(float2 y, float2 d, float3 A) {
    float2 Ad = float2(A.x * d.x + A.y * d.y, A.y * d.x + A.z * d.y);
    float2 Ay = float2(A.x * y.x + A.y * y.y, A.y * y.x + A.z * y.y);
    float a = dot(d, Ad), b = dot(y, Ad), c = dot(y, Ay);
    float nrm = sqrt(max(A.x * A.z - A.y * A.y, 1e-20f)) * (0.5f / PI);
    if (a < 1e-6f) return nrm * exp(-0.5f * c);
    float r = sqrt(2.0f * a);
    return nrm * exp(-0.5f * max(c - b * b / a, 0.0f)) * sqrt(PI / (2.0f * a)) * (erfA((a - b) / r) + erfA(b / r));
}

// r40 (Alex : « un gamma en bosse, il faudrait qu'ils soient en creux ») : le halo n'est plus une gaussienne (un disque au bord doux) mais
// une rampe en creux : nulle au bord (rayon R), elle monte lentement, puis de plus en plus vite vers l'étoile : (1 - r/R)^6 (son choix sur
// une planche en noir et blanc, 28 déc. : « puissance 6 » ; lumière : 2 pi R^2 / 56 pour un point, + 2 R L / 7 le long d'un trait), r étant la
// distance au trait que l'étoile parcourt pendant la pose. Sa lumière vaut 1 en tout. Ni exponentielle ni erf : moins de calcul.
float halo_etoile(float2 y, float2 d, float R) {
    float L2 = dot(d, d), k = L2 > 1e-6f ? clamp(dot(y, d) / L2, 0.0f, 1.0f) : 0.0f;
    float x = max(1.0f - length(y - k * d) / R, 0.0f);
    x = x * x * x;
    return x * x / (PI * R * R / 28.0f + R * sqrt(L2) / 3.5f);
}

float3 sature(float3 c, float s) {
    float l = dot(c, float3(0.2126f, 0.7152f, 0.0722f));
    return max(V3(l) + s * (c - V3(l)), V3(0.0f));
}

float doux(float x) { x = clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
float log10f_(float x) { return log2(x) * 0.30102999566f; }
float morph_roman(float d) { return doux(log10f_(PC_05AL / max(d, 1e-9f)) / 1.8010300f); }
float rot_roman(float d) { return 0.22f * log10f_(1.0f + d * (206264.8f / 500.0f)); }

float chroma_bv(float bv) { return max(doux((0.32f - bv) / 0.57f), doux((bv - 0.40f) / 0.30f)); }
// Teinte vive selon B-V (bleu profond, bleu, blanc pur, jaune doré, orangé, rouge orangé, rouge profond)
float tv_b(int k) {
    return k == 0 ? -0.30f : (k == 1 ? 0.00f : (k == 2 ? 0.36f : (k == 3 ? 0.65f : (k == 4 ? 1.00f : (k == 5 ? 1.40f : 1.90f)))));
}
float3 tv_c(int k) {
    return k == 0 ? float3(0.05f, 0.17f, 1.0f) : (k == 1 ? float3(0.18f, 0.40f, 1.0f) : (k == 2 ? V3(1.0f) :
           (k == 3 ? float3(1.0f, 0.64f, 0.16f) : (k == 4 ? float3(1.0f, 0.52f, 0.10f) :
           (k == 5 ? float3(1.0f, 0.30f, 0.05f) : float3(1.0f, 0.10f, 0.02f))))));
}
float3 teinte_vive(float bv, float force) {
    float3 L = float3(0.2126f, 0.7152f, 0.0722f);
    float3 r = tv_c(0);
    for (int k = 0; k < 6; k++)
        if (bv > tv_b(k)) r = mix(tv_c(k), tv_c(k + 1), clamp((bv - tv_b(k)) / (tv_b(k + 1) - tv_b(k)), 0.0f, 1.0f));
    r /= dot(r, L);
    r = sature(r, (1.0f + (bv < 0.36f ? 0.5f : 0.35f) * chroma_bv(bv)) * max(force, 1.0f));
    return r / max(dot(r, L), 1e-4f);
}
float3 couleur_halo(float3 c, uint i, float taille, float force) {
    float bv = -0.4f + float(i) * (2.4f / 255.0f);
    return mix(c, teinte_vive(bv, force), clamp(taille * force, 0.0f, 1.0f));
}

// Quadrilatère qui couvre la traînée + un rayon r autour (pixels -> clip ; voir CLIP_Y dans glsl.inc et hlsl.inc)
float4 coin(uint vid, float2 q0, float2 d, float r, float W, float H) {
    float L = length(d);
    float2 e1 = L > 1e-3f ? d / L : float2(1.0f, 0.0f);
    float2 e2 = float2(-e1.y, e1.x);
    float sx = (vid & 1u) != 0u ? L + r : -r;
    float sy = (vid & 2u) != 0u ? r : -r;
    float2 c = q0 + e1 * sx + e2 * sy;
    return float4(c.x / W * 2.0f - 1.0f, 1.0f - c.y / H * 2.0f, 0.0f, 1.0f);
}
float4 coin_axe(uint vid, float2 q0, float2 d, float2 e, float ra, float rc, float W, float H) {
    float2 n = float2(-e.y, e.x);
    float2 m = q0 + 0.5f * d;
    float la = ra + 0.5f * abs(dot(d, e)) + 1.0f, lc = rc + 0.5f * abs(dot(d, n)) + 1.0f;
    float sx = (vid & 1u) != 0u ? la : -la, sy = (vid & 2u) != 0u ? lc : -lc;
    float2 c = m + e * sx + n * sy;
    return float4(c.x / W * 2.0f - 1.0f, 1.0f - c.y / H * 2.0f, 0.0f, 1.0f);
}

float alea(uint2 p, uint n) {                          // bruit blanc entier (tramage, décalages)
    uint h = p.x * 1973u + p.y * 9277u + n * 26699u;
    h = (h ^ (h >> 15)) * 2246822519u; h = (h ^ (h >> 13)) * 3266489917u; h ^= h >> 16;
    return float(h) * (1.0f / 4294967296.0f);
}

float hache3(float3 p) {
    p = fract(p * 0.3183099f + float3(0.71f, 0.113f, 0.419f)) * 17.0f;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float bruit3(float3 p) {
    float3 i = floor(p), f = p - i;
    float3 w = f * f * (3.0f - 2.0f * f);
    float a = mix(hache3(i), hache3(i + float3(1.0f, 0.0f, 0.0f)), w.x);
    float b = mix(hache3(i + float3(0.0f, 1.0f, 0.0f)), hache3(i + float3(1.0f, 1.0f, 0.0f)), w.x);
    float c = mix(hache3(i + float3(0.0f, 0.0f, 1.0f)), hache3(i + float3(1.0f, 0.0f, 1.0f)), w.x);
    float d = mix(hache3(i + float3(0.0f, 1.0f, 1.0f)), hache3(i + float3(1.0f, 1.0f, 1.0f)), w.x);
    return mix(mix(a, b, w.y), mix(c, d, w.y), w.z);
}
float fbm3(float3 p, int n) {
    float s = 0.0f, a = 0.5f, t = 0.0f;
    for (int i = 0; i < n; i++) { s += a * bruit3(p); t += a; p = p * 2.03f + float3(1.7f, 9.2f, 3.1f); a *= 0.5f; }
    return s / t;
}
float cellules(float3 p, float t) {
    float3 i = floor(p), f = p - i;
    float dmin = 8.0f;
    for (int z = -1; z <= 1; z++) {
        for (int y = -1; y <= 1; y++) {
            for (int x = -1; x <= 1; x++) {
                float3 g = float3(float(x), float(y), float(z));
                float3 h = float3(hache3(i + g), hache3(i + g + V3(31.7f)), hache3(i + g + V3(71.3f)));
                float3 c = g + V3(0.5f) + 0.4f * sin(t * (V3(0.6f) + h) + 6.2831853f * h);
                float3 dc = c - f;
                dmin = min(dmin, dot(dc, dc));
            }
        }
    }
    return sqrt(dmin);
}

uint pcg(uint v) {
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

// ------------------------------------------------------------------ évaluation d'une étoile (tri et dessin)
struct Eval {
    bool visible, brillante, diffus;
    float2 q0, q1;
    float flux, mapp, var0, va, vb;
    float3 w;
    uint couleur;
    bool visee;
    float dist, taille, Rd, creux, fondu;
};

// r36 (Alex) : la poussière d'une nébuleuse éteint les étoiles qui sont derrière elle (part laissée ; q : pixels, d : pc ; voir gaz_image) ;
// un voile léger ne les cache pas, un nuage sombre les cache presque toutes
#ifdef A_LUT
float passe(float2 q, float d, Uniformes u) {
    float f = clamp((d - u.haut.w) * u.avant.w, 0.0f, 1.0f);
    return f > 0.0f ? 1.0f - 0.92f * f * doux((lire_voile(q / u.p0.xy) - 0.3f) / 0.6f) : 1.0f;
}
#endif

Eval evaluer(Etoile e, Uniformes u) {
    Eval r;
    r.visible = false; r.brillante = false; r.diffus = false;
    r.q0 = V2(0.0f); r.q1 = V2(0.0f); r.flux = 0.0f; r.mapp = 99.0f; r.var0 = 1.0f; r.va = 0.0f; r.vb = 0.0f;
    r.w = V3(0.0f); r.couleur = 0u; r.visee = false; r.dist = 1.0e9f; r.taille = 0.0f;
    r.Rd = 0.0f; r.creux = 0.0f; r.fondu = 1.0f;
    float3 p = e.p;
    float3 v1 = p - u.pos.xyz, v0 = p - u.posAv.xyz;
    int place = -1;
    if (((e.k >> 16) & 3u) == 3u) {
        if (u.p9.w > 1.5f && e.k == u.n1.w) place = 0;
        else if (u.p14.w > 1.5f && e.k == u.n2.x) place = 1;
        else if (u.p15.w > 1.5f && e.k == u.n2.y) place = 2;
    }
    bool visee = place >= 0;
    if (visee) { v1 = p; v0 = p + u.p12.xyz; }
    float3 c1 = float3(dot(v1, u.droite.xyz), dot(v1, u.haut.xyz), dot(v1, u.avant.xyz));
    float3 c0 = float3(dot(v0, u.droiteAv.xyz), dot(v0, u.hautAv.xyz), dot(v0, u.avantAv.xyz));
    if (c1.z < 1e-7f || c0.z < 1e-7f) return r;
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    r.q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    r.q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    float m = visee ? 1.0e6f : u.p3.z;
    float2 mn = min(r.q0, r.q1), mx = max(r.q0, r.q1);
    if (mx.x < -m || mx.y < -m || mn.x > W + m || mn.y > H + m) return r;

    uint k = e.k;
    float M = float(k & 0xFFFFu) * 0.001f - 20.0f;
    r.diffus = (k >> 31) != 0u;
    float dist = max(length(v1), 1e-6f);
    r.dist = dist;
    float flux0 = exp2(-1.3287712f * M) * (100.0f / (dist * dist));
#ifdef A_LUT
    if (!visee) flux0 *= passe(r.q1, dist, u);
#endif
    r.mapp = -2.5f * log10f_(max(flux0, 1e-30f));
    float flux = flux0 * u.p0.w * (r.diffus ? u.p2.z : 1.0f);
    float fs = u.p1.x * 2.0f * PI * u.p1.y;
    if (!r.diffus && flux > fs) flux *= pow(flux / fs, u.p4.w - 1.0f);
    if (visee && flux > 400.0f) flux = 400.0f * (1.0f + 0.25f * log(flux / 400.0f));
    flux = min(flux, 3.0e4f);
    if (flux < u.p6.z * u.p1.x) return r;
    r.flux = flux;
    float R = exp2(float((k >> 24) & 0x7Fu) * 0.125f - 4.0f);
    float D = r.diffus ? 0.0f : min(u.p3.y, u.p3.x * pow(R, 0.3333333f) / dist);
    r.var0 = u.p1.y + D * D * 0.0625f;
    float g = r.diffus ? 1.0f : clamp(exp2(1.3287712f * (u.p4.y - M) * u.p4.x), 1.0f, u.p4.z);
    float l = pow(g, 0.5f);
    r.va = u.p1.w * l; r.vb = u.p2.y * l;
    r.w = flux * float3(max(1.0f - u.p1.z - u.p2.x, 0.0f), u.p1.z * g, u.p2.x * g);
    // r23 : halos selon les regles du jeu de donnees : etoile plus bleue que p13.x (B-V), ou plus lumineuse que p13.w
    // (magnitude absolue), ou plus brillante a l'ecran que p18.w ; coeur inchange ; l'etoile visee les garde toujours
    if (!visee && !(float((k >> 16) & 0xFFu) * (2.4f / 255.0f) - 0.4f < u.p13.x || M < u.p13.w || r.mapp < u.p18.w)) {
        r.w.y = 0.0f; r.w.z = 0.0f;
    }
    if (visee) {
        float coeur = place == 0 ? u.p11.w : (place == 1 ? u.p16.x : u.p16.y);
        float halos = (place == 0 ? u.p9.w : (place == 1 ? u.p14.w : u.p15.w)) - 2.0f;
        r.w.x *= 1.0f - coeur;
        r.fondu = 1.0f - halos;
        r.flux *= 1.0f - halos;
        r.taille = place == 0 ? u.p13.z : (place == 1 ? u.p16.z : u.p16.w);
        r.Rd = place == 0 ? u.p17.x : (place == 1 ? u.p17.y : u.p17.z);
        r.creux = place == 0 ? u.p18.x : (place == 1 ? u.p18.y : u.p18.z);
    }
    r.couleur = (k >> 16) & 0xFFu;
    r.visee = visee;
    r.visible = true;
    r.brillante = r.w.x / (2.0f * PI * r.var0) > u.p3.w * u.p1.x || D > u.p11.z || visee;
    return r;
}

#ifdef A_LUT
float3 couleur_etoile(uint i, Uniformes u) {
    float froide = doux((float(i) - 170.0f) / 85.0f);
    return sature(lire_lut(i).xyz, u.p2.w * (1.0f + u.p6.w * froide));
}
#endif

// ------------------------------------------------------------------ calculs (compute)
#ifdef ETAPE_RAZ
void cs_raz() {
    ecrire_args(0u, 0u); ecrire_args(1u, 0u); ecrire_args(2u, 0u); ecrire_args(3u, 0u);
    ecrire_args(4u, 4u); ecrire_args(5u, 0u); ecrire_args(6u, 0u); ecrire_args(7u, 0u);
    ecrire_args(8u, 4u); ecrire_args(9u, 24u); ecrire_args(10u, 0u); ecrire_args(11u, 0u);
    ecrire_args(12u, 4u); ecrire_args(13u, 0u); ecrire_args(14u, 0u); ecrire_args(15u, 0u);
    ecrire_args(16u, 0u); ecrire_args(18u, 0u); ecrire_args(19u, 0u);
}
#endif

#ifdef ETAPE_BORNER
void cs_borner(Uniformes u) {
    ecrire_args(5u, min(lire_args(5u), u.n0.y));
    // r36 (Alex : les reflets clignotaient dans le Double amas de Persée) : 16 étoiles au plus en avaient, prises au hasard à chaque
    // image. Maintenant les 6 à 9 plus brillantes : leur seuil recule ou revient en douceur selon leur nombre (n2.w : microsecondes)
    float n = float(lire_args(13u) / 6u), v = n > 9.0f ? 2.5f * log2(n / 9.0f) : (n < 6.0f ? -0.8f : 0.0f);
    ecrire_args(17u, uint(clamp(float(lire_args(17u)) + v * 0.1f * float(u.n2.w), 0.0f, 3.0e6f)));
    ecrire_args(13u, min(lire_args(13u), 6u * MAX_REFLETS));
}
#endif

#ifdef ETAPE_EFFACER
void cs_effacer(uint i, uint n) { if (i < n) ecrire_acc(i, 0u); }
#endif

#ifdef ETAPE_COMPLEMENT
// Complément procédural : étoiles que le catalogue du jeu n'a pas (surtout des naines rouges ; r23 : de toutes les
// couleurs là où le jeu a été réduit), dans une sphère autour de la caméra
void cs_complement(uint gid, Uniformes u) {
    int N = int(u.n0.w);
    if (N <= 0) return;
    uint L = uint(2 * N + 1);
    if (gid >= L * L * L) return;
    int3 o = int3(int(gid % L), int((gid / L) % L), int(gid / (L * L))) - int3(N, N, N);
    float S = u.p7.x, Rs = u.p7.y;
    int3 c = int3(floor(u.pos.xyz / S)) + o;
    float3 coinC = float3(c) * S;
    float3 centre = coinC + V3(0.5f * S);
    if (length(centre - u.pos.xyz) > Rs + 0.87f * S) return;
    float Rg = length(float2(centre.x - 8200.0f, centre.y));
    float z = abs(centre.z);
    float rho = u.p7.z * exp(-(Rg - 8200.0f) / 2600.0f) * (0.88f * exp(-z / 300.0f) + 0.12f * exp(-z / 900.0f));
    uint s = pcg(uint(c.x) * 73856093u ^ uint(c.y) * 19349663u ^ uint(c.z) * 83492791u);
    s = pcg(s);
    float lam = rho * S * S * S;
    int n = min(int(lam + float(s) * (1.0f / 4294967296.0f)), 4000);
    for (int j = 0; j < n; j++) {
        float a[7];
        for (int q = 0; q < 7; q++) { s = pcg(s); a[q] = float(s) * (1.0f / 4294967296.0f); }
        float3 p = coinC + S * float3(a[0], a[1], a[2]);
        float dcam = length(p - u.pos.xyz);
        if (dcam > Rs) continue;
        float M, bv, lr;
        if (a[4] < u.p8.y) {
            M = 11.0f + 4.5f * a[3]; bv = 0.5f * a[5]; lr = -6.3f;
        } else {
            // r23 : table de M -5 a 17,5, quantiles au cube (lumineuses bien resolues) ; t.w : part de geantes rouges
            float x = pow(max(a[3], 1.0e-9f), 0.3333333f) * 63.0f;
            int i = min(int(x), 62);
            float4 t = mix(lire_fdl(uint(i)), lire_fdl(uint(i + 1)), x - float(i));
            M = t.x; bv = t.y + 0.08f * (a[5] - 0.5f); lr = t.z;
            if (a[6] < t.w) { bv = clamp(1.05f - 0.09f * M, 0.85f, 1.4f) + 0.3f * (a[5] - 0.5f); lr = 0.593f - 0.6644f * (M - 4.83f); }
        }
        float dsol = max(length(p), 1.0f);
        float Gsol = M + 5.0f * log10f_(dsol * 0.1f) + u.p8.x * dsol;
        float sig = 0.01f * pow(40.0f, max(Gsol - 13.0f, 0.0f) / 7.0f);
        float prec = Gsol < u.p7.w ? u.p8.w : u.p8.z;
        if (Gsol < 20.7f && dsol < 1000.0f * prec / sig) {
            // r23 : Gaia DR4 a cette etoile ; le jeu l'a-t-il gardee ? (regles de reduire_ciel.py) Sinon on la recree.
            if (M + 5.0f * log10f_(dsol * 0.1f) <= u.p19.x || dsol <= u.p19.y || M <= u.p19.z) continue;
            float rb = u.p19.w;
            if ((u.b0.w > 0.5f && length(p - u.b0.xyz) <= rb) || (u.b1.w > 0.5f && length(p - u.b1.xyz) <= rb)
                || (u.b2.w > 0.5f && length(p - u.b2.xyz) <= rb) || (u.b3.w > 0.5f && length(p - u.b3.xyz) <= rb)) continue;
        }
        float fondu = doux((Rs - dcam) / (0.3f * Rs));
        if (fondu <= 0.001f) continue;
        float Me = M - 2.5f * log10f_(fondu);
        uint idx = ajouter_args(0u, 1u);
        if (idx >= u.n0.z) continue;
        uint qm = uint(clamp((Me + 20.0f) * 1000.0f, 0.0f, 65535.0f));
        uint qc = uint(clamp((bv + 0.4f) / 2.4f * 255.0f + 0.5f, 0.0f, 255.0f));
        uint qr = uint(clamp((lr + 4.0f) * 8.0f + 0.5f, 0.0f, 127.0f));
        Etoile e;
        e.p = p;
        e.k = qm | ((qc & 0xFEu) << 16) | (qr << 24);
        ecrire_comp(idx, e);
    }
}
#endif

#ifdef ETAPE_TRIER
// Étoile du catalogue (8 octets : lo = s.x, hi = s.y) -> forme décodée (voir GaiaVoyage.metal)
Etoile decoder(uint2 s, uint rang, Feuille f, uint feuille) {
    uint x = s.x & 0x1FFFFu, y = (s.x >> 17) | ((s.y & 3u) << 15), z = (s.y >> 2) & 0x1FFFFu;
    float3 q = float3(float(x), float(y), float(z)) * (1.0f / 65535.5f) - V3(1.0f);
    float3 p = f.c.xyz + q * f.c.w;
    uint lo = 0u, hi = 31u;
    while (lo < hi) {
        uint m = (lo + hi) >> 1;
        if (lire_table(32u * feuille + m) > rang) hi = m; else lo = m + 1u;
    }
    uint fr = (s.y >> 19) & 15u;
    uint m9 = lo >= 1u ? 16u * (3u + lo) + fr : (fr << 2) + 2u;
    uint c6 = (s.y >> 23) & 63u;
    uint qm = uint((6.0f + 0.0625f * float(m9)) * 1000.0f + 0.5f);
    Etoile e;
    e.p = p;
    e.k = qm | ((c6 * 4u + 2u) << 16) | (lire_rayon((min(m9, 511u) << 6) | c6) << 24) | (((s.y >> 29) & 1u) << 31);
    return e;
}

void deposer(uint W, uint H, float2 q, float3 e, bool simple) {
    if (simple) {
        int x = int(floor(q.x)), y = int(floor(q.y));
        if (x < 0 || y < 0 || x >= int(W) || y >= int(H)) return;
        uint k = (uint(y) * W + uint(x)) * 3u;
        uint3 v = uint3(min(e * ECHELLE_ACC, V3(PLAFOND_ACC)) + V3(0.5f));
        if (v.x > 0u) ajouter_acc(k, v.x);
        if (v.y > 0u) ajouter_acc(k + 1u, v.y);
        if (v.z > 0u) ajouter_acc(k + 2u, v.z);
        return;
    }
    float2 b = q - V2(0.5f), f0 = floor(b), t = b - f0;
    int x0 = int(f0.x), y0 = int(f0.y);
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < 2; i++) {
            int x = x0 + i, y = y0 + j;
            if (x < 0 || y < 0 || x >= int(W) || y >= int(H)) continue;
            float w = (i == 1 ? t.x : 1.0f - t.x) * (j == 1 ? t.y : 1.0f - t.y);
            uint3 v = uint3(min(e * (w * ECHELLE_ACC), V3(PLAFOND_ACC)) + V3(0.5f));
            uint k = (uint(y) * W + uint(x)) * 3u;
            if (v.x > 0u) ajouter_acc(k, v.x);
            if (v.y > 0u) ajouter_acc(k + 1u, v.y);
            if (v.z > 0u) ajouter_acc(k + 2u, v.z);
        }
    }
}

void deposer3(uint W, uint H, float2 q, float3 e, float var) {
    int2 c = int2(floor(q));
    float w[9];
    float somme = 0.0f;
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            float2 d = float2(float(c.x + i - 1) + 0.5f, float(c.y + j - 1) + 0.5f) - q;
            w[j * 3 + i] = exp(-0.5f * dot(d, d) / var);
            somme += w[j * 3 + i];
        }
    }
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            int x = c.x + i - 1, y = c.y + j - 1;
            if (x < 0 || y < 0 || x >= int(W) || y >= int(H)) continue;
            uint3 v = uint3(min(e * (w[j * 3 + i] / somme * ECHELLE_ACC), V3(PLAFOND_ACC)) + V3(0.5f));
            uint k = (uint(y) * W + uint(x)) * 3u;
            if (v.x > 0u) ajouter_acc(k, v.x);
            if (v.y > 0u) ajouter_acc(k + 1u, v.y);
            if (v.z > 0u) ajouter_acc(k + 2u, v.z);
        }
    }
}

// Tri : une étoile par fil (sans fonctions de groupe SIMD : un compte par étoile, comme SANS_SIMD sur le Mac)
void cs_trier(uint i, Uniformes u) {
    Etoile e;
    e.p = u.pos.xyz; e.k = 0u;
    bool existe = false;
    // 0.20 : les 3 étoiles principales ont leurs places réservées dans la liste des aigrettes (0, 1, 2 : jamais
    // perdues quand la liste est pleine) ; vides d'abord (une étoile sur la caméra n'est jamais dessinée)
    uint p0 = u.n0.x + u.n0.z;
    bool principale = i >= p0 && i < p0 + 3u;
    if (principale) ecrire_aigrette(i - p0, e);
    float seuilR = u.p6.y + 1.2f - 1e-5f * float(lire_args(17u));      // r36 : seuil des reflets, laissé à vs_reflet au bout de la liste
    if (i == 0u) { Etoile s; s.p = V3(seuilR); s.k = 0u; ecrire_reflet(MAX_REFLETS, s); }
    if (i < u.n0.x && u.n1.x > 0u) {
        uint lo = 0u, hi = u.n1.x - 1u;
        while (lo < hi) {
            uint m = (lo + hi + 1u) >> 1;
            if (lire_sel(m).y <= i) lo = m; else hi = m - 1u;
        }
        uint2 sl = lire_sel(lo);
        Feuille f = lire_feuille(sl.x);
        uint rang = i - sl.y;
        e = decoder(lire_cat(f.se.x + rang), rang, f, sl.x);
        existe = true;
    } else if (i >= u.n0.x && i < u.n0.x + u.n0.z) {
        uint j = i - u.n0.x;
        if (j < min(lire_args(0u), u.n0.z)) { e = lire_comp(j); existe = true; }
    } else if (i >= u.n0.x + u.n0.z && i < u.n0.x + u.n0.z + 3u) {
        uint j = i - u.n0.x - u.n0.z;
        float4 q = j == 0u ? u.p9 : (j == 1u ? u.p14 : u.p15);
        if (q.w > 1.5f) {
            e.p = q.xyz; e.k = j == 0u ? u.n1.w : (j == 1u ? u.n2.x : u.n2.y); existe = true;
        }
    }
    if (existe && u.p10.w > 0.0f && i < u.n0.x + u.n0.z) {
        float3 dp = e.p - u.p10.xyz;
        float M = float(e.k & 0xFFFFu) * 0.001f - 20.0f;
        if (dot(dp, dp) < u.p10.w * u.p10.w && abs(M - u.p11.x) < u.p11.y) existe = false;
    }
    Eval v = evaluer(e, u);
    v.visible = v.visible && existe;
    bool faible = v.visible && !v.brillante, forte = v.visible && v.brillante;
    uint bb = 0u;
    if (faible) ajouter_args(16u, 1u);
    if (forte) bb = ajouter_args(5u, 1u);
    if (faible) {
        float3 e3 = v.flux * couleur_etoile(v.couleur, u);
        if (v.w.x / (2.0f * PI * v.var0) > 0.15f * u.p1.x) deposer3(u.n1.y, u.n1.z, v.q1, e3, v.var0);
        else deposer(u.n1.y, u.n1.z, v.q1, e3, v.flux < 0.1f * u.p1.x);
    }
    if (!forte) return;
    if (bb < u.n0.y) ecrire_brillante(bb, e);
    else deposer3(u.n1.y, u.n1.z, v.q1, v.flux * couleur_etoile(v.couleur, u), v.var0);
    if (v.diffus) return;
    if ((v.mapp < u.p5.z || v.dist < PC_50AL) && u.p5.x > 0.0f) {
        if (principale) ecrire_aigrette(i - p0, e);    // 0.20 : places 0 à 2 gardées aux étoiles principales
        else {
            uint a = ajouter_args(9u, 8u) / 8u;
            if (a < MAX_AIGRETTES) ecrire_aigrette(a, e);
        }
    }
    if (v.mapp < min(u.p6.y, seuilR) && u.p6.x > 0.0f) {
        uint c = ajouter_args(13u, 6u) / 6u;
        if (c < MAX_REFLETS) ecrire_reflet(c, e);
    }
}
#endif

// ------------------------------------------------------------------ étoiles brillantes : tache gaussienne
struct Tache {
    float4 position;
    float2 p0, d;
    float3 a, v, w, couleur, couleurHalo;
    float2 creux;
};

Tache vide() {
    Tache t;
    t.position = float4(2.0f, 2.0f, 0.0f, 1.0f);
    t.p0 = V2(0.0f); t.d = V2(0.0f); t.a = V3(0.0f); t.v = V3(0.0f); t.w = V3(0.0f);
    t.couleur = V3(0.0f); t.couleurHalo = V3(0.0f); t.creux = V2(0.0f);
    return t;
}

#ifdef ETAPE_VS_ETOILE
Tache vs_etoile(uint vid, uint iid, Uniformes u) {
    if (iid >= u.n0.y) return vide();
    Eval v = evaluer(lire_liste(iid), u);
    if (!v.visible) return vide();
    float s = u.p1.x * 0.2f;
    float r = 3.0f * sqrt(v.var0);
    float va = v.var0 + v.va, vb = v.var0 + v.vb;
    float3 w = v.w;
    float pa = w.y / (2.0f * PI * va), pb = w.z / (2.0f * PI * vb);
    if (v.visee) {
        if (v.Rd > 0.0f) {
            float sa = sqrt(va) * (pa > 0.5f ? sqrt(2.0f * log(pa / 0.35f)) : 0.845f);
            float s4 = 4.0f * u.p1.x;
            float sb = sqrt(vb) * (pb > 2.0f * s4 ? sqrt(2.0f * log(pb / s4)) : 1.18f);
            float k1 = 1.0f + (1.05f * v.Rd / sa) * (1.05f * v.Rd / sa), k2 = 1.0f + (3.5f * v.Rd / sb) * (3.5f * v.Rd / sb);
            va *= k1; vb *= k2;
            w.y *= k1; w.z *= k2;
        }
        w.y *= v.fondu; w.z *= v.fondu;
        pa = w.y / (2.0f * PI * va); pb = w.z / (2.0f * PI * vb);
    }
    float L = length(v.q1 - v.q0);
    pa *= min(1.0f, sqrt(2.0f * PI * va) / max(L, 1e-3f));
    pb *= min(1.0f, sqrt(2.0f * PI * vb) / max(L, 1e-3f));
    // r24 (demande d'Alex) : rien ne se cumule. Un halo n'est dessiné que s'il se voit (son pic dépasse le seuil
    // visible, soit 2 px de diamètre vu ; fondu de 0,5 à 1,5 fois le seuil). Dès que la croix est là (aigrettes
    // selon l'éclat ou la proximité), elle remplace le grand halo ; il ne reste que le petit, qui fait partie de
    // son dessin et de celui de Roman. Étoile principale : inchangée (ses halos suivent son disque).
    if (!v.visee) {
        float fa = doux(pa / u.p1.x - 0.5f), fb = doux(pb / u.p1.x - 0.5f);
        if (u.p5.x > 0.0f && !v.diffus)
            fb *= 1.0f - max(doux((u.p5.z - v.mapp) / 2.0f), doux((PC_50AL - v.dist) / (0.12f * PC_50AL)));
        w.y *= fa; w.z *= fb; pa *= fa; pb *= fb;
    }
    // r40 : halos en rampe (halo_etoile) ; leur rayon : 0,9 fois celui où la gaussienne d'avant cessait de se voir (10 % plus petits, demandé ;
    // 19 % de pixels en moins). Même lumière en tout ; les halos qui se voient restent les mêmes (fondus ci-dessus, jugés comme avant).
    float ra = 0.0f, rb = 0.0f;
    if (pa > s) { ra = max(0.9f * sqrt(2.0f * va * log(pa / s)), 1.2f * sqrt(va)); r = max(r, ra); } else w.y = 0.0f;
    if (pb > s) { rb = max(0.9f * sqrt(2.0f * vb * log(pb / s)), 1.2f * sqrt(vb)); r = max(r, rb); } else w.z = 0.0f;
    r = min(r, v.visee ? 2.0f * max(u.p0.x, u.p0.y) : u.p3.z);
    Tache t;
    t.position = coin(vid, v.q0, v.q1 - v.q0, r, u.p0.x, u.p0.y);
    t.p0 = v.q0; t.d = v.q1 - v.q0;
    t.a = float3(1.0f / v.var0, 0.0f, 1.0f / v.var0);
    t.v = float3(ra, rb, v.var0);
    t.w = w;
    t.creux = float2(v.Rd, v.visee ? v.creux : 0.0f);
    t.couleur = couleur_etoile(v.couleur, u);
    float taille = v.visee ? v.taille : doux((u.p5.z - v.mapp - 4.0f) / 6.0f);
    t.couleurHalo = couleur_halo(t.couleur, v.couleur, taille, u.p13.y);
    return t;
}
#endif

#ifdef ETAPE_VS_AIGRETTE
float axe_roman(uint q) { return q == 0u ? 90.0f : (q == 1u ? 30.0f : 150.0f); }

Tache vs_aigrette(uint vid, uint iid, Uniformes u) {
    uint j = iid / 8u, k = iid % 8u;
    if (j >= MAX_AIGRETTES) return vide();
    Etoile et = lire_liste(j);
    Eval v = evaluer(et, u);
    if (!v.visible || v.diffus) return vide();
    if (v.visee && k >= 2u) return vide();             // 0.20 : étoile principale : Roman dans la passe finale
    float exces = u.p5.z - v.mapp;
    float forceM = doux(exces / 2.0f);
    float forceD = doux((PC_50AL - v.dist) / (0.12f * PC_50AL));
    if (forceM <= 0.0f && forceD <= 0.0f) return vide();
    float Rr = exp2(float((et.k >> 24) & 0x7Fu) * 0.125f - 4.0f);
    float dR = v.dist / max(1.0f, Rr * (1.0f / 18.0f));
    float m = mix(doux((exces - 6.0f) / 4.0f), morph_roman(dR), forceD);
    float part = k < 2u ? 1.0f - m : 0.55f * m;
    if (part <= 0.002f) return vide();
    float s1 = u.p1.x, s = s1 * 0.2f;
    float vc = (k < 2u ? 0.36f : 0.22f) * u.p11.z * u.p11.z + v.var0;
    float lg = k < 2u ? 1.0f : 1.25f;
    float Ls = min(u.p5.y * (1.0f + 0.25f * exces), 150.0f * u.p11.z) * lg;
    float vl = Ls * Ls + v.var0;
    float w = v.flux * u.p5.x * forceM * part * (1.0f + 0.8f * doux((111.0f - float(v.couleur)) / 70.0f));
    float pic = w / (2.0f * PI * sqrt(vl * vc));
    float s4 = 4.0f * s1;
    float xm = pic > s4 ? sqrt(2.0f * vl * log(pic / s4)) : 0.0f;
    if (forceD > 0.0f) {
        float va = v.var0 + v.va, vb = v.var0 + v.vb;
        float pa = v.w.y / (2.0f * PI * va), pb = v.w.z / (2.0f * PI * vb);
        float rh = 2.0f * sqrt(v.var0);
        if (pa > s4) rh = max(rh, sqrt(2.0f * va * log(pa / s4)));
        if (pb > s4) rh = max(rh, sqrt(2.0f * vb * log(pb / s4)));
        float g = doux(log10f_(PC_50AL / max(v.dist, 1e-9f)) / max(log10f_(PC_50AL / (PC_05AL * max(v.dist / dR, 1.0f))), 0.3f));
        float b = doux((7.5f - v.mapp) / 3.5f);
        float Q0 = 1.0f + (50.0f + 150.0f * g) * (0.25f + 0.75f * b);
        float xd = (max(rh * (1.4f + 1.2f * g), (12.0f + 50.0f * g) * b * u.p11.z) + 1.5f * v.Rd) * lg;
        float vld = xd * xd / (2.0f * log(Q0 / 4.0f));
        float picd = Q0 * s1 * forceD * part * v.fondu * (1.0f + 1.5f * v.creux);
        float xdn = picd > s4 ? sqrt(2.0f * vld * log(picd / s4)) : 0.0f;
        if (xdn > xm) { vl = vld; pic = picd; }
        if (v.visee && v.creux > 0.0f) {
            vl = mix(vl, vld, v.creux);
            pic = exp(mix(log(max(pic, 1e-30f)), log(max(picd, 1e-30f)), v.creux));
        }
        w = pic * 2.0f * PI * sqrt(vl * vc);
    }
    if (pic <= s) return vide();
    float ang;
    if (k < 2u) ang = u.p5.w + float(k) * (0.5f * PI);
    else {
        uint q = k - 2u;
        ang = u.p5.w - 0.25f * PI + (axe_roman(q / 2u) + ((q & 1u) != 0u ? 12.5f : -12.5f)) * (PI / 180.0f) + rot_roman(dR);
    }
    float2 e = float2(cos(ang), sin(ang)), n = float2(-e.y, e.x);
    float3 A = float3(e.x * e.x / vl + n.x * n.x / vc, e.x * e.y / vl + n.x * n.y / vc, e.y * e.y / vl + n.y * n.y / vc);
    float lp = log(pic / s);
    float r = min(sqrt(2.0f * vl * lp), v.visee ? 2.0f * max(u.p0.x, u.p0.y) : u.p3.z);
    Tache t;
    t.position = coin_axe(vid, v.q0, v.q1 - v.q0, e, r, sqrt(2.0f * vc * lp), u.p0.x, u.p0.y);
    t.p0 = v.q0; t.d = v.q1 - v.q0;
    t.a = A; t.v = V3(0.0f); t.w = float3(w, 0.0f, 0.0f);
    t.creux = float2(v.Rd, v.visee ? v.creux : 0.0f);
    float taille = v.visee ? v.taille : doux((exces - 4.0f) / 6.0f);
    t.couleur = couleur_halo(couleur_etoile(v.couleur, u), v.couleur, taille, u.p13.y);
    t.couleurHalo = t.couleur;
    return t;
}
#endif

#ifdef ETAPE_FS_TACHE
float4 fs_tache(Tache t, float2 pos) {
    float2 y = pos - t.p0;
    float e = t.w.x * noyau(y, t.d, t.a);
    float h = 0.0f;                                         // 0.13 : les halos ont leur couleur
    if (t.w.y > 0.0f) h += t.w.y * halo_etoile(y, t.d, t.v.x);
    if (t.w.z > 0.0f) h += t.w.z * halo_etoile(y, t.d, t.v.y);
    float3 x = t.couleur * e + t.couleurHalo * h;
    if (t.creux.y > 0.0f) {
        float rr = length(y - t.d);
        x *= 1.0f - t.creux.y * (1.0f - doux((rr - t.creux.x + 1.0f) / 2.0f));
    }
    return float4(x, 0.0f);
}
#endif

// ------------------------------------------------------------------ reflets d'objectif (discrets)
float reflet_t(uint k) { return k == 0u ? -0.30f : (k == 1u ? -0.62f : (k == 2u ? -1.00f : (k == 3u ? -1.38f : (k == 4u ? 0.42f : 0.78f)))); }
float reflet_r(uint k) { return k == 0u ? 0.022f : (k == 1u ? 0.050f : (k == 2u ? 0.030f : (k == 3u ? 0.100f : (k == 4u ? 0.016f : 0.040f)))); }
float3 reflet_c(uint k) {
    return k == 0u ? float3(1.00f, 0.75f, 0.45f) : (k == 1u ? float3(0.45f, 0.85f, 1.00f) : (k == 2u ? float3(0.80f, 1.00f, 0.60f) :
           (k == 3u ? float3(0.65f, 0.55f, 1.00f) : (k == 4u ? float3(1.00f, 0.95f, 0.85f) : float3(0.50f, 1.00f, 0.85f)))));
}
struct Reflet { float4 position; float2 centre; float rayon; float3 e; };

#ifdef ETAPE_VS_REFLET
Reflet vs_reflet(uint vid, uint iid, Uniformes u) {
    Reflet o;
    o.position = float4(2.0f, 2.0f, 0.0f, 1.0f); o.centre = V2(0.0f); o.rayon = 1.0f; o.e = V3(0.0f);
    uint j = iid / 6u, k = iid % 6u;
    if (j >= MAX_REFLETS) return o;
    Eval v = evaluer(lire_liste(j), u);
    if (!v.visible || v.diffus) return o;
    float2 C = float2(u.p0.x, u.p0.y) * 0.5f;
    float2 rel = (v.q1 - C) / C;
    float dedans = doux((1.3f - max(abs(rel.x), abs(rel.y))) / 0.3f);
    float force = doux((u.p6.y - v.mapp) / 3.0f) * doux((lire_liste(MAX_REFLETS).p.x - v.mapp) / 1.2f) * dedans;
    if (force <= 0.0f) return o;
    float2 g = C + (v.q1 - C) * reflet_t(k);
    float R = reflet_r(k) * u.p0.y;
    float sx = (vid & 1u) != 0u ? R : -R, sy = (vid & 2u) != 0u ? R : -R;
    float2 c = g + float2(sx, sy);
    o.position = float4(c.x / u.p0.x * 2.0f - 1.0f, 1.0f - c.y / u.p0.y * 2.0f, 0.0f, 1.0f);
    o.centre = g; o.rayon = R;
    o.e = u.p6.x * force * reflet_c(k) * sature(lire_lut(v.couleur).xyz, 0.6f) * (1.0f + 0.8f * doux((111.0f - float(v.couleur)) / 70.0f));
    return o;
}
#endif

#ifdef ETAPE_FS_REFLET
float4 fs_reflet(Reflet r, float2 pos) {
    float d = length(pos - r.centre) / r.rayon;
    float bord = doux((1.0f - d) / 0.18f);
    return float4(r.e * bord * (0.55f + 0.45f * d * d), 0.0f);
}
#endif

// ------------------------------------------------------------------ lueurs des étoiles non lues
#ifdef ETAPE_VS_LUEUR
Tache vs_lueur(uint vid, uint iid, Uniformes u) {
    Lueur L = lire_lueur(iid);
    float3 v1 = L.c.xyz - u.pos.xyz, v0 = L.c.xyz - u.posAv.xyz;
    float3 c1 = float3(dot(v1, u.droite.xyz), dot(v1, u.haut.xyz), dot(v1, u.avant.xyz));
    float3 c0 = float3(dot(v0, u.droiteAv.xyz), dot(v0, u.hautAv.xyz), dot(v0, u.avantAv.xyz));
    if (c1.z < 1e-3f || c0.z < 1e-3f) return vide();
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float2 q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    float2 q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    float flux = min(L.l.x * (100.0f / max(dot(v1, v1), 1e-6f)) * u.p0.w, 3.0e4f) * passe(q1, length(v1), u);
    float sp = f * L.c.w / c1.z;
    float var = u.p1.y + sp * sp;
    float s = 0.001f * u.p1.x;
    float pic = flux / (2.0f * PI * var);
    if (pic <= s || sp > 0.25f * H) return vide();
    float r = min(min(sqrt(2.0f * var * log(pic / s)), 3.5f * sqrt(var)), 0.25f * H);
    Tache t;
    t.position = coin(vid, q0, q1 - q0, r, W, H);
    t.p0 = q0; t.d = q1 - q0;
    t.a = float3(1.0f / var, 0.0f, 1.0f / var);
    t.v = V3(0.0f);
    t.w = float3(flux, 0.0f, 0.0f);
    t.couleur = couleur_etoile(uint(L.l.y) & 0xFFu, u);
    t.couleurHalo = t.couleur;
    t.creux = V2(0.0f);
    return t;
}
#endif

// ------------------------------------------------------------------ étoile résolue (destination toute proche)
float3 tourner_y(float3 n, float a) {
    float c = cos(a), s = sin(a);
    return float3(c * n.x + s * n.z, n.y, -s * n.x + c * n.z);
}

float3 surface_etoile(float3 n, float3 v, float pix, Disque d) {
    float t = d.p.y;
    int detail = int(d.m.y + 0.5f);
    float mu = clamp(-dot(n, v), 0.0f, 1.0f);
    float3 m = tourner_y(n, d.r.x);
    float k = d.p.x;
    float cel = cellules(m * k, t * 0.25f);
    float gr = detail >= 1 ? fbm3(m * (k * 3.0f) + V3(t * 0.04f), 3) : 0.5f;
    float net = 1.0f - doux((k * pix - 0.12f) / 0.25f), net3 = 1.0f - doux((3.0f * k * pix - 0.12f) / 0.25f);
    gr = mix(0.5f, gr, net3);
    float conv = mix(0.67f, clamp(1.15f - 1.1f * cel, 0.0f, 1.0f) * 0.75f + 0.45f * gr, net);
    float limb = max(1.0f - d.p.z * (1.0f - mu) - 0.2f * (1.0f - mu) * (1.0f - mu), 0.05f);
    float ctr = k < 3.0f ? 1.0f : 0.75f;
    float I = limb * (1.3f - ctr + ctr * conv);
    if (d.r.y > 0.5f && detail >= 1) {
        float lat = abs(m.y);
        float ceinture = doux((lat - 0.05f) / 0.08f) * (1.0f - doux((lat - 0.40f) / 0.10f));
        float act = doux((fbm3(m * 1.6f + float3(d.m.x * 37.0f, 0.0f, 0.0f), 2) - 0.48f) / 0.10f) * ceinture;
        float sp = fbm3(m * 9.0f + float3(0.0f, d.m.x * 13.0f, 0.0f), 3) * act;
        float pen = doux((sp - 0.47f) / 0.04f);
        float omb = doux((sp - 0.56f) / 0.03f);
        float fil = detail >= 2 ? 0.75f + 0.25f * bruit3(m * 120.0f) : 0.85f;
        I *= mix(1.0f, mix(0.55f * fil, 0.06f, omb), pen);
        float fac = doux((sp - 0.36f) / 0.08f) * (1.0f - pen) * (1.0f - mu);
        I *= 1.0f + 0.8f * fac;
    }
    float3 col = d.col.xyz * I;
    if (d.r.z > 0.0f) {
        float J;
        float3 sombre, orange, jaune;
        if (d.m.w > 0.5f) {
            float pl = detail >= 1 ? doux((fbm3(m * 2.2f + float3(0.0f, d.m.x * 11.0f, 0.0f), 2) - 0.55f) / 0.12f) : 0.0f;
            J = I * 0.85f * (1.0f + 0.5f * pl);
            sombre = float3(0.40f, 0.10f, 0.0f); orange = float3(1.0f, 0.55f, 0.10f); jaune = float3(1.0f, 0.92f, 0.62f);
        } else {
            float fl = detail >= 2 ? (1.0f - abs(2.0f * fbm3(m * 5.0f + float3(t * 0.01f, 0.0f, 0.0f), 3) - 1.0f))
                       * doux((fbm3(m * 1.3f + float3(7.0f, d.m.x * 3.0f, 0.0f), 2) - 0.52f) / 0.08f) : 0.0f;
            float mo = detail >= 2 ? 0.80f + 0.40f * fbm3(m * 14.0f + float3(0.0f, 0.0f, t * 0.03f), 2) : 1.0f;
            float pl = detail >= 1 ? doux((fbm3(m * 2.2f + float3(0.0f, d.m.x * 11.0f, 0.0f), 2) - 0.55f) / 0.12f) : 0.0f;
            J = (0.30f + 0.32f * I) * mo * (1.0f + 0.9f * pl) * (1.0f - 0.45f * doux((fl - 0.90f) / 0.05f));
            sombre = float3(0.20f, 0.008f, 0.0f); orange = float3(0.95f, 0.10f, 0.005f); jaune = float3(1.0f, 0.45f, 0.12f);
        }
        float3 pal = J < 0.6f ? mix(sombre, orange, J / 0.6f) : mix(orange, jaune, clamp((J - 0.6f) / 0.7f, 0.0f, 1.0f));
        col = mix(col, pal * 1.25f, d.r.z);
    }
    return col;
}

float bord_etoile(float3 dirb, Disque d) {
    return 1.0f + d.p.w * (fbm3(dirb * 2.5f + V3(d.p.y * 0.02f), 3) - 0.5f);
}

float3 abords_etoile(float h, float bord, float3 dirb, float3 c, float pix, float ech, Disque d) {
    float t = d.p.y;
    int detail = int(d.m.y + 0.5f);
    float ex = max(h - bord, 0.0f);
    float epx = ex / max(pix, 1e-6f) / ech;
    float3 ch = mix(mix(d.col.xyz, V3(1.0f), 0.35f), teinte_vive(d.s.y, d.s.z), d.s.x * (0.35f + 0.65f * doux(epx / 90.0f)));
    float3 L = ch * (d.col.w * (0.25f * exp(-ex / 0.05f) + d.m.z * (0.14f * exp(-epx / 28.0f) + 0.03f * exp(-epx / 140.0f))));
    if (detail >= 1 && d.r.w > 0.0f && ex < 4.5f) {
        float3 m3 = tourner_y(dirb, d.r.x);
        float ray = fbm3(m3 * 4.0f + float3(0.0f, t * 0.01f, 0.0f), 3);
        L += ch * (d.col.w * d.r.w * (0.5f + ray) * exp(-ex / 0.35f) * exp(-epx / 400.0f) * 0.06f);
        if (detail >= 2 && ex < 0.6f) {
            float act = doux((fbm3(m3 * 1.7f + float3(d.m.x * 5.0f, 0.0f, 0.0f), 2) - 0.50f) / 0.08f);
            if (act > 0.001f) {
                float cr = 1.0f - abs(2.0f * fbm3(m3 * 6.0f + float3(0.0f, 0.0f, ex * 9.0f - t * 0.06f), 4) - 1.0f);
                float pr = pow(cr, 8.0f) * exp(-ex / 0.10f) * act;
                float3 cp = mix(d.col.xyz, float3(1.0f, 0.30f, 0.12f), 0.6f);
                L += cp * (d.col.w * pr * 1.5f * d.r.w);
            }
        }
        if (detail >= 2) {
            float cyc = (t + d.m.x * 40.0f) / 40.0f;
            float ph = fract(cyc);
            if (ph < 0.6f) {
                float3 e1 = normalize(cross(float3(0.0f, 1.0f, 0.0f), c)), e2 = cross(normalize(c), e1);
                float alpha = atan2(dot(dirb, e2), dot(dirb, e1));
                float a0 = 6.2831853f * fract(sin(floor(cyc) * 12.9898f + d.m.x * 78.233f) * 43758.5453f);
                float da = alpha - a0;
                da -= 6.2831853f * floor(da / 6.2831853f + 0.5f);
                float sv = ph / 0.6f;
                float rf = 1.0f + 3.0f * pow(sv, 0.7f), rr = 1.0f + ex, ep = 0.04f + 0.12f * sv;
                float coq = exp(-(rr - rf) * (rr - rf) / ep) * exp(-da * da / (0.18f + 0.25f * sv));
                float tex = 0.5f + 0.9f * (1.0f - abs(2.0f * fbm3(m3 * 5.0f + float3(sv * 2.0f, 0.0f, 0.0f), 3) - 1.0f));
                float rem = rr < rf ? 0.25f * exp(-da * da / 0.3f) * doux((rr - 1.0f) / 0.3f) : 0.0f;
                float3 cc = mix(d.col.xyz, float3(1.0f, 0.55f, 0.35f), 0.3f);
                L += cc * (d.col.w * (coq * tex + rem) * (1.0f - sv) * (1.0f - sv) * 0.55f * d.r.w);
            }
        }
    }
    return L;
}

float non_cache(float3 v, float prof, float4 o, float po) {
    if (o.w <= 0.0f) return 1.0f;
    float bo = dot(v, o.xyz);
    if (bo <= 0.0f) return 1.0f;
    float ho = sqrt(max(dot(o.xyz, o.xyz) - bo * bo, 0.0f));
    if (ho > o.w + po) return 1.0f;
    float to = bo - sqrt(max(o.w * o.w - min(ho, o.w) * min(ho, o.w), 0.0f));
    if (to >= prof) return 1.0f;
    return clamp((ho - o.w) / max(po, 1e-6f) + 0.5f, 0.0f, 1.0f);
}

// r40 (Alex) : le globe d'une étoile vue de près est très légèrement brûlé, comme par une caméra vidéo : un peu surexposé ; la lumière la
// plus forte est écrêtée, à plat et presque blanche ; à la lisière de la zone écrêtée, un fin liseré de fausse couleur, violet sur les
// étoiles bleues, rouge sur les jaunes, qui pétille un peu. Deux façons, entre lesquelles chaque étoile a son mélange, tiré au sort, qui
// dérive lentement (son choix du 28 déc. : « un juste équilibre, voire une randomisation » entre ses échantillons 2 et 3) :
// a = 0 : ce sont les grains les plus clairs qui brûlent ; a = 1 : une zone au centre du globe, et un liseré autour de lui.
// force : d.c.w (réglage globe_brule ; 0 : comme avant la r40). MÊME CALCUL dans PC/shaders/commun.inc et Sources/GaiaVoyage.metal.
float3 frange_etoile(Disque d) {
    return mix(float3(1.0f, 0.08f, 0.03f), float3(0.55f, 0.14f, 1.0f), clamp((d.m.z - 1.0f) / 0.6f, 0.0f, 1.0f));
}
float melange_brule(Disque d) {
    return clamp(0.15f + 0.7f * fract(sin(d.m.x * 91.7f + 3.1f) * 43758.5453f) + 0.12f * sin(d.p.y * 0.13f + d.m.x * 40.0f), 0.0f, 1.0f);
}
float petille(float2 pos, float ech, Disque d) {              // des points de deux pixels (à 1080 lignes), 24 fois par seconde de l'horloge de l'étoile
    float p = alea(uint2(pos / (2.0f * max(ech, 0.25f))), uint(d.p.y * 24.0f));
    return 1.0f + 0.25f * (p > 0.84f ? (p - 0.84f) * 12.0f : -0.3f * p);
}
// L : la lumière de la surface ; limb : son assombrissement au bord, sans les grains (la zone écrêtée suit l'un et l'autre, selon a)
float3 bruler(float3 L, float limb, float2 pos, float ech, Disque d) {
    float force = d.c.w, ref = max(d.col.x, max(d.col.y, d.col.z)) * d.col.w;
    if (force <= 0.0f || ref <= 0.0f) return L;
    float a = melange_brule(d), k = 1.0f + mix(0.16f, 0.14f, a) * force;
    float seuil = mix(1.14f, 1.02f, a), large = mix(0.16f, 0.22f, a);
    float3 s = L * k;
    float m = max(s.x, max(s.y, s.z)), i = mix(m / ref, 1.08f * k * limb, 0.65f * a);
    float e = doux((i - seuil + 0.5f * large) / large) * min(force, 1.0f);           // part écrêtée
    float haut = max((seuil + large) * ref, 3.2f);                                   // le blanc de l'écrêtage
    float3 x = mix(s, mix(s, V3(haut), mix(0.60f, 0.40f, a)), e);
    float lis = 4.0f * e * (1.0f - e);                                               // la lisière
    return mix(x, frange_etoile(d) * (m * petille(pos, ech, d)), mix(0.40f, 0.45f, a) * lis);
}
// le liseré autour du globe, à cheval sur son bord ; dp : pixels (à 1080 lignes) hors du bord
float3 lisere_etoile(float dp, float2 pos, float ech, Disque d) {
    float f = 0.35f * melange_brule(d) * min(d.c.w, 1.0f);
    if (f <= 0.0f) return V3(0.0f);
    float q = dp - 0.6f;
    return frange_etoile(d) * (max(d.col.x, max(d.col.y, d.col.z)) * d.col.w * f * exp(-q * q / 4.5f) * petille(pos, ech, d));
}

#ifdef ETAPE_VS_DISQUE
float4 vs_disque(uint vid, Uniformes u, Disque d) {
    float2 cn = float2((vid & 1u) != 0u ? 1.0f : -1.0f, (vid & 2u) != 0u ? 1.0f : -1.0f);
    float2 p = d.e.xy + cn * d.e.z;
    return float4(p.x / u.p0.x * 2.0f - 1.0f, 1.0f - p.y / u.p0.y * 2.0f, 0.0f, 1.0f);
}
#endif

#ifdef ETAPE_FS_DISQUE
float4 fs_disque(float2 pos, Uniformes u, Disque d) {
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float3 v = normalize(float3((pos.x - 0.5f * W) / f, -(pos.y - 0.5f * H) / f, 1.0f));
    float3 c = d.c.xyz;
    float b = dot(v, c);
    if (b <= 0.0f) return V4(0.0f);
    float h2 = max(dot(c, c) - b * b, 0.0f);
    float h = sqrt(h2);
    float pix = length(c) / f;
    float3 wb = v * b - c;
    float3 dirb = wb / max(length(wb), 1e-6f);
    float bord = bord_etoile(dirb, d);
    float3 L = V3(0.0f);
    float prof = b;
    float couv = 0.0f;
    if (h < bord) {
        float tt = b - sqrt(max(bord * bord - h2, 0.0f));
        prof = tt;
        float3 n = normalize(v * tt - c);
        couv = clamp((bord - h) / max(pix, 1e-5f), 0.0f, 1.0f);
        float mu = clamp(-dot(n, v), 0.0f, 1.0f);
        float limb = max(1.0f - d.p.z * (1.0f - mu) - 0.2f * (1.0f - mu) * (1.0f - mu), 0.05f);
        L = bruler(surface_etoile(n, v, pix, d) * d.col.w, limb, pos, u.p11.z, d) * couv;
    }
    float fen = d.e.z >= max(W, H) ? 1.0f : 1.0f - smoothstep(0.55f * d.e.z, 0.97f * d.e.z, length(pos - d.e.xy));
    float dehors = clamp((h - bord) / max(pix, 1e-5f) + 1.0f, 0.0f, 1.0f) * fen;
    if (dehors > 0.0f) L += abords_etoile(h, bord, dirb, c, pix, u.p11.z, d) * dehors;
    if (d.c.w > 0.0f) L += lisere_etoile((h - bord) / max(pix, 1e-6f) / u.p11.z, pos, u.p11.z, d) * fen;      // r40
    float k = non_cache(v, prof, d.o1, length(d.o1.xyz) / f) * non_cache(v, prof, d.o2, length(d.o2.xyz) / f);
    return float4(L * (d.e.w * k), d.s.w * couv * d.e.w * k);
}
#endif

// ------------------------------------------------------------------ galaxies lointaines (à l'infini)
#ifdef ETAPE_VS_GALAXIE
Tache vs_galaxie(uint vid, uint iid, Uniformes u) {
    Galaxie g = lire_galaxie(iid);
    float3 n = g.n;
    float3 c1 = float3(dot(n, u.droite.xyz), dot(n, u.haut.xyz), dot(n, u.avant.xyz));
    float3 c0 = float3(dot(n, u.droiteAv.xyz), dot(n, u.hautAv.xyz), dot(n, u.avantAv.xyz));
    if (c1.z < 0.05f || c0.z < 0.05f) return vide();
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float2 q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    float2 q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    float3 a = g.a, b = g.b;
    float3 ca = float3(dot(a, u.droite.xyz), dot(a, u.haut.xyz), dot(a, u.avant.xyz));
    float3 cb = float3(dot(b, u.droite.xyz), dot(b, u.haut.xyz), dot(b, u.avant.xyz));
    float2 ja = float2(f * (ca.x - c1.x / c1.z * ca.z) / c1.z, -f * (ca.y - c1.y / c1.z * ca.z) / c1.z);
    float2 jb = float2(f * (cb.x - c1.x / c1.z * cb.z) / c1.z, -f * (cb.y - c1.y / c1.z * cb.z) / c1.z);
    float s11 = ja.x * ja.x + jb.x * jb.x + u.p1.y;
    float s12 = ja.x * ja.y + jb.x * jb.y;
    float s22 = ja.y * ja.y + jb.y * jb.y + u.p1.y;
    float det = s11 * s22 - s12 * s12;
    float flux = min(g.f * u.p0.w * u.p2.z, 3.0e4f) * passe(q1, 1e9f, u);
    if (flux < 2e-4f * u.p1.x) return vide();
    Tache t;
    t.position = coin(vid, q0, q1 - q0, min(3.5f * sqrt(max(s11, s22)), u.p3.z), W, H);
    t.p0 = q0; t.d = q1 - q0;
    t.a = float3(s22 / det, -s12 / det, s11 / det);
    t.v = V3(0.0f);
    t.w = float3(flux, 0.0f, 0.0f);
    t.couleur = sature(lire_lut(g.c & 0xFFu).xyz, u.p2.w);
    t.couleurHalo = t.couleur;
    t.creux = V2(0.0f);
    return t;
}
#endif

// ------------------------------------------------------------------ nébuleuses (lancer de rayons)
#ifdef ETAPE_FS_NEBULEUSE
float gauss(float3 c, float lod) { return 6.0f * (echant_bruit(c, max(lod, 0.0f)) - 0.5f); }

float4 fs_nebuleuse(float2 pos, Uniformes u, Nebuleuse n) {
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float kn = H / max(u.p12.w, 1.0f);
    float2 pix = pos * kn;
    float3 dc = float3((pix.x - 0.5f * W) / f, -(pix.y - 0.5f * H) / f, 1.0f);
    float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
    float3 o = u.pos.xyz - n.centre.xyz;
    float3 ol = float3(dot(o, n.est.xyz), dot(o, n.nord.xyz), dot(o, n.visee.xyz));
    float3 dl = float3(dot(d, n.est.xyz), dot(d, n.nord.xyz), dot(d, n.visee.xyz));
    float3 inv = V3(1.0f) / dl;
    float3 ta = (n.bmin.xyz - ol) * inv, tb = (n.bmax.xyz - ol) * inv;
    float t0 = max(max(max(min(ta.x, tb.x), min(ta.y, tb.y)), min(ta.z, tb.z)), 0.0f);
    float t1 = min(min(max(ta.x, tb.x), max(ta.y, tb.y)), max(ta.z, tb.z));
    if (!(t1 > t0)) return V4(0.0f);
    int N = int(n.rendu.y);
    bool coquille = n.centre.w > 0.5f;
    float dt = (t1 - t0) / float(N);
    float j = alea(uint2(pos), 17u);
    float2 taille = n.bmax.xy - n.bmin.xy;
    float tx = n.rendu.w, relief = n.forme.w, kb = n.ell2.y, px = kn / f;
    float pasxy = 0.5f * dt * length(dl.xy);
    float biais = n.epaisseur.w * sqrt(max(1.0f - dl.z * dl.z, 0.0f));
    float3 E = V3(0.0f);
    for (int k = 0; k < N; k++) {
        float t = t0 + (float(k) + j) * dt;
        float3 p = ol + dl * t;
        float za, zb, tau;
        if (!coquille) {
            float r = length(p.xy);
            za = max(n.forme.x - r * r / (2.0f * n.forme.y), n.forme.z); zb = za;
            tau = min(n.epaisseur.x + n.epaisseur.y * r, n.epaisseur.z);
        } else {
            float dx = p.x - n.ell0.x, dy = p.y - n.ell0.y;
            float A = n.ell1.y, B = n.ell1.w * dx + n.ell2.x * dy;
            float C = n.ell0.w * dx * dx + 2.0f * n.ell1.z * dx * dy + n.ell1.x * dy * dy - 1.0f;
            float zm = n.ell0.z - B / A, D = B * B - A * C;
            float h = D > 0.0f ? sqrt(D) / A : 0.0f;
            za = zm - h; zb = zm + h;
            tau = n.epaisseur.x;
            if (D <= 0.0f)
                tau = min(tau + 0.5f * (sqrt(max(C + 1.0f - B * B / A, 1.0f)) - 1.0f) * n.ell2.z, 3.0f * n.epaisseur.x);
        }
        float marge = 3.0f * (tau + relief);
        if (p.z < za - marge || p.z > zb + marge) continue;
        if (coquille && p.z > za + marge && p.z < zb - marge) continue;
        float F = max(t * px, 0.5f * dt);
        float Fi = max(t * px, pasxy);
        float z = p.z - relief * gauss(p * (0.05f * kb), log2(F * tx * 0.05f * kb));
        float qa = (z - za) / tau, qb = (z - zb) / tau, w;
        if (coquille && zb > za) {
            float sp = clamp(0.5f + 0.3f * gauss(float3(p.xy * (0.06f * kb), 0.37f), log2(F * tx * 0.06f * kb)), 0.1f, 0.9f);
            w = sp * exp(-0.5f * qa * qa) + (1.0f - sp) * exp(-0.5f * qb * qb);
        } else {
            w = exp(-0.5f * qa * qa);
        }
        w *= 0.39894228f / tau;
        if (w < 1e-6f) continue;
        float2 uv = (p.xy - n.bmin.xy) / taille;
        float3 c = echant_img(uv, max(log2(Fi / n.rendu.z), 0.0f)).rgb * n.bmin.w;
        float m = 1.0f;
        if (biais > 0.01f) {
            float x = 1.3867505f * (0.6f * gauss(p * (0.16f * kb), log2(F * tx * 0.16f * kb))
                                  + 0.4f * gauss(p.zxy * (0.5f * kb) + V3(0.37f), log2(F * tx * 0.5f * kb)));
            m = max(1.0f + biais * x, 0.0f);
        }
        E += c * (w * m * dt);
    }
    return float4(E * n.rendu.x, 0.0f);
}
#endif

// ------------------------------------------------------------------ r34 : le gaz des nebuleuses, une tache = un rectangle couche le long de son fil (gaz.c)
struct Gaze { float4 position; float3 uv; float4 couleur; };      // uv.z : flou, de 0 (de pres) a 1 (de loin)
#ifdef ETAPE_VS_GAZ
Gaze vs_gaz(uint vid, uint iid, Uniformes u) {
    float4 p = lire_gaz(3u * iid), t = lire_gaz(3u * iid + 1u);
    float2 k = float2(float(vid & 1u), float(vid >> 1)), q = p.xy + (2.0f * k.x - 1.0f) * p.zw + (2.0f * k.y - 1.0f) * t.xy;
    uint a = uint(t.z);                                      // 16 textures de 256 x 256 (une matiere par rangee), 4 sens
    if ((a & 16u) != 0u) k.x = 1.0f - k.x;
    if ((a & 32u) != 0u) k.y = 1.0f - k.y;
    Gaze g;
    g.position = float4(q.x / u.p0.x * 2.0f - 1.0f, 1.0f - q.y / u.p0.y * 2.0f, 0.0f, 1.0f);
    g.uv = float3((float2(float(a & 3u), float((a >> 2) & 3u)) + V2(0.004f) + k * 0.992f) * 0.25f, t.w);
    g.couleur = lire_gaz(3u * iid + 2u);
    return g;
}
#endif
#ifdef ETAPE_FS_GAZ
float4 fs_gaz(float3 uv, float4 couleur) {                         // la texture garde la racine de la lumiere ; opacite negative : de la poussiere, une epaisseur (r36)
    float d = echant_gaz(uv);
    return float4(couleur.rgb * (d * d), couleur.a < 0.0f ? 1.0f - exp(couleur.a * d) : couleur.a * d);
}
#endif

// ------------------------------------------------------------------ trou noir (lentille) : uniformes seuls
#ifdef A_UF
struct Lentille { float3 dir; float3 emis; float trans; bool capture; float3 disque; };

Disque disque_compagnon(UniformesFinal u) {
    Disque d;
    d.c = u.cs0; d.col = u.cs1; d.p = u.cs2; d.e = u.cs3; d.r = u.cs4; d.m = u.cs5; d.s = u.cs6;
    d.o1 = V4(0.0f); d.o2 = V4(0.0f);
    return d;
}
float3 compagnon_surface(float3 hit, float3 dn, UniformesFinal u) {
    Disque d = disque_compagnon(u);
    float3 C = u.tn3.xyz;
    float pix = length(u.tn0.xyz + C) / (u.p1.y * u.tn3.w);
    return surface_etoile(normalize(hit - C), dn, pix, d) * (d.col.w * u.cs6.w);
}
float3 compagnon_abords(float3 hm, bool touche, float3 dir, UniformesFinal u) {
    Disque d = disque_compagnon(u);
    float3 C = u.tn3.xyz;
    float rc = u.tn3.w;
    float3 cc = (u.tn0.xyz + C) / rc;
    float pix = length(cc) / u.p1.y;
    float h = length(hm) / rc;
    float3 L = V3(0.0f);
    float ech = u.p0.w / 1080.0f;
    if (!touche && u.cs6.w > 0.001f && (h < 5.6f || (h - 1.1f) / max(pix, 1e-9f) / ech < 1500.0f)) {
        float3 dirb = hm / max(length(hm), 1e-9f);
        float bord = bord_etoile(dirb, d);
        float dehors = clamp((h - bord) / max(pix, 1e-6f) + 1.0f, 0.0f, 1.0f);
        if (dehors > 0.0f) L += abords_etoile(h, bord, dirb, cc, pix, ech, d) * (dehors * u.cs6.w);
    }
    if (u.cs3.x > 0.0f || u.cs3.z > 0.0f) {
        float hv = touche ? length(hm - dot(hm, dir) * dir) / rc : h;
        float hp = hv / max(pix, 1e-9f) * (u.ha.w / u.p0.w);
        float v0 = u.cs3.y, va = max(u.cs3.w, v0);
        float3 ch = mix(d.col.xyz, teinte_vive(d.s.y, d.s.z), clamp(d.s.x, 0.0f, 1.0f));
        float3 P = d.col.xyz * (u.cs3.x / (2.0f * PI * v0) * exp(-0.5f * hp * hp / v0))
                 + ch * (u.cs3.z / (2.0f * PI * va) * exp(-0.5f * hp * hp / va));
        L += touche ? P * (1.0f - u.cs6.w) : P;
    }
    return L;
}

float erfa(float x) {
    float x2 = x * x, a = 0.147f;
    float r = sqrt(1.0f - exp(-x2 * (1.2732395f + a * x2) / (1.0f + a * x2)));
    return x < 0.0f ? -r : r;
}

float3 couleur_disque(float t, float calme) {
    float3 chaud = mix(float3(1.0f, 0.80f, 0.45f), float3(1.0f, 0.80f, 0.70f), calme);
    float3 tiede = mix(float3(1.0f, 0.46f, 0.07f), float3(1.0f, 0.45f, 0.32f), calme);
    float3 froid = mix(float3(0.85f, 0.17f, 0.02f), float3(0.75f, 0.16f, 0.16f), calme);
    float3 c = t > 0.6f ? mix(tiede, chaud, clamp((t - 0.6f) / 0.4f, 0.0f, 1.0f))
                        : mix(froid, tiede, clamp((t - 0.25f) / 0.35f, 0.0f, 1.0f));
    return mix(c, float3(0.82f, 0.88f, 1.0f), clamp((t - 1.0f) / 0.6f, 0.0f, 1.0f));
}

float4 lumiere_disque(float3 xh, float3 dv, float rh, float temps, UniformesFinal u) {
    float3 n = u.tn1.xyz;
    float3 e1 = normalize(cross(n, abs(n.y) < 0.9f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f)));
    float3 e2 = cross(n, e1);
    float phi = atan2(dot(xh, e2), dot(xh, e1));
    float rin = u.tn2.x, rout = u.tn2.y, calme = u.tn0.w > 1.5f ? 1.0f : 0.0f;
    float y = rin / rh;
    float prof = y * y * y * max(1.0f - sqrt(y), 0.0f) * 17.6f;
    float bords = clamp((rh - rin) / (0.06f * rin), 0.0f, 1.0f) * (1.0f - doux((rh - 0.6f * rout) / (0.4f * rout)));
    bool actif = u.tn0.w < 1.5f;
    float om = 0.5f * pow(3.0f / rh, 1.5f) * (actif ? 1.6f : 1.0f);
    float t1 = fmod(temps, 40.0f), t2 = fmod(temps + 20.0f, 40.0f);
    float w1 = 1.0f - abs(t1 - 20.0f) / 20.0f;
    float lr = log(rh) * 7.0f;
    int oct = actif ? 5 : 4;
    float n1 = fbm3(float3(cos(phi - om * t1) * 3.0f, sin(phi - om * t1) * 3.0f, lr), oct);
    float n2 = fbm3(float3(cos(phi - om * t2) * 3.0f, sin(phi - om * t2) * 3.0f, lr + 17.0f), oct);
    float fil = mix(n2, n1, w1);
    fil = mix(actif ? 0.15f + 3.0f * fil * fil * fil : 0.25f + 1.5f * fil * fil, 0.45f + 1.1f * fil, calme);
    if (actif) {
        float pc = phi - om * temps;
        float hs = bruit3(float3(cos(pc) * 4.0f + 9.0f, sin(pc) * 4.0f, lr * 0.8f + temps * 2.2f));
        fil *= 1.0f + 1.6f * doux((hs - 0.62f) / 0.12f);
    }
    float v = min(sqrt(0.5f / max(rh - 1.0f, 0.05f)), 0.95f);
    float3 vphi = normalize(cross(n, xh));
    float mu = dot(vphi, -normalize(dv));
    float g = sqrt(1.0f - v * v) / (1.0f - v * mu) * sqrt(max(1.0f - 1.0f / rh, 0.0f));
    g = mix(1.0f, g, u.tn2.z);
    float tr = sqrt(prof) * g;
    float3 c = couleur_disque(tr, calme) * (u.tn1.w * prof * fil * bords * g * g * g);
    float a = clamp((0.25f + 0.7f * prof) * bords * u.tn2.w, 0.0f, 0.95f);
    return float4(c, a);
}

Lentille lentille(float3 v, float temps, UniformesFinal u) {
    Lentille L; L.dir = v; L.emis = V3(0.0f); L.trans = 1.0f; L.capture = false; L.disque = V3(0.0f);
    float3 P = u.tn0.xyz;
    float D = length(P);
    float3 ub = P / D;
    float ct = dot(v, ub);
    float st = sqrt(max(1.0f - ct * ct, 0.0f));
    float b = D * st;
    float style = u.tn0.w;
    if (!(ct > -0.3f && b < 30.0f && D < 5.0e4f && u.tn4.w > 0.5f)) {
        float bc0 = 2.598076f * sqrt(max(1.0f - 1.0f / D, 0.0f));
        // r28 : compagnon : déviation au premier ordre (voir GaiaVoyage.metal, même calcul)
        float3 pm = -P + (D * ct) * v;
        float bm = max(length(pm), 1.0f), zc = dot(u.tn3.xyz, v);
        if (u.tn3.w > 0.0f && !(ct > 0.0f && bm < bc0 && zc > 0.0f)) {
            float rz = sqrt(zc * zc + bm * bm), k1 = 1.0f - ct;
            float dev = (zc + rz - 0.5f * bm * bm / rz - D * k1 + 0.5f * bm * bm / D
                         - 0.5f * k1 * k1 * (2.0f + ct) * (zc + D * ct)) / bm;
            float3 dep = (dev / bm) * pm;
            float3 oc = -P - u.tn3.xyz - dep;
            float bq = dot(oc, v), cq = dot(oc, oc) - u.tn3.w * u.tn3.w, dq = bq * bq - cq;
            if (dq > 0.0f && -bq - sqrt(dq) > 0.0f) {
                float3 hit = -P + (-bq - sqrt(dq)) * v - dep;
                L.emis = compagnon_surface(hit, v, u) + compagnon_abords(hit - u.tn3.xyz, true, v, u);
                L.trans = 0.0f; L.capture = true;
                return L;
            }
            if (-bq > 0.0f) L.emis += compagnon_abords(oc + (-bq) * v, false, v, u);
        }
        float4 qd = V4(0.0f);
        float td = -1.0f;
        if (u.tn4.w <= 0.5f && style < 2.5f) {
            float vn = dot(v, u.tn1.xyz);
            float t = abs(vn) > 1e-5f ? dot(P, u.tn1.xyz) / vn : -1.0f;
            float3 xh = -P + t * v;
            float rh = length(xh);
            if (t > 0.0f && rh > u.tn2.x && rh < u.tn2.y) { qd = lumiere_disque(xh, v, rh, temps, u); td = t; }
        }
        if (ct > 0.0f && b < bc0) {
            L.capture = true; L.trans = 0.0f;
            if (td > 0.0f && td < D * ct) { L.emis += qd.a * qd.rgb; L.disque = qd.a * qd.rgb; }
            return L;
        }
        L.emis = L.emis * (1.0f - qd.a) + qd.a * qd.rgb; L.disque = qd.a * qd.rgb; L.trans = 1.0f - qd.a;
        if (ct > -0.999f && st > 1e-7f) {
            float a = min((1.0f + ct) * (1.0f / b + 1.4726216f / (b * b)), 1.5f);
            float th = atan2(st, ct) - a;
            float3 w = (v - ct * ub) / st;
            L.dir = cos(th) * ub + sin(th) * w;
        }
        return L;
    }
    float3 x = -P, dv = v;
    if (D * ct > 400.0f) x += (D * ct - 300.0f) * v;           // r28 : de loin (voir GaiaVoyage.metal)
    float3 hv = cross(x, dv);
    float h2 = dot(hv, hv);
    float3 n = u.tn1.xyz;
    float rfin = clamp(1.2f * D, 40.0f, 300.0f);
    bool sorti = false;
    int pasMax = int(u.tn4.w);
    float hmin = 1e30f, tmin = 1.0f;
    float3 hvec = V3(0.0f);
    for (int i = 0; i < pasMax; i++) {
        float r = length(x);
        float dl = min(0.11f * r, 40.0f);
        float r5 = r * r * r * r * r;
        float3 v1 = dv - (0.75f * dl * h2 / r5) * x;
        float3 xn = x + dl * v1;
        float rn = length(xn);
        float rn5 = rn * rn * rn * rn * rn;
        dv = v1 - (0.75f * dl * h2 / rn5) * xn;
        if (style < 2.5f) {
            float s0 = dot(x, n), s1 = dot(xn, n);
            float sm = 0.5f * (s0 + s1);
            float rp = length(0.5f * (x + xn) - sm * n);
            if (rp > u.tn2.x && rp < 1.3f * u.tn2.y) {
                float hz = 0.35f + 0.06f * rp;
                float yv = u.tn2.x / rp;
                float pr = yv * yv * yv * max(1.0f - sqrt(yv), 0.0f) * 17.6f;
                float fade = 1.0f - doux((rp - 0.7f * u.tn2.y) / (0.6f * u.tn2.y));
                float I = abs(s1 - s0) > 1e-4f * hz ? dl * hz * 0.8862269f * (erfa(s1 / hz) - erfa(s0 / hz)) / (s1 - s0)
                                                    : dl * exp(-s0 * s0 / (hz * hz));
                float cal = style > 1.5f ? 1.0f : 0.0f;
                L.emis += L.trans * couleur_disque(sqrt(pr), cal) * (u.tn1.w * (cal > 0.5f ? 0.08f : 0.04f) * pr * fade * I / hz);
            }
            if (s0 * s1 < 0.0f) {
                float3 xh = mix(x, xn, s0 / (s0 - s1));
                float rh = length(xh);
                if (rh > u.tn2.x && rh < u.tn2.y) {
                    float4 q = lumiere_disque(xh, dv, rh, temps, u);
                    L.emis += L.trans * q.a * q.rgb;
                    L.disque += L.trans * q.a * q.rgb;
                    L.trans *= 1.0f - q.a;
                }
            }
        }
        if (u.tn3.w > 0.0f) {
            float3 C = u.tn3.xyz, seg = xn - x;
            float tt = clamp(dot(C - x, seg) / max(dot(seg, seg), 1e-12f), 0.0f, 1.0f);
            float3 pc = x + tt * seg - C;
            if (dot(pc, pc) < u.tn3.w * u.tn3.w) {
                float3 dn = normalize(seg), oc = x - C;
                float bq = dot(oc, dn), cq = dot(oc, oc) - u.tn3.w * u.tn3.w;
                float3 hit = x + max(-bq - sqrt(max(bq * bq - cq, 0.0f)), 0.0f) * dn;
                L.emis += L.trans * (compagnon_surface(hit, dn, u) + compagnon_abords(hit - C, true, dn, u));
                L.trans = 0.0f; L.capture = true;
                return L;
            }
            float l2 = dot(pc, pc);
            if (l2 < hmin) { hmin = l2; hvec = pc; tmin = L.trans; }
        }
        x = xn;
        if (rn < 1.0f) { L.capture = true; break; }
        if (L.trans < 0.02f) { L.capture = true; break; }
        if (rn > rfin && dot(xn, dv) > 0.0f) { sorti = true; break; }
    }
    float3 du = normalize(dv);
    if (sorti) {
        float3 xu = normalize(x);
        float c0 = dot(xu, du);
        float bb = sqrt(h2) / max(length(dv), 1e-6f);
        float a = (1.0f - c0) / max(bb, 1e-3f);
        float3 vers = -(xu - c0 * du);
        float lv = length(vers);
        if (lv > 1e-6f) du = normalize(du + a * (vers / lv));
        if (u.tn3.w > 0.0f) {
            float3 oc = x - u.tn3.xyz;
            float bq = dot(oc, du), cq = dot(oc, oc) - u.tn3.w * u.tn3.w, dq = bq * bq - cq;
            if (dq > 0.0f && -bq - sqrt(dq) > 0.0f) {
                float3 hit = x + (-bq - sqrt(dq)) * du;
                L.emis += L.trans * (compagnon_surface(hit, du, u) + compagnon_abords(hit - u.tn3.xyz, true, du, u));
                L.trans = 0.0f; L.capture = true;
                hmin = 1e30f;
            } else if (-bq > 0.0f) {
                float3 pc = oc + (-bq) * du;
                if (dot(pc, pc) < hmin) { hmin = dot(pc, pc); hvec = pc; tmin = L.trans; }
            }
        }
    } else if (!L.capture) {
        L.capture = true;
    }
    if (u.tn3.w > 0.0f && hmin < 1e29f) L.emis += tmin * compagnon_abords(hvec, false, du, u);
    L.dir = du;
    float calme = style > 1.5f && style < 2.5f ? 1.0f : 0.0f;
    float3 ca = mix(float3(1.0f, 0.86f, 0.66f), float3(0.62f, 0.80f, 1.0f), calme);
    float bc = 2.598076f * sqrt(max(1.0f - 1.0f / D, 0.0f));
    float q1 = (b - bc) / 0.035f, q2 = (b - bc) / 0.2f;
    L.emis += L.trans * ca * ((exp(-q1 * q1) + 0.3f * exp(-q2 * q2)) * (calme > 0.5f ? 1.3f : 0.7f) * max(u.tn1.w, 0.6f));
    if (L.capture && calme > 0.5f)
        L.emis += L.trans * float3(0.006f, 0.016f, 0.11f) * (0.3f + 0.7f * doux((b / bc - 0.4f) / 0.6f)) * u.tn1.w;
    return L;
}
#endif

// ------------------------------------------------------------------ passe finale (sans le texte : voir l'affichage)
#ifdef ETAPE_FS_FINAL
float2 uv_galactique(float3 d) {
    return float2(0.5f - atan2(d.y, d.x) * (0.5f / PI), 0.5f - asin(clamp(d.z, -1.0f, 1.0f)) * (1.0f / PI));
}
float disque_ciel(float3 d, float3 c, float r_plein, float r_nul) {
    float a = acos(clamp(dot(d, c), -1.0f, 1.0f)) * (180.0f / PI);
    return clamp((r_nul - a) / (r_nul - r_plein), 0.0f, 1.0f);
}
float magellan(float3 d) {
    return max(disque_ciel(d, float3(0.15259f, -0.82573f, -0.54303f), 5.5f, 7.5f),
               disque_ciel(d, float3(0.38760f, -0.60121f, -0.69879f), 2.6f, 3.8f));
}
float detail_centre(float3 q, UniformesFinal u) {
    if (u.cg2.w <= 0.0f) return 1.0f;
    float zc = dot(q, u.cg2.xyz);
    if (zc < 0.99f) return 1.0f;
    float2 t = float2(dot(q, u.cg0.xyz), dot(q, u.cg1.xyz)) / zc;
    if (t.x <= 0.0f || t.y <= 0.0f || t.x >= 1.0f || t.y >= 1.0f) return 1.0f;
    float v = echant_cg(t, u.cg0.w);
    return max(1.0f + u.cg1.w * (v * (255.0f / 64.0f) - 1.0f), 0.0f);
}
float3 ciel(float3 d, UniformesFinal u) {
    float3 o = u.pos.xyz;
    float b = dot(o, d), t = -b + sqrt(max(b * b - dot(o, o) + 1.0f, 0.0f));
    float3 q = normalize(o + t * d);
    float2 uv = uv_galactique(q);
    float3 g = echant_vl(uv, u.p1.w).rgb;
    float3 e = echant_vl(uv_galactique(d), u.p1.w).rgb;
    float3 g4 = g * g, e4 = e * e;
    float3 x = u.p1.z * (g4 * g4 * (detail_centre(q, u) * (1.0f - magellan(q)) * u.pos.w) + e4 * e4 * magellan(d));
    float l = dot(x, float3(0.2126f, 0.7152f, 0.0722f));
    x = V3(l) + u.droite.w * (x - V3(l));
    if (u.ha.x > 0.0f) {
        float h = echant_ha(uv, u.ha.y);
        x += (u.p1.z * u.ha.x * h * h * u.pos.w) * float3(1.0f, 0.07f, 0.10f);
    }
    return x;
}
float vers_srgb(float x) { return x <= 0.0031308f ? 12.92f * x : 1.055f * pow(x, 1.0f / 2.4f) - 0.055f; }
float3 gamma_lum(float3 x, float g) {
    if (abs(g - 1.0f) < 0.001f) return x;
    float l = dot(x, float3(0.2126f, 0.7152f, 0.0722f));
    return l > 1e-20f ? x * pow(l, g - 1.0f) : V3(0.0f);
}
float4 etoiles_ecran(float2 pe, UniformesFinal u) {
    float2 k = u.ha.zw / u.p0.zw;
    int2 m = int2(u.ha.zw) - int2(1, 1);
    float2 a = (pe - V2(0.5f)) * k, b = (pe + V2(0.5f)) * k;
    int2 i0 = int2(floor(a)), i1 = min(int2(ceil(b)) - int2(1, 1), i0 + int2(3, 3));
    float4 x = V4(0.0f);
    for (int j = i0.y; j <= i1.y; j++) {
        float wy = min(b.y, float(j + 1)) - max(a.y, float(j));
        if (wy <= 0.0f) continue;
        for (int i = i0.x; i <= i1.x; i++) {
            float w = (min(b.x, float(i + 1)) - max(a.x, float(i))) * wy;
            if (w <= 0.0f) continue;
            int2 p = clamp(int2(i, j), int2(0, 0), m);
            uint q = (uint(p.y) * uint(u.ha.z) + uint(p.x)) * 3u;
            float3 f = float3(float(lire_acc(q)), float(lire_acc(q + 1u)), float(lire_acc(q + 2u))) * (1.0f / ECHELLE_ACC);
            float4 h = lire_hdr(p);
            float al = clamp(h.a, 0.0f, 1.0f);
            x += w * float4(h.rgb + f * (1.0f - al), al);
        }
    }
    return x / (k.x * k.y);
}
float3 fond(float3 dc, UniformesFinal u) {
    float W = u.p0.z, H = u.p0.w, f = u.p1.y;
    float3 x = V3(0.0f);
    float cache = 1.0f, voile = 1.0f;                        // r34 : le gaz et sa poussiere voilent la Voie lactee
    if (dc.z > 1e-4f) {
        float2 q = float2(0.5f * W + f * dc.x / dc.z, 0.5f * H - f * dc.y / dc.z);
        if (q.x >= 0.0f && q.y >= 0.0f && q.x < W && q.y < H) {
            float2 t = q / float2(W, H);
            float4 e = etoiles_ecran(q, u);
            cache = 1.0f - clamp(e.w, 0.0f, 1.0f);
            float4 g = echant_neb(t);
            x = gamma_lum(max(e.xyz + g.rgb * cache, V3(0.0f)), u.p1.x);
            voile = 1.0f - g.a;
        }
    }
    if (u.p1.z > 0.0f) {
        float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
        x += gamma_lum(max(ciel(d, u), V3(0.0f)), u.haut.w) * (cache * voile);
    }
    return x;
}

float effilee(float2 d, float ang, float R0, float w0, float L, float e) {
    float2 a = float2(cos(ang), sin(ang));
    float le = dot(d, a), tr = d.y * a.x - d.x * a.y;
    float sl = le - R0;
    if (sl < -2.0f * e) return 0.0f;
    float t = max(sl, 0.0f) / L;
    if (t >= 1.0f) return 0.0f;
    float w = w0 * pow(1.0f - t, 1.8f) + 0.55f * e;
    return exp(-0.5f * tr * tr / (w * w)) * (1.0f - t) * (1.0f - t) * (0.30f + 0.70f * exp(-5.0f * t)) * doux((sl + 2.0f * e) / (5.0f * e));
}
float h2i(int i, int j) {
    uint h = uint(i) * 374761393u + uint(j) * 668265263u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777215.0f;
}
int modp(int a, int n) { int r = a - n * int(floor(float(a) / float(n))); return r < 0 ? r + n : (r >= n ? r - n : r); }
float bruit_ang(float x, float y, int N) {
    float fx0 = floor(x), fy0 = floor(y);
    int i0 = int(fx0), j0 = int(fy0);
    float fx = x - fx0, fy = y - fy0;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    int ia = modp(i0, N), ib = modp(ia + 1, N);
    return mix(mix(h2i(ia, j0), h2i(ib, j0), fx), mix(h2i(ia, j0 + 1), h2i(ib, j0 + 1), fx), fy);
}
float divins(float a, float x, float R, float t, float e, float g) {
    float o = g * 37.0f;
    float n1 = bruit_ang(a * 56.0f + o, t * 0.10f + g * 11.0f, 56);
    float n2 = bruit_ang(a * 128.0f + o * 2.1f, t * 0.17f + 40.0f + g * 7.0f, 128);
    float n3 = bruit_ang(a * 300.0f + o * 4.3f, t * 0.25f + 90.0f, 300);
    float A = 0.75f * doux((n1 - 0.50f) / 0.45f) + 0.35f * doux((n2 - 0.60f) / 0.40f) + 0.12f * pow(n3, 4.0f) + 0.06f;
    float nl = bruit_ang(a * 18.0f + o * 0.7f, t * 0.05f + 7.0f + g * 3.0f, 18);
    return A * exp(-x / (R * (0.10f + 0.85f * nl * nl) + 22.0f * e));
}
float couronne(float th, float a, float xx, float t, float g) {
    float fines = 0.65f + 0.7f * bruit_ang(a * 360.0f + g * 50.0f, xx * 1.5f + t * 0.02f, 360);
    float jets = 0.0f;
    int k0 = int(g * 16.0f);
    for (int k = 0; k < 6; k++) {
        float tk = 6.2831853f * h2i(k + k0, 71), wk = 0.20f + 0.22f * h2i(k + k0, 72);
        float xk = 0.9f + 1.4f * h2i(k + k0, 73), ak = 0.5f + 0.7f * h2i(k + k0, 74);
        if (xx >= xk) continue;
        float q = 1.0f - xx / xk;
        float da = th - tk; da -= 6.2831853f * floor(da / 6.2831853f + 0.5f);
        float sg = wk * pow(q, 0.9f) + 0.01f;
        jets += ak * exp(-0.5f * da * da / (sg * sg)) * pow(q, 1.6f) * exp(-xx / 0.9f);
    }
    float pole = 0.0f, p0 = 1.2f + 6.2831853f * h2i(k0, 75);
    for (int k = 0; k < 2; k++) {
        float da = th - (p0 + 3.14159265f * float(k)); da -= 6.2831853f * floor(da / 6.2831853f + 0.5f);
        pole += exp(-0.5f * da * da / (0.32f * 0.32f));
    }
    float st = bruit_ang(a * 220.0f + g * 30.0f, t * 0.03f, 220);
    return 0.6f * pow(1.0f + xx, -5.0f) * fines + 1.1f * jets * fines + 0.9f * pole * st * st * st * exp(-xx / 0.35f);
}
float3 spectre(float h) {
    float H6 = clamp(h, 0.0f, 1.0f) * 4.6f;
    float3 c = float3(clamp(abs(H6 - 3.0f) - 1.0f, 0.0f, 1.0f), clamp(2.0f - abs(H6 - 2.0f), 0.0f, 1.0f),
                      clamp(2.0f - abs(H6 - 4.0f), 0.0f, 1.0f));
    return c * (0.35f / max(dot(c, float3(0.2126f, 0.7152f, 0.0722f)), 0.08f));
}
struct Reflet8 { float4 f0, f1, f2, f4, f5, f6, f7; };
Reflet8 reflet8(float4 a0, float4 a1, float4 a2, float4 a4, float4 a5, float4 a6, float4 a7) {
    Reflet8 R; R.f0 = a0; R.f1 = a1; R.f2 = a2; R.f4 = a4; R.f5 = a5; R.f6 = a6; R.f7 = a7;
    return R;
}
float kk_f(int i) { return i == 0 ? 0.45f : (i == 1 ? 0.8f : 1.35f); }
float rk_f(int i) { return i == 0 ? 0.7f : (i == 1 ? 1.3f : 0.45f); }
float3 tk_f(int i) { return i == 0 ? float3(0.5f, 1.0f, 0.6f) : (i == 1 ? float3(1.0f, 0.6f, 0.9f) : float3(0.6f, 0.8f, 1.0f)); }
float axe_r(int q) { return q == 0 ? 90.0f : (q == 1 ? 30.0f : 150.0f); }
float g_graine(int i) { return i == 0 ? 0.13f : (i == 1 ? 0.47f : 0.81f); }

float3 reflet_objectif(float2 p, float2 centre, Reflet8 R8, UniformesFinal u) {
    float I = R8.f0.z;
    if (I <= 0.0f && R8.f4.x <= 0.002f && R8.f4.y <= 0.002f) return V3(0.0f);   // 0.20 : ou aigrettes seules
    float2 d = p - centre;
    float r = length(d), sz = R8.f0.w;
    float g = exp(-r * r / (2.0f * sz * sz)) + 0.25f * exp(-r / (2.5f * sz));
    float2 C = 0.5f * u.p0.zw;
    if (R8.f7.w < 0.5f) {
        float a = atan2(d.y, d.x) - R8.f1.w;
        float lg = max(R8.f2.w, 0.1f);
        float rayons = (pow(abs(cos(2.0f * a)), 120.0f) + 0.35f * pow(abs(sin(2.0f * a)), 160.0f)) * exp(-r / (9.0f * sz * lg));
        float trainee = (exp(-abs(d.y) / (0.14f * sz)) * 0.75f + exp(-abs(d.y) / (0.6f * sz)) * 0.25f)
                        * exp(-abs(d.x) / (10.0f * sz * lg)) * 0.3f;
        float3 ct = R8.f6.x + R8.f6.y + R8.f6.z > 0.0f ? R8.f6.xyz : R8.f1.xyz;
        float3 x = R8.f1.xyz * (I * (g + R8.f2.x * rayons)) + ct * (I * R8.f2.y * trainee);
        for (int i = 0; i < 3; i++) {
            float2 gc = C + (C - centre) * kk_f(i);
            float dd = length(p - gc) / (rk_f(i) * sz * 2.0f);
            x += tk_f(i) * (I * R8.f2.z * doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd) * 0.035f);
        }
        return x;
    }
    float e = u.p0.w / 1080.0f;
    float R = R8.f6.w;
    float dehors = R > 0.5f ? doux((r - R + 0.7f) / 1.4f) : 1.0f;
    float3 x = R8.f1.xyz * (I * g * dehors);
    float sa = 0.0f, R0 = R8.f6.w, w0 = R8.f5.w, L = R8.f7.x;      // 0.20 : départ au bord du disque (f6.w)
    if (R8.f4.x > 0.002f)
        for (int k = 0; k < 4; k++) sa += R8.f4.x * effilee(d, R8.f1.w + float(k) * 0.5f * PI, R0, w0, L * R8.f7.z, e);   // 0.20 : f7.z
    if (R8.f4.y > 0.002f) {
        for (int k = 0; k < 6; k++) {
            float an = R8.f1.w - 0.25f * PI + (axe_r(k / 2) + ((k & 1) != 0 ? 12.5f : -12.5f)) * (PI / 180.0f) + R8.f2.w;
            float lg = (k & 1) != 0 ? 1.0f : 0.9f;
            sa += R8.f4.y * 0.85f * (effilee(d, an, R0, 0.8f * w0, 1.6f * L * lg, e) + effilee(d, an + PI, R0, 0.8f * w0, 1.6f * L * lg, e));
        }
    }
    x += R8.f5.xyz * (R8.f2.x * 1.1f * sa);
    // 0.20 (demande d'Alex) : halo sursaturé de la phase Roman (f2.y), le même pour toutes les étoiles principales :
    // teinte des aigrettes poussée (bleu plus profond : moins de vert), large lueur autour du cœur blanc
    if (R8.f2.y > 0.002f) {
        float3 c = R8.f5.xyz / max(max(R8.f5.x, max(R8.f5.y, R8.f5.z)), 1e-4f);
        c = pow(c, V3(1.0f + 1.4f * clamp(c.z - c.x, 0.0f, 1.0f)));
        float sg = sqrt(1.96f * sz * sz + 1.69f * R * R);
        float pr = exp(-0.5f * r * r / (sg * sg)) + 0.22f * exp(-r / (1.6f * sg));
        x += c * (2.2f * R8.f2.y * pr * dehors);
    }
    float xb = r - R;
    if (R > 0.5f && xb > -e && (R8.f4.z > 0.002f || R8.f4.w > 0.002f)) {
        float t = u.avant.w;
        float T = 9.0f, kt = floor(t / T), ph = t / T - kt;
        int i0 = modp(int(kt), 3);
        float g0 = g_graine(i0), g1 = g_graine(modp(i0 + 1, 3)), fg = doux((ph - (1.0f - 2.5f / T)) / (2.5f / T));
        float th = atan2(-d.y, d.x), a = th * (0.5f / PI) + 0.5f + fmod(t * 0.0015f, 1.0f), xx = max(xb, 0.0f);
        float bord = doux((xb + e) / (4.0f * e));
        if (R8.f4.z > 0.002f) {
            float A = divins(a, xx, R, t, e, g0);
            if (fg > 0.001f) A = mix(A, divins(a, xx, R, t, e, g1), fg);
            x += R8.f5.xyz * (0.55f * R8.f4.z * A * (R / max(r, R)) * bord);
        }
        if (R8.f4.w > 0.002f) {
            float xr = xx / R, Cc = couronne(th, a, xr, t, g0);
            if (fg > 0.001f) Cc = mix(Cc, couronne(th, a, xr, t, g1), fg);
            float vif = 1.0f - min(R8.f5.x, min(R8.f5.y, R8.f5.z)) / max(max(R8.f5.x, max(R8.f5.y, R8.f5.z)), 1e-4f);
            x += mix(R8.f5.xyz, float3(1.0f, 0.97f, 0.93f), 0.3f * (1.0f - 0.6f * vif)) * (0.55f * R8.f4.w * Cc * bord);
        }
    }
    if (R8.f7.y > 0.0f) {
        float2 ds = centre - C;
        float rho = length(ds) / (0.5f * u.p0.w);
        float kOff = doux((rho - 0.12f) / 0.55f) * (1.0f - doux((rho - 1.9f) / 0.9f));
        if (kOff > 0.001f) {
            float2 q = p - (C - 0.7f * ds);
            float Lx = 0.20f * u.p0.z;
            float t1 = exp(-abs(q.y) / (2.6f * e)) * 0.75f + exp(-abs(q.y) / (11.0f * e)) * 0.25f;
            float t0 = exp(-abs(d.y) / (2.6f * e)) * 0.75f + exp(-abs(d.y) / (11.0f * e)) * 0.25f;
            x += R8.f6.xyz * (R8.f7.y * kOff * (t1 * exp(-abs(q.x) / Lx) + 0.15f * t0 * exp(-abs(d.x) / Lx)) * dehors);
        }
    }
    for (int i = 0; i < 3; i++) {
        float2 gc = C + (C - centre) * kk_f(i);
        float dd = length(p - gc) / (rk_f(i) * sz * 2.0f);
        float disque = doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd);
        float bi = exp(-(dd - 0.93f) * (dd - 0.93f) / (2.0f * 0.05f * 0.05f));
        x += (tk_f(i) * disque + spectre((1.05f - dd) / 0.25f) * (0.9f * bi)) * (I * R8.f2.z * 0.035f * dehors);
    }
    {
        float2 gc = C + (C - centre) * 0.25f;
        float dd = length(p - gc) / (0.16f * u.p0.w);
        float an = exp(-(dd - 1.0f) * (dd - 1.0f) / (2.0f * 0.06f * 0.06f));
        x += spectre((1.12f - dd) / 0.24f) * (I * R8.f2.z * 0.0175f * an * dehors);
    }
    return x;
}

float4 fs_final(float2 pos, UniformesFinal u) {
    uint2 px = uint2(pos);
    float2 cc = pos - 0.5f * u.p0.zw;
    float3 dc = normalize(float3(cc.x / u.p1.y, -cc.y / u.p1.y, 1.0f));
    float3 x;
    if (u.tn0.w > 0.5f) {
        Lentille L = lentille(dc, u.avant.w, u);
        x = L.emis;
        if (!L.capture) x += L.trans * fond(L.dir, u);
    } else {
        float4 e = etoiles_ecran(pos, u);
        float cache = 1.0f - clamp(e.w, 0.0f, 1.0f);
        float4 g = echant_neb(pos / u.p0.zw);
        x = max(e.xyz + g.rgb * cache, V3(0.0f));
        x = gamma_lum(x, u.p1.x);
        if (u.p1.z > 0.0f) {
            float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
            x += gamma_lum(max(ciel(d, u), V3(0.0f)), u.haut.w) * (cache * (1.0f - g.a));
        }
    }
    float4 ch = lire_chaud(64u);
    float2 cf = (u.fl3.x > 0.5f && ch.z > 0.5f) ? ch.xy : u.fl0.xy;
    x += reflet_objectif(pos, cf, reflet8(u.fl0, u.fl1, u.fl2, u.fl4, u.fl5, u.fl6, u.fl7), u);
    if (u.fm0.z > 0.0f || u.fm4.z > 0.0f || u.fm4.w > 0.0f || u.fm4.x > 0.0f || u.fm4.y > 0.0f)
        x += reflet_objectif(pos, u.fm0.xy, reflet8(u.fm0, u.fm1, u.fm2, u.fm4, u.fm5, u.fm6, u.fm7), u);
    if (u.fn0.z > 0.0f || u.fn4.z > 0.0f || u.fn4.w > 0.0f || u.fn4.x > 0.0f || u.fn4.y > 0.0f)
        x += reflet_objectif(pos, u.fn0.xy, reflet8(u.fn0, u.fn1, u.fn2, u.fn4, u.fn5, u.fn6, u.fn7), u);
    float3 c = V3(1.0f) - exp(-x);
    float3 e3 = float3(vers_srgb(c.x), vers_srgb(c.y), vers_srgb(c.z));
    uint n = uint(u.p0.x);
    e3 += V3((alea(px, n) - alea(px + uint2(7919u, 7919u), n)) / 255.0f);
    return float4(e3, 1.0f);
}
#endif

// ------------------------------------------------------------------ point chaud d'un disque de trou noir (0.9)
#ifdef ETAPE_POINT_CHAUD
float4 point_chaud_part(uint2 g, UniformesFinal u) {      // contribution d'un fil (réduite par le point d'entrée)
    uint n = uint(u.p0.x);
    float2 j = float2(alea(g, n), alea(g + uint2(7919u, 7919u), n));
    float2 p = u.fl3.yz + ((float2(g) + j) / 64.0f * 2.0f - V2(1.0f)) * u.fl3.w;
    float2 cc = p - 0.5f * u.p0.zw;
    float3 dc = normalize(float3(cc.x / u.p1.y, -cc.y / u.p1.y, 1.0f));
    Lentille L = lentille(dc, u.avant.w, u);
    float l = max(dot(L.disque, float3(0.2126f, 0.7152f, 0.0722f)), 0.0f);
    float w = l * l; w *= w; w *= w;
    return float4(w * p.x, w * p.y, w, l);
}
#endif

#ifdef ETAPE_POINT_CHAUD_TOTAL
void cs_point_chaud_total(UniformesFinal u) {
    float4 t = V4(0.0f);
    for (int i = 0; i < 64; i++) { float4 q = lire_parts(uint(i)); t = float4(t.xyz + q.xyz, max(t.w, q.w)); }
    float4 avant = lire_parts(64u);
    if (t.z > 1e-30f) {
        float2 c = t.xy / t.z;
        bool neuf = avant.z < 0.5f || u.fl3.x > 1.5f || distance(avant.xy, c) > u.fl3.w;
        ecrire_parts(64u, float4(neuf ? c : mix(avant.xy, c, 0.45f), 1.0f, t.w));
    } else {
        ecrire_parts(64u, float4(u.fl0.xy, 0.0f, 0.0f));
    }
}
#endif

// ------------------------------------------------------------------ affichage (écran natif) : image agrandie + textes
// (0.20, Windows et Linux) Les étoiles et la passe finale sont calculées à 1 080 lignes au plus ; l'image est agrandie
// jusqu'à l'écran (comme macOS le fait pour l'app Mac), et les textes (annonces, bandeau, aide) sont composés ici, à
// la définition de l'écran : nets, comme le bandeau du Mac dessiné par AppKit. Composés en lumière linéaire, avec un
// halo sombre (lisible sur une étoile brillante), comme le texte de la passe finale du Mac.
#ifdef ETAPE_FS_AFFICHAGE
float vers_lin(float v) { return v <= 0.04045f ? v / 12.92f : pow((v + 0.055f) / 1.055f, 2.4f); }
float vers_srgb_a(float x) { return x <= 0.0031308f ? 12.92f * x : 1.055f * pow(max(x, 0.0f), 1.0f / 2.4f) - 0.055f; }
float3 composer(float3 c, float2 pos, float4 rect, float op, int qui) {
    float2 q = pos - rect.xy;
    if (op <= 0.0f || q.x < 0.0f || q.y < 0.0f || q.x >= rect.z || q.y >= rect.w) return c;
    int2 t = int2(q);
    int2 m = int2(rect.zw) - int2(1, 1);
    float ombre = 0.0f;
    for (int j = -2; j <= 2; j++)
        for (int i = -2; i <= 2; i++)
            ombre = max(ombre, lire_texte(qui, clamp(t + int2(i, j), int2(0, 0), m)).y);
    float2 v = lire_texte(qui, t);
    c *= 1.0f - 0.6f * ombre * op;
    return c * (1.0f - v.y * op) + V3(v.x * op);
}
float4 fs_affichage(float2 pos, float4 a0, float4 r1, float4 r2) {
    float3 s = echant_image(pos / a0.xy).rgb;
    float3 c = float3(vers_lin(s.x), vers_lin(s.y), vers_lin(s.z));
    c = composer(c, pos, r1, a0.z, 0);
    c = composer(c, pos, r2, a0.w, 1);
    return float4(vers_srgb_a(c.x), vers_srgb_a(c.y), vers_srgb_a(c.z), 1.0f);
}
#endif
