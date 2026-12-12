// GaiaVoyage 0.11 — shaders Metal.
// Ce fichier est compilé par l'app au lancement (makeLibrary(source:)) : pas besoin du compilateur Metal d'Xcode.
//
// Déroulement d'une image :
//  1. calcul (compute) : remise à zéro des compteurs ; complément procédural d'étoiles faibles autour de la
//     caméra (surtout des naines rouges) ; tri des étoiles : seules sont lues celles des feuilles (octree) que le
//     processeur a choisies (dans le champ, assez brillantes vues d'ici). Les faibles visibles ajoutent tout de
//     suite leur lumière dans un tampon d'entiers (additions atomiques : aucun dessin, aucun triangle) ; les
//     « brillantes » vont dans une liste (tache gaussienne complète) ; « aigrettes » et « reflets » pour les
//     plus brillantes ;
//  2. lumière : chaque tache dépose sa lumière en LUMIÈRE LINÉAIRE dans une image flottante (addition pure) ;
//     les étoiles qu'on n'a pas lues (budget) : une tache floue par feuille, avec leur lumière totale (« lueur ») ;
//  3. nébuleuses : lancer de rayons dans un volume (image calibrée + modèle de profondeur), à demi-résolution ;
//  4. une seule conversion lumière -> valeur d'écran à la fin (courbe de réponse, sRGB, tramage).

#include <metal_stdlib>
using namespace metal;

struct Uniformes {
    float4 pos, droite, haut, avant;            // caméra en fin de pose (repère galactique, pc)
    float4 posAv, droiteAv, hautAv, avantAv;    // caméra à l'ouverture de l'obturateur
    float4 p0;   // largeur px, hauteur px, focale px, exposition
    float4 p1;   // seuil (en lumière, après le gamma de la luminosité), variance du coeur (px²), poids halo 1, variance halo 1
    float4 p2;   // poids halo 2, variance halo 2, gain diffus, saturation
    float4 p3;   // distance de référence des tailles (pc), diamètre max (px), rayon max d'une tache (px), part « brillante »
    float4 p4;   // halos selon la luminosité : exposant, magnitude de référence, gain max ; contraste
    float4 p5;   // aigrettes : poids, longueur (px), magnitude d'apparition, angle (rad)
    float4 p6;   // reflets : gain, magnitude d'apparition ; coupure des étoiles trop faibles (× seuil) ; rougeur des étoiles froides
    float4 p7;   // complément : taille de cellule (pc), rayon (pc), densité (étoiles/pc³), limite brillantes/faibles du catalogue
    float4 p8;   // complément : extinction (mag/pc), part de naines blanches, précision exigée faibles, brillantes
    float4 p9;   // étoile visée (destination) : position par rapport à la caméra (pc : les coordonnées absolues
                 // en 32 bits seraient trop grossières tout près d'elle) ; w = 2 + part des halos effacée
                 // (0 à 1) si on la dessine ici en point
    float4 p10;  // sphère où les étoiles du catalogue sont masquées (doublon de l'étoile visée, abords d'un trou noir) ; w = rayon (pc)
    float4 p11;  // magnitude absolue du doublon, tolérance (100 = toutes les étoiles), échelle des pixels
                 // (lignes calculées / 1080 : les tailles en pixels sont réglées pour 1080 lignes) ;
                 // w = part du coeur de l'étoile visée effacée (son disque la remplace)
    float4 p12;  // déplacement de la caméra pendant la pose (pc, position - position au début de la pose) ;
                 // w = hauteur de l'image des nébuleuses (px)
    uint4  n0;   // étoiles du catalogue à lire, capacité de la liste des taches, capacité du complément, demi-largeur de la grille du complément
    uint4  n1;   // nombre de feuilles lues, largeur et hauteur de l'image (px), mot de l'étoile visée (magnitude, couleur, rayon)
};

struct Etoile  { packed_float3 p; uint k; };                                   // 16 octets (forme décodée)
struct Feuille { float4 c; uint4 se; };          // centre (pc), demi-côté ; début, nombre d'étoiles, drapeaux, -
struct Lueur   { float4 c; float4 l; };          // centre des étoiles (pc), dispersion (pc) ; lumière à 10 pc, couleur
struct Galaxie { packed_float3 n; packed_float3 a; packed_float3 b; float f; uint c; uint x; };   // 48 octets
struct Ecran   { float4 position [[position]]; };      // passes plein écran et carrés calculés à part

// Compteurs (5 × 4 entiers ; les dessins indirects lisent le format MTLDrawPrimitivesIndirectArguments) :
//  [0] étoiles du complément ; [4..7] étoiles brillantes ; [8..11] aigrettes (2 par étoile) ;
//  [12..15] reflets (6 fantômes par étoile) ; [16] étoiles faibles déposées (pour les mesures)
constant uint MAX_AIGRETTES = 4096u;
constant uint MAX_REFLETS = 16u;

// Lumière des étoiles faibles : entiers, 1 = 2^-22 (4 194 304 unités pour la lumière 1). Un dépôt est plafonné à
// 60 (l'écran sature bien avant, vers 5) : la somme d'un pixel ne peut pas déborder des 32 bits.
constant float ECHELLE_ACC = 4194304.0f;
constant float PLAFOND_ACC = 2.5e8f;

// ------------------------------------------------------------------ outils
static float erfA(float x) {                 // Abramowitz & Stegun 7.1.26 (erreur < 1,5e-7)
    float s = sign(x); x = fabs(x);
    float t = 1.0f / (1.0f + 0.3275911f * x);
    float y = 1.0f - (((((1.061405429f * t - 1.453152027f) * t) + 1.421413741f) * t - 0.284496736f) * t + 0.254829592f) * t * exp(-x * x);
    return s * y;
}

// Gaussienne 2D (inverse de covariance A = a11, a12, a22) qui glisse de p0 à p0+d pendant la pose :
// lumière MOYENNE reçue au point y (relatif à p0). Intégrale exacte dans le temps.
static float noyau(float2 y, float2 d, float3 A) {
    float2 Ad = float2(A.x * d.x + A.y * d.y, A.y * d.x + A.z * d.y);
    float2 Ay = float2(A.x * y.x + A.y * y.y, A.y * y.x + A.z * y.y);
    float a = dot(d, Ad), b = dot(y, Ad), c = dot(y, Ay);
    float nrm = sqrt(max(A.x * A.z - A.y * A.y, 1e-20f)) * (0.5f / M_PI_F);
    if (a < 1e-6f) return nrm * exp(-0.5f * c);
    float r = sqrt(2.0f * a);
    return nrm * exp(-0.5f * max(c - b * b / a, 0.0f)) * sqrt(M_PI_F / (2.0f * a)) * (erfA((a - b) / r) + erfA(b / r));
}

static float3 sature(float3 c, float s) {
    float l = dot(c, float3(0.2126f, 0.7152f, 0.0722f));
    return max(l + s * (c - l), 0.0f);
}

static float doux(float x) { x = clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// Couleur d'une étoile (indice de la table : B-V de -0,4 à 2). 0.7 : les plus froides (B-V de 1,2 à 2 : naines
// rouges, géantes rouges comme Bételgeuse) reçoivent un renfort de saturation (u.p6.w) : rouge plus profond.
static float3 couleur_etoile(constant float4* lut, uint i, constant Uniformes& u) {
    float froide = doux((float(i) - 170.0f) / 85.0f);
    return sature(lut[i].xyz, u.p2.w * (1.0f + u.p6.w * froide));
}

// Quadrilatère qui couvre la traînée + un rayon r autour (coordonnées pixels -> clip)
static float4 coin(uint vid, float2 q0, float2 d, float r, float W, float H) {
    float L = length(d);
    float2 e1 = L > 1e-3f ? d / L : float2(1.0f, 0.0f);
    float2 e2 = float2(-e1.y, e1.x);
    float sx = (vid & 1u) ? L + r : -r;
    float sy = (vid & 2u) ? r : -r;
    float2 c = q0 + e1 * sx + e2 * sy;
    return float4(c.x / W * 2.0f - 1.0f, 1.0f - c.y / H * 2.0f, 0.0f, 1.0f);
}

static float alea(uint2 p, uint n) {                          // bruit blanc entier (tramage, décalages)
    uint h = p.x * 1973u + p.y * 9277u + n * 26699u;
    h = (h ^ (h >> 15)) * 2246822519u; h = (h ^ (h >> 13)) * 3266489917u; h ^= h >> 16;
    return float(h) * (1.0f / 4294967296.0f);
}

// Bruits procéduraux sans texture (0.7) : surfaces d'étoiles, filaments du disque d'un trou noir
static float hache3(float3 p) {                       // nombre pseudo-aléatoire de 0 à 1 attaché à un point
    p = fract(p * 0.3183099f + float3(0.71f, 0.113f, 0.419f)) * 17.0f;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
static float bruit3(float3 p) {                       // bruit de valeur lissé, de 0 à 1
    float3 i = floor(p), f = p - i;
    float3 w = f * f * (3.0f - 2.0f * f);
    float a = mix(hache3(i), hache3(i + float3(1.0f, 0.0f, 0.0f)), w.x);
    float b = mix(hache3(i + float3(0.0f, 1.0f, 0.0f)), hache3(i + float3(1.0f, 1.0f, 0.0f)), w.x);
    float c = mix(hache3(i + float3(0.0f, 0.0f, 1.0f)), hache3(i + float3(1.0f, 0.0f, 1.0f)), w.x);
    float d = mix(hache3(i + float3(0.0f, 1.0f, 1.0f)), hache3(i + float3(1.0f, 1.0f, 1.0f)), w.x);
    return mix(mix(a, b, w.y), mix(c, d, w.y), w.z);
}
static float fbm3(float3 p, int n) {                  // somme d'octaves (n de 1 à 5), de 0 à 1
    float s = 0.0f, a = 0.5f, t = 0.0f;
    for (int i = 0; i < n; i++) { s += a * bruit3(p); t += a; p = p * 2.03f + float3(1.7f, 9.2f, 3.1f); a *= 0.5f; }
    return s / t;
}
// Cellules de convection (bruit de Worley) : distance au centre de cellule le plus proche ; les centres oscillent
// lentement, d'où le bouillonnement
static float cellules(float3 p, float t) {
    float3 i = floor(p), f = p - i;
    float dmin = 8.0f;
    for (int z = -1; z <= 1; z++) {
        for (int y = -1; y <= 1; y++) {
            for (int x = -1; x <= 1; x++) {
                float3 g = float3(float(x), float(y), float(z));
                float3 h = float3(hache3(i + g), hache3(i + g + 31.7f), hache3(i + g + 71.3f));
                float3 c = g + 0.5f + 0.4f * sin(t * (0.6f + h) + 6.2831853f * h);
                float3 dc = c - f;
                dmin = min(dmin, dot(dc, dc));
            }
        }
    }
    return sqrt(dmin);
}

static uint pcg(uint v) {
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

// ------------------------------------------------------------------ évaluation d'une étoile
// Même calcul pour le tri et pour le dessin : les deux étapes prennent toujours la même décision.
struct Eval {
    bool visible, brillante, diffus;
    float2 q0, q1;          // position à l'écran (px) au début et à la fin de la pose
    float flux;             // lumière totale reçue (après exposition, contraste, gain)
    float mapp;             // magnitude apparente physique (sans gain)
    float var0;             // variance du coeur (px²)
    float va, vb;           // variances propres des halos
    float3 w;               // énergies : coeur, halo 1, halo 2
    uint couleur;
};

static Eval evaluer(Etoile e, constant Uniformes& u) {
    Eval r;
    r.visible = false; r.brillante = false; r.diffus = false;
    r.q0 = 0.0f; r.q1 = 0.0f; r.flux = 0.0f; r.mapp = 99.0f; r.var0 = 1.0f; r.va = 0.0f; r.vb = 0.0f;
    r.w = 0.0f; r.couleur = 0u;
    float3 p = float3(e.p);
    float3 v1 = p - u.pos.xyz, v0 = p - u.posAv.xyz;
    bool visee = u.p9.w > 1.5f && e.k == u.n1.w && dot(p, p) < 0.04f;
    if (visee) { v1 = p; v0 = p + u.p12.xyz; }                            // étoile visée (position relative)
    float3 c1 = float3(dot(v1, u.droite.xyz), dot(v1, u.haut.xyz), dot(v1, u.avant.xyz));
    float3 c0 = float3(dot(v0, u.droiteAv.xyz), dot(v0, u.hautAv.xyz), dot(v0, u.avantAv.xyz));
    if (c1.z < 1e-7f || c0.z < 1e-7f) return r;                           // derrière la caméra
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    r.q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    r.q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    float m = u.p3.z;                                                     // marge : les halos débordent
    float2 mn = min(r.q0, r.q1), mx = max(r.q0, r.q1);
    if (mx.x < -m || mx.y < -m || mn.x > W + m || mn.y > H + m) return r;

    uint k = e.k;
    float M = float(k & 0xFFFFu) * 0.001f - 20.0f;                        // magnitude absolue
    r.diffus = (k >> 31) != 0u;
    float dist = max(length(v1), 1e-6f);
    float flux0 = exp2(-1.3287712f * M) * (100.0f / (dist * dist));      // 10^(-0,4 M) × (10 pc / d)²
    r.mapp = -2.5f * log10(max(flux0, 1e-30f));
    float flux = flux0 * u.p0.w * (r.diffus ? u.p2.z : 1.0f);
    // contraste : au-delà de l'éclat d'une étoile « à peine visible », les étoiles brillantes sont renforcées
    float fs = u.p1.x * 2.0f * M_PI_F * u.p1.y;
    if (!r.diffus && flux > fs) flux *= powr(flux / fs, u.p4.w - 1.0f);
    // 0.8 : l'étoile visée ne devient pas une énorme tache blanche quand on s'en approche : au-delà de 400, son
    // éclat ne croît plus que très lentement (×4 pour 100 000 fois plus de lumière)
    if (visee && flux > 400.0f) flux = 400.0f * (1.0f + 0.25f * log(flux / 400.0f));
    flux = min(flux, 3.0e4f);                                             // limite du format demi-flottant
    if (flux < u.p6.z * u.p1.x) return r;                                 // bien trop faible pour compter (budget)
    r.flux = flux;

    // taille « artistique » : 1 px pour le Soleil vu à la distance de référence, × (rayon)^1/3, plafonnée
    float R = exp2(float((k >> 24) & 0x7Fu) * 0.125f - 4.0f);
    float D = r.diffus ? 0.0f : min(u.p3.y, u.p3.x * powr(R, 0.3333333f) / dist);
    r.var0 = u.p1.y + D * D * 0.0625f;                                    // variance d'un disque = rayon²/4

    // halos : renforcés pour les étoiles intrinsèquement très lumineuses (exagération voulue)
    float g = r.diffus ? 1.0f : clamp(exp2(1.3287712f * (u.p4.y - M) * u.p4.x), 1.0f, u.p4.z);
    float l = powr(g, 0.5f);                                             // halos plus larges : variance × √g
    r.va = u.p1.w * l; r.vb = u.p2.y * l;
    r.w = flux * float3(max(1.0f - u.p1.z - u.p2.x, 0.0f), u.p1.z * g, u.p2.x * g);
    if (visee) {                                  // le disque apparaît : coeur effacé d'abord, halos plus tard
        r.w *= float3(1.0f - u.p11.w, 1.0f - (u.p9.w - 2.0f), 1.0f - (u.p9.w - 2.0f));
        r.flux *= 1.0f - (u.p9.w - 2.0f);
    }
    r.couleur = (k >> 16) & 0xFFu;
    r.visible = true;
    // assez lumineuse pour la tache complète ? Sinon : simple point (invisible seul, mais il compte en lueur)
    r.brillante = r.w.x / (2.0f * M_PI_F * r.var0) > u.p3.w * u.p1.x || D > u.p11.z    // D > 1 px (à 1080 lignes)
                  || visee;                                               // (étoile visée : toujours en tache)
    return r;
}

// ------------------------------------------------------------------ calculs (compute)
kernel void raz(device uint* a [[buffer(0)]], constant Uniformes& u [[buffer(1)]]) {
    a[0] = 0u; a[1] = 0u; a[2] = 0u; a[3] = 0u;          // étoiles du complément
    a[4] = 4u; a[5] = 0u; a[6] = 0u; a[7] = 0u;          // brillantes : 4 sommets, n instances
    a[8] = 4u; a[9] = 0u; a[10] = 0u; a[11] = 0u;        // aigrettes
    a[12] = 4u; a[13] = 0u; a[14] = 0u; a[15] = 0u;      // reflets
    a[16] = 0u; a[17] = 0u; a[18] = 0u; a[19] = 0u;      // étoiles faibles déposées
}

kernel void borner(device uint* a [[buffer(0)]], constant Uniformes& u [[buffer(1)]]) {
    a[5] = min(a[5], u.n0.y);                            // la liste des taches a une taille fixe
}

// Complément procédural : étoiles faibles (Mv 3 à 17, surtout des naines rouges) dans une sphère autour de la
// caméra. Chaque cellule de l'espace a toujours les mêmes étoiles (graine = ses coordonnées) : rien ne
// « saute » quand on avance. On n'ajoute QUE les étoiles trop faibles pour être dans le catalogue réel
// vues depuis la Terre : vu du Soleil, le ciel reste celui du catalogue.
kernel void complement(uint gid [[thread_position_in_grid]],
                       device Etoile* comp [[buffer(0)]],
                       device atomic_uint* args [[buffer(1)]],
                       constant Uniformes& u [[buffer(2)]],
                       constant float4* fdl [[buffer(3)]]) {
    int N = int(u.n0.w);
    if (N <= 0) return;
    uint L = uint(2 * N + 1);
    if (gid >= L * L * L) return;
    int3 o = int3(int(gid % L), int((gid / L) % L), int(gid / (L * L))) - N;
    float S = u.p7.x, Rs = u.p7.y;
    int3 c = int3(floor(u.pos.xyz / S)) + o;
    float3 coinC = float3(c) * S;
    float3 centre = coinC + 0.5f * S;
    if (length(centre - u.pos.xyz) > Rs + 0.87f * S) return;
    // densité du disque galactique (Soleil à 8 200 pc du centre ; épaisseurs 300 et 900 pc)
    float Rg = length(float2(centre.x - 8200.0f, centre.y));
    float z = fabs(centre.z);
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
        if (a[4] < u.p8.y) {                         // naine blanche
            M = 11.0f + 4.5f * a[3]; bv = 0.5f * a[5]; lr = -6.3f;
        } else {                                     // séquence principale, tirée dans la fonction de luminosité
            float x = a[3] * 63.0f;
            int i = min(int(x), 62);
            float4 t = mix(fdl[i], fdl[i + 1], x - float(i));
            M = t.x; bv = t.y + 0.08f * (a[5] - 0.5f); lr = t.z;
        }
        // Le catalogue réel (Gaia DR4 14M) contient-il déjà cette étoile ? Il garde les étoiles dont l'erreur de
        // parallaxe est sous 20 % (G < 13,1) ou sous 1 % (plus faibles). Erreur estimée : 0,01 mas jusqu'à G = 13,
        // puis × 40 à G = 20 (ordre de grandeur publié pour DR4).
        float dsol = max(length(p), 1.0f);
        float Gsol = M + 5.0f * log10(dsol * 0.1f) + u.p8.x * dsol;
        float sig = 0.01f * powr(40.0f, max(Gsol - 13.0f, 0.0f) / 7.0f);
        float prec = Gsol < u.p7.w ? u.p8.w : u.p8.z;
        if (Gsol < 20.7f && dsol < 1000.0f * prec / sig) continue;
        float fondu = doux((Rs - dcam) / (0.3f * Rs));   // apparition progressive au bord de la sphère
        if (fondu <= 0.001f) continue;
        float Me = M - 2.5f * log10(fondu);
        uint idx = atomic_fetch_add_explicit(&args[0], 1u, memory_order_relaxed);
        if (idx >= u.n0.z) continue;
        uint qm = uint(clamp((Me + 20.0f) * 1000.0f, 0.0f, 65535.0f));
        uint qc = uint(clamp((bv + 0.4f) / 2.4f * 255.0f + 0.5f, 0.0f, 255.0f));
        uint qr = uint(clamp((lr + 4.0f) * 8.0f + 0.5f, 0.0f, 127.0f));
        Etoile e;
        e.p = packed_float3(p.x, p.y, p.z);
        e.k = qm | (qc << 16) | (qr << 24);
        comp[idx] = e;
    }
}

// Étoile du catalogue (0.11 : 6 octets = 3 entiers de 16 bits a, b, c) -> forme décodée :
//   position = centre de la feuille + 3 × 12 bits (bits 0-11 de a, b, c) ;
//   magnitude absolue (-14 à +17,9, pas de 1/16) : la magnitude entière vient du rang de l'étoile dans sa feuille
//   (étoiles rangées de la plus brillante à la plus faible ; la table de comptage T de la feuille donne le nombre
//   d'étoiles plus brillantes que -10, -9, …, +21), les 16es dans les bits 12-15 de a ;
//   couleur sur 6 bits (4 bits forts dans b, 2 faibles dans c) ; diffus : bit 14 de c ; rayon lu dans une table.
static Etoile decoder(ushort3 s, uint rang, Feuille f, const device ushort* T, const device uchar* rayons) {
    float3 q = float3(float(s.x & 0xFFFu), float(s.y & 0xFFFu), float(s.z & 0xFFFu)) * (1.0f / 2047.5f) - 1.0f;
    float3 p = f.c.xyz + q * f.c.w;
    uint lo = 0u, hi = 31u;                                   // plus petit j tel que T[j] > rang (T[31] = toutes)
    while (lo < hi) {
        uint m = (lo + hi) >> 1;
        if (uint(T[m]) > rang) hi = m; else lo = m + 1u;
    }
    uint fr = uint(s.x) >> 12;
    uint m9 = lo >= 1u ? 16u * (3u + lo) + fr : (fr << 2) + 2u;
    uint c6 = ((uint(s.y) >> 12) << 2) | ((uint(s.z) >> 12) & 3u);
    uint qm = uint((6.0f + 0.0625f * float(m9)) * 1000.0f + 0.5f);          // codage d'avant : (M + 20) × 1000
    Etoile e;
    e.p = packed_float3(p.x, p.y, p.z);
    e.k = qm | ((c6 * 4u + 2u) << 16) | (uint(rayons[(min(m9, 511u) << 6) | c6]) << 24) | ((uint(s.z) & 0x4000u) << 17);
    return e;
}

// Étoile faible : sa lumière s'ajoute directement dans le tampon d'entiers (3 par pixel). Répartie sur les 4
// pixels voisins (bilinéaire : pas de scintillement en mouvement) ; un seul pixel si elle est de toute façon
// invisible seule (elle ne compte qu'en lueur).
static void deposer(device atomic_uint* acc, uint W, uint H, float2 q, float3 e, bool simple) {
    if (simple) {
        int x = int(floor(q.x)), y = int(floor(q.y));
        if (x < 0 || y < 0 || x >= int(W) || y >= int(H)) return;
        uint k = (uint(y) * W + uint(x)) * 3u;
        uint3 v = uint3(min(e * ECHELLE_ACC, float3(PLAFOND_ACC)) + 0.5f);
        if (v.x > 0u) atomic_fetch_add_explicit(&acc[k], v.x, memory_order_relaxed);
        if (v.y > 0u) atomic_fetch_add_explicit(&acc[k + 1u], v.y, memory_order_relaxed);
        if (v.z > 0u) atomic_fetch_add_explicit(&acc[k + 2u], v.z, memory_order_relaxed);
        return;
    }
    float2 b = q - 0.5f, f0 = floor(b), t = b - f0;
    int x0 = int(f0.x), y0 = int(f0.y);
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < 2; i++) {
            int x = x0 + i, y = y0 + j;
            if (x < 0 || y < 0 || x >= int(W) || y >= int(H)) continue;
            float w = (i == 1 ? t.x : 1.0f - t.x) * (j == 1 ? t.y : 1.0f - t.y);
            uint3 v = uint3(min(e * (w * ECHELLE_ACC), float3(PLAFOND_ACC)) + 0.5f);
            uint k = (uint(y) * W + uint(x)) * 3u;
            if (v.x > 0u) atomic_fetch_add_explicit(&acc[k], v.x, memory_order_relaxed);
            if (v.y > 0u) atomic_fetch_add_explicit(&acc[k + 1u], v.y, memory_order_relaxed);
            if (v.z > 0u) atomic_fetch_add_explicit(&acc[k + 2u], v.z, memory_order_relaxed);
        }
    }
}

// Étoile un peu plus vive, déposée quand même (liste des taches pleine, ou seuil des taches relevé) : même coeur
// gaussien qu'une tache (variance var), sur 3 × 3 pixels, sans halos ni traînée. Pas de saut d'éclat visible quand
// une étoile passe d'une forme à l'autre (un simple point la rendrait jusqu'à 3 fois plus piquée).
static void deposer3(device atomic_uint* acc, uint W, uint H, float2 q, float3 e, float var) {
    int2 c = int2(floor(q));
    float w[9], somme = 0.0f;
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
            uint3 v = uint3(min(e * (w[j * 3 + i] / somme * ECHELLE_ACC), float3(PLAFOND_ACC)) + 0.5f);
            uint k = (uint(y) * W + uint(x)) * 3u;
            if (v.x > 0u) atomic_fetch_add_explicit(&acc[k], v.x, memory_order_relaxed);
            if (v.y > 0u) atomic_fetch_add_explicit(&acc[k + 1u], v.y, memory_order_relaxed);
            if (v.z > 0u) atomic_fetch_add_explicit(&acc[k + 2u], v.z, memory_order_relaxed);
        }
    }
}

// Tri : une étoile par fil. D'abord les étoiles du catalogue choisies par le processeur (plages de feuilles :
// sel[i] = feuille, début de sa plage dans la numérotation des étoiles lues), puis celles du complément.
// Les faibles visibles déposent leur lumière ; les brillantes vont dans la liste des taches (déjà décodées) ;
// les très brillantes aussi dans les listes d'aigrettes et de reflets. Une seule addition atomique par groupe
// SIMD (32 fils) pour chaque liste : pas d'embouteillage sur les compteurs.
kernel void trier(uint i [[thread_position_in_grid]],
                  const device ushort* cat [[buffer(0)]],
                  device atomic_uint* args [[buffer(1)]],
                  constant Uniformes& u [[buffer(2)]],
                  device Etoile* brillantes [[buffer(3)]],
                  device Etoile* aigrettes [[buffer(4)]],
                  device Etoile* reflets [[buffer(5)]],
                  device atomic_uint* acc [[buffer(6)]],
                  constant float4* lut [[buffer(7)]],
                  const device Feuille* feuilles [[buffer(8)]],
                  const device uint2* sel [[buffer(9)]],
                  const device Etoile* comp [[buffer(10)]],
                  const device uchar* rayons [[buffer(11)]],
                  const device ushort* tables [[buffer(12)]]) {
    Etoile e;                                                // par défaut : sur la caméra, donc écartée aussitôt
    e.p = packed_float3(u.pos.x, u.pos.y, u.pos.z); e.k = 0u;
    bool existe = false;
    if (i < u.n0.x && u.n1.x > 0u) {
        uint lo = 0u, hi = u.n1.x - 1u;                      // plage qui contient i (recherche dichotomique)
        while (lo < hi) {
            uint m = (lo + hi + 1u) >> 1;
            if (sel[m].y <= i) lo = m; else hi = m - 1u;
        }
        Feuille f = feuilles[sel[lo].x];
        uint rang = i - sel[lo].y, k = 3u * (f.se.x + rang);    // rang dans la feuille (lue depuis la plus brillante)
        e = decoder(ushort3(cat[k], cat[k + 1u], cat[k + 2u]), rang, f, tables + 32u * sel[lo].x, rayons);
        existe = true;
    } else if (i >= u.n0.x && i < u.n0.x + u.n0.z) {
        uint j = i - u.n0.x;
        if (j < min(atomic_load_explicit(&args[0], memory_order_relaxed), u.n0.z)) { e = comp[j]; existe = true; }
    } else if (i == u.n0.x + u.n0.z && u.p9.w > 1.5f) {      // l'étoile visée, à sa position exacte (0.7)
        e.p = packed_float3(u.p9.x, u.p9.y, u.p9.z); e.k = u.n1.w; existe = true;    // (relative : voir evaluer)
    } else if (i == u.n0.x + u.n0.z) {
        existe = false;
    }
    // doublon de l'étoile visée (le catalogue la place à quelques centièmes de parsec près), ou abords d'un trou
    // noir : masqués
    if (existe && u.p10.w > 0.0f && i != u.n0.x + u.n0.z) {
        float3 dp = float3(e.p) - u.p10.xyz;
        float M = float(e.k & 0xFFFFu) * 0.001f - 20.0f;
        if (dot(dp, dp) < u.p10.w * u.p10.w && fabs(M - u.p11.x) < u.p11.y) existe = false;
    }
    Eval v = evaluer(e, u);                                  // (tous les fils jusqu'ici : groupes SIMD complets)
    v.visible = v.visible && existe;
    bool faible = v.visible && !v.brillante, forte = v.visible && v.brillante;
    uint nf = faible ? 1u : 0u, nb = forte ? 1u : 0u;
    uint pb = simd_prefix_exclusive_sum(nb);
    uint tf = simd_sum(nf), tb = simd_sum(nb);
    uint bb = 0u;
    if (simd_is_first()) {
        if (tf > 0u) atomic_fetch_add_explicit(&args[16], tf, memory_order_relaxed);
        if (tb > 0u) bb = atomic_fetch_add_explicit(&args[5], tb, memory_order_relaxed);
    }
    bb = simd_broadcast_first(bb);
    if (faible) {
        float3 e3 = v.flux * couleur_etoile(lut, v.couleur, u);
        if (v.w.x / (2.0f * M_PI_F * v.var0) > 0.15f * u.p1.x)          // seuil des taches relevé : coeur gaussien
            deposer3(acc, u.n1.y, u.n1.z, v.q1, e3, v.var0);
        else
            deposer(acc, u.n1.y, u.n1.z, v.q1, e3, v.flux < 0.1f * u.p1.x);
    }
    if (!forte) return;
    if (bb + pb < u.n0.y) brillantes[bb + pb] = e;
    else deposer3(acc, u.n1.y, u.n1.z, v.q1, v.flux * couleur_etoile(lut, v.couleur, u), v.var0);   // liste pleine :
                                          // l'étoile reste, en coeur gaussien (le processeur relève aussitôt le seuil)
    if (v.diffus) return;
    if (v.mapp < u.p5.z && u.p5.x > 0.0f) {
        uint a = atomic_fetch_add_explicit(&args[9], 2u, memory_order_relaxed) / 2u;
        if (a < MAX_AIGRETTES) aigrettes[a] = e;
    }
    if (v.mapp < u.p6.y && u.p6.x > 0.0f) {
        uint c = atomic_fetch_add_explicit(&args[13], 6u, memory_order_relaxed) / 6u;
        if (c < MAX_REFLETS) reflets[c] = e;
    }
}

// ------------------------------------------------------------------ étoiles brillantes : tache gaussienne
struct Tache {
    float4 position [[position]];
    float2 p0     [[flat]];   // centre au début de la pose (px)
    float2 d      [[flat]];   // déplacement pendant la pose (px)
    float3 a      [[flat]];   // inverse de la covariance du coeur (a11, a12, a22)
    float3 v      [[flat]];   // variance ajoutée halo 1, halo 2 ; v.z = variance du coeur
    float3 w      [[flat]];   // énergie coeur, halo 1, halo 2
    float3 couleur [[flat]];
};

static Tache vide() {
    Tache t;
    t.position = float4(2.0f, 2.0f, 0.0f, 1.0f);              // hors du cadre : le triangle est éliminé
    t.p0 = 0.0f; t.d = 0.0f; t.a = 0.0f; t.v = 0.0f; t.w = 0.0f; t.couleur = 0.0f;
    return t;
}

vertex Tache vsEtoile(uint vid [[vertex_id]], uint iid [[instance_id]],
                      constant Uniformes& u [[buffer(1)]],
                      constant float4* lut [[buffer(2)]],
                      const device Etoile* liste [[buffer(3)]]) {
    if (iid >= u.n0.y) return vide();
    Eval v = evaluer(liste[iid], u);
    if (!v.visible) return vide();
    float s = u.p1.x * 0.2f;                                   // on dessine jusqu'au 1/5 du seuil visible
    float r = 3.0f * sqrt(v.var0);
    float va = v.var0 + v.va, vb = v.var0 + v.vb;
    float3 w = v.w;
    float pa = w.y / (2.0f * M_PI_F * va), pb = w.z / (2.0f * M_PI_F * vb);
    // sur une longue traînée, la lumière s'étale et le pic baisse d'autant : les halos devenus invisibles ne sont
    // pas dessinés, et la tache est moins large (beaucoup moins de pixels à calculer en voyage)
    float L = length(v.q1 - v.q0);
    pa *= min(1.0f, sqrt(2.0f * M_PI_F * va) / max(L, 1e-3f));
    pb *= min(1.0f, sqrt(2.0f * M_PI_F * vb) / max(L, 1e-3f));
    if (pa > s) r = max(r, sqrt(2.0f * va * log(pa / s))); else w.y = 0.0f;
    if (pb > s) r = max(r, sqrt(2.0f * vb * log(pb / s))); else w.z = 0.0f;
    r = min(r, u.p3.z);
    Tache t;
    t.position = coin(vid, v.q0, v.q1 - v.q0, r, u.p0.x, u.p0.y);
    t.p0 = v.q0; t.d = v.q1 - v.q0;
    t.a = float3(1.0f / v.var0, 0.0f, 1.0f / v.var0);
    t.v = float3(v.va, v.vb, v.var0);
    t.w = w;
    t.couleur = couleur_etoile(lut, v.couleur, u);
    return t;
}

// Aigrettes de diffraction : deux gaussiennes très allongées en croix, discrètes, pour les étoiles très brillantes.
vertex Tache vsAigrette(uint vid [[vertex_id]], uint iid [[instance_id]],
                        constant Uniformes& u [[buffer(1)]],
                        constant float4* lut [[buffer(2)]],
                        const device Etoile* liste [[buffer(3)]]) {
    uint j = iid / 2u;
    if (j >= MAX_AIGRETTES) return vide();
    Eval v = evaluer(liste[j], u);
    if (!v.visible || v.diffus) return vide();
    float exces = u.p5.z - v.mapp;                             // magnitudes au-delà du seuil d'apparition
    float force = doux(exces / 2.0f);
    if (force <= 0.0f) return vide();
    float Ls = min(u.p5.y * (1.0f + 0.25f * exces), 150.0f * u.p11.z);   // plus l'étoile est brillante, plus c'est long
    float ang = u.p5.w + float(iid & 1u) * (0.5f * M_PI_F);
    float2 e = float2(cos(ang), sin(ang)), n = float2(-e.y, e.x);
    float vl = Ls * Ls + v.var0, vc = 0.36f * u.p11.z * u.p11.z + v.var0;
    float3 A = float3(e.x * e.x / vl + n.x * n.x / vc, e.x * e.y / vl + n.x * n.y / vc, e.y * e.y / vl + n.y * n.y / vc);
    float w = v.flux * u.p5.x * force * (1.0f + 0.8f * doux((111.0f - float(v.couleur)) / 70.0f));   // bleues : plus
    float pic = w / (2.0f * M_PI_F * sqrt(vl * vc));
    float s = u.p1.x * 0.2f;
    if (pic <= s) return vide();
    float r = min(sqrt(2.0f * vl * log(pic / s)), u.p3.z);
    Tache t;
    t.position = coin(vid, v.q0, v.q1 - v.q0, r, u.p0.x, u.p0.y);
    t.p0 = v.q0; t.d = v.q1 - v.q0;
    t.a = A; t.v = 0.0f; t.w = float3(w, 0.0f, 0.0f);
    t.couleur = couleur_etoile(lut, v.couleur, u);
    return t;
}

fragment float4 fsTache(Tache t [[stage_in]]) {
    float2 y = t.position.xy - t.p0;          // position.xy = centre du pixel (x+0,5 ; y+0,5)
    float e = t.w.x * noyau(y, t.d, t.a);
    if (t.w.y > 0.0f) { float i = 1.0f / (t.v.z + t.v.x); e += t.w.y * noyau(y, t.d, float3(i, 0.0f, i)); }
    if (t.w.z > 0.0f) { float i = 1.0f / (t.v.z + t.v.y); e += t.w.z * noyau(y, t.d, float3(i, 0.0f, i)); }
    return float4(t.couleur * e, 0.0f);
}

// ------------------------------------------------------------------ reflets d'objectif (discrets)
// 6 « fantômes » sur la droite étoile -> centre de l'image, comme dans un vrai objectif.
constant float REFLET_T[6] = { -0.30f, -0.62f, -1.00f, -1.38f, 0.42f, 0.78f };
constant float REFLET_R[6] = { 0.022f, 0.050f, 0.030f, 0.100f, 0.016f, 0.040f };
constant float3 REFLET_C[6] = { float3(1.00f, 0.75f, 0.45f), float3(0.45f, 0.85f, 1.00f), float3(0.80f, 1.00f, 0.60f),
                                float3(0.65f, 0.55f, 1.00f), float3(1.00f, 0.95f, 0.85f), float3(0.50f, 1.00f, 0.85f) };

struct Reflet {
    float4 position [[position]];
    float2 centre [[flat]];
    float rayon [[flat]];
    float3 e [[flat]];
};

vertex Reflet vsReflet(uint vid [[vertex_id]], uint iid [[instance_id]],
                       constant Uniformes& u [[buffer(1)]],
                       constant float4* lut [[buffer(2)]],
                       const device Etoile* liste [[buffer(3)]]) {
    Reflet o;
    o.position = float4(2.0f, 2.0f, 0.0f, 1.0f); o.centre = 0.0f; o.rayon = 1.0f; o.e = 0.0f;
    uint j = iid / 6u, k = iid % 6u;
    if (j >= MAX_REFLETS) return o;
    Eval v = evaluer(liste[j], u);
    if (!v.visible || v.diffus) return o;
    float2 C = float2(u.p0.x, u.p0.y) * 0.5f;
    float2 rel = (v.q1 - C) / C;                               // -1..1 dans l'image
    float dedans = doux((1.3f - max(fabs(rel.x), fabs(rel.y))) / 0.3f);   // s'éteint quand l'étoile sort du cadre
    float force = doux((u.p6.y - v.mapp) / 3.0f) * dedans;
    if (force <= 0.0f) return o;
    float2 g = C + (v.q1 - C) * REFLET_T[k];
    float R = REFLET_R[k] * u.p0.y;
    float sx = (vid & 1u) ? R : -R, sy = (vid & 2u) ? R : -R;
    float2 c = g + float2(sx, sy);
    o.position = float4(c.x / u.p0.x * 2.0f - 1.0f, 1.0f - c.y / u.p0.y * 2.0f, 0.0f, 1.0f);
    o.centre = g; o.rayon = R;
    o.e = u.p6.x * force * REFLET_C[k] * sature(lut[v.couleur].xyz, 0.6f)
          * (1.0f + 0.8f * doux((111.0f - float(v.couleur)) / 70.0f));     // 0.8 : étoiles bleues, reflets plus forts
    return o;
}

fragment float4 fsReflet(Reflet r [[stage_in]]) {
    float d = length(r.position.xy - r.centre) / r.rayon;
    float bord = doux((1.0f - d) / 0.18f);                     // bord adouci
    return float4(r.e * bord * (0.55f + 0.45f * d * d), 0.0f); // bord un peu plus clair, comme un vrai fantôme
}

// ------------------------------------------------------------------ lueurs des étoiles non lues
// Quand le budget d'étoiles (etoiles_max) oblige à laisser de côté les plus faibles d'une feuille, leur lumière
// totale (préparée dans ciel.bin pour chaque seuil) est déposée en une seule tache gaussienne : centrée sur les
// étoiles de la feuille, aussi large qu'elles à l'écran. De loin, c'est exactement ce qu'on verrait.
vertex Tache vsLueur(uint vid [[vertex_id]], uint iid [[instance_id]],
                     constant Uniformes& u [[buffer(1)]],
                     constant float4* lut [[buffer(2)]],
                     const device Lueur* lu [[buffer(3)]]) {
    Lueur L = lu[iid];
    float3 v1 = L.c.xyz - u.pos.xyz, v0 = L.c.xyz - u.posAv.xyz;
    float3 c1 = float3(dot(v1, u.droite.xyz), dot(v1, u.haut.xyz), dot(v1, u.avant.xyz));
    float3 c0 = float3(dot(v0, u.droiteAv.xyz), dot(v0, u.hautAv.xyz), dot(v0, u.avantAv.xyz));
    if (c1.z < 1e-3f || c0.z < 1e-3f) return vide();
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float2 q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    float2 q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    float flux = min(L.l.x * (100.0f / max(dot(v1, v1), 1e-6f)) * u.p0.w, 3.0e4f);
    float sp = f * L.c.w / c1.z;                              // dispersion à l'écran (px)
    float var = u.p1.y + sp * sp;
    float s = 0.001f * u.p1.x;                                // on dessine jusqu'au millième du seuil
    float pic = flux / (2.0f * M_PI_F * var);
    if (pic <= s || sp > 0.25f * H) return vide();
    float r = min(min(sqrt(2.0f * var * log(pic / s)), 3.5f * sqrt(var)), 0.25f * H);
    Tache t;
    t.position = coin(vid, q0, q1 - q0, r, W, H);
    t.p0 = q0; t.d = q1 - q0;
    t.a = float3(1.0f / var, 0.0f, 1.0f / var);
    t.v = 0.0f;
    t.w = float3(flux, 0.0f, 0.0f);
    t.couleur = couleur_etoile(lut, uint(L.l.y) & 0xFFu, u);
    return t;
}

// ------------------------------------------------------------------ étoile résolue (destination toute proche)
// 0.7 : une étoile qu'on approche à quelques rayons devient un disque : sphère vue en perspective, assombrie vers
// le bord, couverte de cellules de convection qui bouillonnent (quelques cellules géantes et un contour irrégulier
// pour une supergéante comme Bételgeuse, de petits grains pour une naine comme le Soleil), entourée d'une fine
// atmosphère lumineuse. Le processeur calcule sa position en double précision, relative à la caméra et en rayons
// de l'étoile : rien ne tremble, même à quelques rayons.
struct Disque {
    float4 c;      // centre (repère caméra : x droite, y haut, z avant), en rayons de l'étoile ; w = -
    float4 col;    // couleur de surface (lumière linéaire, luminance 1) ; w = éclat au centre
    float4 p;      // cellules par rayon, temps (s), assombrissement du bord, irrégularité du contour
    float4 e;      // carré à dessiner : centre (px), demi-côté (px) ; w = apparition (0 à 1)
    float4 r;      // rotation de l'étoile (rad) ; taches solaires (0 ou 1) ; teinte (0 à 1) ; couronne (0 à 1)
    float4 m;      // graine (0 à 1) ; détail (0 à 3) ; lueur de l'objectif (multiplicateur) ; palette (0 rouge, 1 soleil)
};

vertex Ecran vsDisque(uint vid [[vertex_id]],
                      constant Uniformes& u [[buffer(1)]],
                      constant Disque& d [[buffer(4)]]) {
    float2 coin = float2((vid & 1u) ? 1.0f : -1.0f, (vid & 2u) ? 1.0f : -1.0f);
    float2 p = d.e.xy + coin * d.e.z;
    Ecran s;
    s.position = float4(p.x / u.p0.x * 2.0f - 1.0f, 1.0f - p.y / u.p0.y * 2.0f, 0.0f, 1.0f);
    return s;
}

static float3 tourner_y(float3 n, float a) {
    float c = cos(a), s = sin(a);
    return float3(c * n.x + s * n.z, n.y, -s * n.x + c * n.z);
}

// 0.8 : étoile vue de près, « chevelue ». Surface : cellules de convection et grain ; taches solaires (étoiles comme
// le Soleil) ; teinte rouge marbrée pour les géantes et naines rouges (d'après les vues du SDO à 30,4 nm), teinte
// orangée pour le mode « taches ». Autour : atmosphère, halo de l'objectif (en pixels, un peu surexposé),
// couronne en rayons, protubérances (filaments en crêtes au bord, en quelques longitudes actives) et, toutes les
// 40 s environ, une éjection de masse coronale qui s'éloigne. Détail réglé par la qualité (0 à 3).
// Prototype sur processeur, même calcul : Outils/prototype_etoile.c.
fragment float4 fsDisque(Ecran s [[stage_in]],
                         constant Uniformes& u [[buffer(1)]],
                         constant Disque& d [[buffer(4)]]) {
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float3 v = normalize(float3((s.position.x - 0.5f * W) / f, -(s.position.y - 0.5f * H) / f, 1.0f));
    float3 c = d.c.xyz;
    float b = dot(v, c);                                  // le long du rayon : point le plus proche du centre
    if (b <= 0.0f) return float4(0.0f);
    float h2 = max(dot(c, c) - b * b, 0.0f);              // distance du rayon au centre, au carré (en rayons)
    float h = sqrt(h2);
    float pix = length(c) / f;                            // taille d'un pixel à cette distance (en rayons)
    float3 wb = v * b - c;                                // du centre vers le point le plus proche du rayon
    float3 dirb = wb / max(length(wb), 1e-6f);            // (nul au centre exact : pas de division par zéro)
    float t = d.p.y;
    int detail = int(d.m.y + 0.5f);
    float bord = 1.0f + d.p.w * (fbm3(dirb * 2.5f + t * 0.02f, 3) - 0.5f);   // contour (irrégulier ou rond)
    float3 L = float3(0.0f);
    if (h < bord) {
        float tt = b - sqrt(max(bord * bord - h2, 0.0f));
        float3 n = normalize(v * tt - c);                 // normale à la surface
        float mu = clamp(-dot(n, v), 0.0f, 1.0f);
        float3 m = tourner_y(n, d.r.x);                   // l'étoile tourne lentement sur elle-même
        float k = d.p.x;
        float cel = cellules(m * k, t * 0.25f);           // centres chauds et vifs, bords sombres
        float gr = detail >= 1 ? fbm3(m * (k * 3.0f) + t * 0.04f, 3) : 0.5f;
        float conv = clamp(1.15f - 1.1f * cel, 0.0f, 1.0f) * 0.75f + 0.45f * gr;
        float limb = max(1.0f - d.p.z * (1.0f - mu) - 0.2f * (1.0f - mu) * (1.0f - mu), 0.05f);
        float ctr = k < 3.0f ? 1.0f : 0.75f;              // cellules géantes : granulation bien marquée
        float I = limb * (1.3f - ctr + ctr * conv);
        if (d.r.y > 0.5f && detail >= 1) {                // taches solaires : groupes épars, en deux ceintures
            float lat = fabs(m.y);
            float ceinture = doux((lat - 0.05f) / 0.08f) * (1.0f - doux((lat - 0.40f) / 0.10f));
            float act = doux((fbm3(m * 1.6f + float3(d.m.x * 37.0f, 0.0f, 0.0f), 2) - 0.48f) / 0.10f) * ceinture;
            float sp = fbm3(m * 9.0f + float3(0.0f, d.m.x * 13.0f, 0.0f), 3) * act;
            float pen = doux((sp - 0.47f) / 0.04f);                     // pénombre
            float omb = doux((sp - 0.56f) / 0.03f);                     // ombre
            float fil = detail >= 2 ? 0.75f + 0.25f * bruit3(m * 120.0f) : 0.85f;
            I *= mix(1.0f, mix(0.55f * fil, 0.06f, omb), pen);
            float fac = doux((sp - 0.36f) / 0.08f) * (1.0f - pen) * (1.0f - mu);   // facules près du bord
            I *= 1.0f + 0.8f * fac;
        }
        float3 col = d.col.xyz * I;
        if (d.r.z > 0.0f) {                               // teintes : rouge marbré, ou orangé (mode taches)
            float J;
            float3 sombre, orange, jaune;
            if (d.m.w > 0.5f) {
                float pl = detail >= 1 ? doux((fbm3(m * 2.2f + float3(0.0f, d.m.x * 11.0f, 0.0f), 2) - 0.55f) / 0.12f) : 0.0f;
                J = I * 0.85f * (1.0f + 0.5f * pl);
                sombre = float3(0.40f, 0.10f, 0.0f); orange = float3(1.0f, 0.55f, 0.10f); jaune = float3(1.0f, 0.92f, 0.62f);
            } else {
                float fl = detail >= 2 ? (1.0f - fabs(2.0f * fbm3(m * 5.0f + float3(t * 0.01f, 0.0f, 0.0f), 3) - 1.0f))
                           * doux((fbm3(m * 1.3f + float3(7.0f, d.m.x * 3.0f, 0.0f), 2) - 0.52f) / 0.08f) : 0.0f;
                float mo = detail >= 2 ? 0.80f + 0.40f * fbm3(m * 14.0f + float3(0.0f, 0.0f, t * 0.03f), 2) : 1.0f;
                float pl = detail >= 1 ? doux((fbm3(m * 2.2f + float3(0.0f, d.m.x * 11.0f, 0.0f), 2) - 0.55f) / 0.12f) : 0.0f;
                J = (0.30f + 0.32f * I) * mo * (1.0f + 0.9f * pl) * (1.0f - 0.45f * doux((fl - 0.90f) / 0.05f));
                sombre = float3(0.20f, 0.008f, 0.0f); orange = float3(0.95f, 0.10f, 0.005f); jaune = float3(1.0f, 0.45f, 0.12f);
            }
            float3 pal = J < 0.6f ? mix(sombre, orange, J / 0.6f) : mix(orange, jaune, clamp((J - 0.6f) / 0.7f, 0.0f, 1.0f));
            col = mix(col, pal * 1.25f, d.r.z);
        }
        L = col * (d.col.w * clamp((bord - h) / max(pix, 1e-5f), 0.0f, 1.0f));     // bord adouci sur un pixel
    }
    float ex = max(h - bord, 0.0f);
    float dehors = clamp((h - bord) / max(pix, 1e-5f) + 1.0f, 0.0f, 1.0f);
    float epx = ex / max(pix, 1e-6f) / u.p11.z;           // distance au bord en pixels (à 1080 lignes)
    float3 ch = mix(d.col.xyz, float3(1.0f), 0.35f);      // couleur du halo, un peu adoucie
    // atmosphère (en rayons) et halo de l'objectif (en pixels) : on garde le halo de près, un peu surexposé
    L += ch * (d.col.w * (0.25f * exp(-ex / 0.05f) + d.m.z * (0.14f * exp(-epx / 28.0f) + 0.03f * exp(-epx / 140.0f))) * dehors);
    if (detail >= 1 && d.r.w > 0.0f) {
        float3 m3 = tourner_y(dirb, d.r.x);
        float ray = fbm3(m3 * 4.0f + float3(0.0f, t * 0.01f, 0.0f), 3);              // couronne en rayons
        L += ch * (d.col.w * d.r.w * (0.5f + ray) * exp(-ex / 0.35f) * exp(-epx / 400.0f) * 0.06f * dehors);
        if (detail >= 2 && ex < 0.6f) {                   // protubérances : filaments en crêtes, longitudes actives
            float act = doux((fbm3(m3 * 1.7f + float3(d.m.x * 5.0f, 0.0f, 0.0f), 2) - 0.50f) / 0.08f);
            if (act > 0.001f) {
                float cr = 1.0f - fabs(2.0f * fbm3(m3 * 6.0f + float3(0.0f, 0.0f, ex * 9.0f - t * 0.06f), 4) - 1.0f);
                float pr = powr(cr, 8.0f) * exp(-ex / 0.10f) * act;
                float3 cp = mix(d.col.xyz, float3(1.0f, 0.30f, 0.12f), 0.6f);        // rouge-rose (H-alpha)
                L += cp * (d.col.w * pr * 1.5f * d.r.w * dehors);
            }
        }
        if (detail >= 2) {                                // éjection de masse coronale, toutes les 40 s environ
            float cyc = (t + d.m.x * 40.0f) / 40.0f;
            float ph = fract(cyc);
            if (ph < 0.6f) {
                float3 e1 = normalize(cross(float3(0.0f, 1.0f, 0.0f), c)), e2 = cross(normalize(c), e1);
                float alpha = atan2(dot(dirb, e2), dot(dirb, e1));
                float a0 = 6.2831853f * fract(sin(floor(cyc) * 12.9898f + d.m.x * 78.233f) * 43758.5453f);
                float da = alpha - a0;
                da -= 6.2831853f * floor(da / 6.2831853f + 0.5f);
                float sv = ph / 0.6f;
                float rf = 1.0f + 3.0f * powr(sv, 0.7f), rr = 1.0f + ex, ep = 0.04f + 0.12f * sv;
                float coq = exp(-(rr - rf) * (rr - rf) / ep) * exp(-da * da / (0.18f + 0.25f * sv));
                float tex = 0.5f + 0.9f * (1.0f - fabs(2.0f * fbm3(m3 * 5.0f + float3(sv * 2.0f, 0.0f, 0.0f), 3) - 1.0f));
                float rem = rr < rf ? 0.25f * exp(-da * da / 0.3f) * doux((rr - 1.0f) / 0.3f) : 0.0f;
                float3 cc = mix(d.col.xyz, float3(1.0f, 0.55f, 0.35f), 0.3f);
                L += cc * (d.col.w * (coq * tex + rem) * (1.0f - sv) * (1.0f - sv) * 0.55f * d.r.w * dehors);
            }
        }
    }
    return float4(L * d.e.w, 0.0f);
}

// ------------------------------------------------------------------ galaxies lointaines (à l'infini)
vertex Tache vsGalaxie(uint vid [[vertex_id]], uint iid [[instance_id]],
                       const device Galaxie* ga [[buffer(0)]],
                       constant Uniformes& u [[buffer(1)]],
                       constant float4* lut [[buffer(2)]]) {
    Galaxie g = ga[iid];
    float3 n = float3(g.n);
    float3 c1 = float3(dot(n, u.droite.xyz), dot(n, u.haut.xyz), dot(n, u.avant.xyz));
    float3 c0 = float3(dot(n, u.droiteAv.xyz), dot(n, u.hautAv.xyz), dot(n, u.avantAv.xyz));
    if (c1.z < 0.05f || c0.z < 0.05f) return vide();
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float2 q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    float2 q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    // dérivée de la projection appliquée aux deux demi-axes : ellipse à l'écran
    float3 a = float3(g.a), b = float3(g.b);
    float3 ca = float3(dot(a, u.droite.xyz), dot(a, u.haut.xyz), dot(a, u.avant.xyz));
    float3 cb = float3(dot(b, u.droite.xyz), dot(b, u.haut.xyz), dot(b, u.avant.xyz));
    float2 ja = float2(f * (ca.x - c1.x / c1.z * ca.z) / c1.z, -f * (ca.y - c1.y / c1.z * ca.z) / c1.z);
    float2 jb = float2(f * (cb.x - c1.x / c1.z * cb.z) / c1.z, -f * (cb.y - c1.y / c1.z * cb.z) / c1.z);
    float s11 = ja.x * ja.x + jb.x * jb.x + u.p1.y;
    float s12 = ja.x * ja.y + jb.x * jb.y;
    float s22 = ja.y * ja.y + jb.y * jb.y + u.p1.y;
    float det = s11 * s22 - s12 * s12;
    float flux = min(g.f * u.p0.w * u.p2.z, 3.0e4f);
    if (flux < 2e-4f * u.p1.x) return vide();
    Tache t;
    t.position = coin(vid, q0, q1 - q0, min(3.5f * sqrt(max(s11, s22)), u.p3.z), W, H);
    t.p0 = q0; t.d = q1 - q0;
    t.a = float3(s22 / det, -s12 / det, s11 / det);
    t.v = 0.0f;
    t.w = float3(flux, 0.0f, 0.0f);
    t.couleur = sature(lut[g.c & 0xFFu].xyz, u.p2.w);
    return t;
}

// ------------------------------------------------------------------ nébuleuses (lancer de rayons)
// Volume « 2,5D » : la photo calibrée donne la couleur et l'éclat vus de la Terre ; la profondeur vient d'un modèle,
// choisi selon l'objet. La lumière de chaque ligne de visée terrestre est répartie en profondeur (profil d'intégrale 1) :
//   0 « cuvette »  : une couche centrée sur zf(r) = max(z0 - r²/2ρ, zmin), d'épaisseur tau(r)
//                    (régions HII au bord d'un nuage : Orion, Lagune, Aigle...) ;
//   1 « coquille » : deux couches, aux deux traversées d'un ellipsoïde (Rosette, planétaires, Crabe, Dentelles du
//                    Cygne) ; la lumière d'un point de la photo se partage entre l'avant et l'arrière (de 10 à 90 %,
//                    par grandes plages douces) : vue de côté, l'avant et l'arrière ne sont pas deux copies de la photo.
// Hors de l'ellipse projetée, une seule couche au milieu (la photo y a été atténuée). Les couches ondulent (bruit 3D).
// Vue de la Terre, la somme le long du rayon redonne la photo ; vue d'ailleurs, la forme est plausible.
// Repère local : x vers l'est, y vers le nord, z en s'éloignant de la Terre.
struct Nebuleuse {
    float4 centre;            // xyz : origine du repère local (pc, repère galactique) ; w : type (0, 1)
    float4 est, nord, visee;  // axes locaux
    float4 bmin, bmax;        // boîte englobante (pc, repère local) ; la photo couvre bmin.xy -> bmax.xy ;
                              // bmin.w : éclat physique du blanc de la photo (échelle)
    float4 forme;             // cuvette : z au centre, rayon de courbure, z minimal ; w : relief (pc)
    float4 epaisseur;         // tau au centre, croissance par pc, tau maximal ; w : modulation (grumeaux)
    float4 ell0, ell1, ell2;  // ellipsoïde : centre (x, y, z), Q11 ; Q22, Q33, Q12, Q13 ;
                              // Q23, échelle des motifs du bruit, rayon moyen de l'ellipse projetée (pc)
    float4 rendu;             // gain × exposition / focale², nombre de pas, texel de la photo (pc), texels du bruit
};


// Bruit stocké comme 0,5 + x/6 : on retrouve x, de loi normale réduite (Outils/preparer_nebuleuses.py)
static float gauss(texture3d<float> b, float3 c, float lod) {
    constexpr sampler rep(filter::linear, mip_filter::linear, address::repeat);
    return 6.0f * (b.sample(rep, c, level(max(lod, 0.0f))).r - 0.5f);
}

fragment float4 fsNebuleuse(Ecran s [[stage_in]],
                            constant Uniformes& u [[buffer(0)]],
                            constant Nebuleuse& n [[buffer(1)]],
                            texture2d<float> img [[texture(0)]],
                            texture3d<float> bruit [[texture(1)]]) {
    constexpr sampler lin(filter::linear, mip_filter::linear, address::clamp_to_zero);
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float kn = H / max(u.p12.w, 1.0f);                          // pixels de calcul par pixel des nébuleuses (2 ou plus)
    float2 pix = s.position.xy * kn;                            // centre du bloc de kn × kn pixels
    float3 dc = float3((pix.x - 0.5f * W) / f, -(pix.y - 0.5f * H) / f, 1.0f);
    float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
    float3 o = u.pos.xyz - n.centre.xyz;
    float3 ol = float3(dot(o, n.est.xyz), dot(o, n.nord.xyz), dot(o, n.visee.xyz));
    float3 dl = float3(dot(d, n.est.xyz), dot(d, n.nord.xyz), dot(d, n.visee.xyz));
    float3 inv = 1.0f / dl;                                     // entrée et sortie de la boîte
    float3 ta = (n.bmin.xyz - ol) * inv, tb = (n.bmax.xyz - ol) * inv;
    float t0 = max(max(max(min(ta.x, tb.x), min(ta.y, tb.y)), min(ta.z, tb.z)), 0.0f);
    float t1 = min(min(max(ta.x, tb.x), max(ta.y, tb.y)), max(ta.z, tb.z));
    if (!(t1 > t0)) return float4(0.0f);
    int N = int(n.rendu.y);
    bool coquille = n.centre.w > 0.5f;
    float dt = (t1 - t0) / float(N);
    float j = alea(uint2(s.position.xy), 17u);                  // décalage fixe par pixel : pas de scintillement
    float2 taille = n.bmax.xy - n.bmin.xy;
    float tx = n.rendu.w, relief = n.forme.w, kb = n.ell2.y, px = kn / f;
    float pasxy = 0.5f * dt * length(dl.xy);                   // avance dans le plan de la photo à chaque pas
    // Les grumeaux (bruit d'éclat) n'apparaissent que de biais : de face, comme depuis la Terre, la photo reste fidèle
    float biais = n.epaisseur.w * sqrt(max(1.0f - dl.z * dl.z, 0.0f));
    float3 E = 0.0f;
    for (int k = 0; k < N; k++) {
        float t = t0 + (float(k) + j) * dt;
        float3 p = ol + dl * t;
        // profondeur(s) de la matière à la verticale de (x, y), sans les ondulations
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
            if (D <= 0.0f)            // hors de l'ellipse : la couche s'épaissit un peu (pas de « tranche » de côté)
                tau = min(tau + 0.5f * (sqrt(max(C + 1.0f - B * B / A, 1.0f)) - 1.0f) * n.ell2.z, 3.0f * n.epaisseur.x);
        }
        float marge = 3.0f * (tau + relief);
        if (p.z < za - marge || p.z > zb + marge) continue;    // loin de la matière : rien à lire
        if (coquille && p.z > za + marge && p.z < zb - marge) continue;   // dans le creux de la coquille
        float F = max(t * px, 0.5f * dt);                       // plus petit détail utile ici (pc)
        float Fi = max(t * px, pasxy);                          // idem pour la photo
        float z = p.z - relief * gauss(bruit, p * (0.05f * kb), log2(F * tx * 0.05f * kb));   // ondulations
        float qa = (z - za) / tau, qb = (z - zb) / tau, w;
        if (coquille && zb > za) {
            // part de l'avant : de 10 à 90 % selon l'endroit, par grandes plages douces
            float sp = clamp(0.5f + 0.3f * gauss(bruit, float3(p.xy * (0.06f * kb), 0.37f), log2(F * tx * 0.06f * kb)),
                             0.1f, 0.9f);
            w = sp * exp(-0.5f * qa * qa) + (1.0f - sp) * exp(-0.5f * qb * qb);
        } else {
            w = exp(-0.5f * qa * qa);
        }
        w *= 0.39894228f / tau;                                 // profil gaussien d'intégrale 1
        if (w < 1e-6f) continue;
        float2 uv = (p.xy - n.bmin.xy) / taille;
        float3 c = img.sample(lin, uv, level(max(log2(Fi / n.rendu.z), 0.0f))).rgb * n.bmin.w;
        float m = 1.0f;
        if (biais > 0.01f) {
            float x = 1.3867505f * (0.6f * gauss(bruit, p * (0.16f * kb), log2(F * tx * 0.16f * kb))   // grumeaux
                                  + 0.4f * gauss(bruit, p.zxy * (0.5f * kb) + 0.37f, log2(F * tx * 0.5f * kb)));
            m = max(1.0f + biais * x, 0.0f);
        }
        E += c * (w * m * dt);
    }
    return float4(E * n.rendu.x, 0.0f);
}

// ------------------------------------------------------------------ passe finale
struct UniformesFinal {
    float4 p0;      // n° d'image, opacité du texte, largeur, hauteur (px)
    float4 texte;   // x, y, largeur, hauteur du texte (px)
    float4 p1;      // gamma de la luminosité (1 = réglage de base), focale (px), gain de la Voie lactée, niveau de détail
    float4 droite, haut, avant;   // caméra (repère galactique) ; droite.w = part de couleur de la Voie lactée ;
                                  // haut.w = gamma de la Voie lactée (luminosité moins voie_lactee_decalage crans) ;
                                  // avant.w = temps (s, pour les animations)
    float4 pos;     // caméra / rayon de la sphère peinte ; w = fondu (1 dans la sphère)
    float4 ha;      // voile H-alpha : gain (0 = aucun), niveau de détail ; zw = définition de calcul des étoiles (px)
    float4 tn0;     // trou noir : position (repère caméra : x droite, y haut, z avant), en rayons de Schwarzschild ;
                    // w = style (0 = aucun ; 1 = actif ; 2 = calme ; 3 = dormant, sans disque)
    float4 tn1;     // normale du disque (repère caméra) ; w = éclat du disque
    float4 tn2;     // disque : rayon intérieur, rayon extérieur (r_s), effet Doppler (0 à 1), opacité
    float4 tn3;     // compagnon : position par rapport au trou (repère caméra, r_s) ; w = rayon (r_s, 0 = aucun)
    float4 tn4;     // compagnon : couleur et éclat (lumière linéaire) ; w = pas de calcul au plus (0 = champ faible seul)
    float4 fl0;     // 0.8 : reflet d'objectif : centre (px de l'écran), intensité (0 = aucun), taille (px)
    float4 fl1;     // couleur (lumière linéaire) ; w = angle des rayons (rad)
    float4 fl2;     // force des rayons, de la traînée, des fantômes ; longueur des rayons et de la traînée (× taille)
    float4 fl3;     // 0.9 : point chaud mesuré (1 = oui, 2 = oui, sans lissage : nouveau trou noir) ; centre et
                    // demi-côté (px) du carré où on le cherche
    float4 cg0, cg1, cg2;   // 0.9 : centre galactique (image Roman) : texture u = cg0.xyz·q / cg2.xyz·q,
                            // v = cg1.xyz·q / cg2.xyz·q ; cg0.w niveau de détail ; cg1.w force ; cg2.w = 1 si présente
};

// Fond de ciel : lueur de la Voie lactée (carte de Gaia EDR3 sans les étoiles déjà dessinées, couches codées
// e = (brillance / 0,4)^(1/4)). La lueur galactique est peinte sur une sphère centrée sur le Soleil : en voyage
// elle se déplace comme le ferait une lueur lointaine (parallaxe approchée). Les Nuages de Magellan (deux disques
// doux autour de leurs centres, mêmes valeurs que preparer_voie_lactee.py) restent à l'infini.
static float2 uv_galactique(float3 d) {        // direction (repère galactique) -> coordonnées de la carte
    return float2(0.5f - atan2(d.y, d.x) * (0.5f / M_PI_F), 0.5f - asin(clamp(d.z, -1.0f, 1.0f)) * (1.0f / M_PI_F));
}

static float disque(float3 d, float3 c, float r_plein, float r_nul) {   // 1 au centre, 0 au-delà de r_nul (degrés)
    float a = acos(clamp(dot(d, c), -1.0f, 1.0f)) * (180.0f / M_PI_F);
    return clamp((r_nul - a) / (r_nul - r_plein), 0.0f, 1.0f);
}

static float magellan(float3 d) {
    return max(disque(d, float3(0.15259f, -0.82573f, -0.54303f), 5.5f, 7.5f),    // Grand Nuage (l 280,47° b -32,89°)
               disque(d, float3(0.38760f, -0.60121f, -0.69879f), 2.6f, 3.8f));   // Petit Nuage (l 302,81° b -44,33°)
}

// Lumière du ciel dans une direction d (repère galactique). 0.7 : plus un voile H-alpha très léger, rouge vif
// (carte composite WHAM-SHASSA-VTSS, 656 nm), peint sur la même sphère que la Voie lactée.
// 0.9 : centre galactique vu par le télescope Roman (NASA, STScI, Caltech/IPAC), 3° sur 3,3°. On n'en garde que le
// détail fin, en facteur de la lueur (valeur = 64 × facteur, linéaire ; étoiles du catalogue effacées, fondu vers 1
// sur 0,77° avant ses bords) : couleur et lumière d'ensemble restent celles de la carte, le raccord est invisible.
static float detail_centre(float3 q, texture2d<float> cg, constant UniformesFinal& u) {
    constexpr sampler sc(filter::linear, mip_filter::linear, address::clamp_to_edge);
    if (u.cg2.w <= 0.0f) return 1.0f;
    float zc = dot(q, u.cg2.xyz);
    if (zc < 0.99f) return 1.0f;                               // plus de 8° du centre (et jamais à l'opposé)
    float2 t = float2(dot(q, u.cg0.xyz), dot(q, u.cg1.xyz)) / zc;
    if (t.x <= 0.0f || t.y <= 0.0f || t.x >= 1.0f || t.y >= 1.0f) return 1.0f;
    float v = cg.sample(sc, t, level(u.cg0.w)).r;
    return max(1.0f + u.cg1.w * (v * (255.0f / 64.0f) - 1.0f), 0.0f);
}

static float3 ciel(texture2d<float> vl, texture2d<float> ha, texture2d<float> cg, float3 d, constant UniformesFinal& u) {
    constexpr sampler sv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge);
    float3 o = u.pos.xyz;
    float b = dot(o, d), t = -b + sqrt(max(b * b - dot(o, o) + 1.0f, 0.0f));
    float3 q = normalize(o + t * d);                                      // point de la sphère vu dans cette direction
    float2 uv = uv_galactique(q);
    float3 g = vl.sample(sv, uv, level(u.p1.w)).rgb;
    float3 e = vl.sample(sv, uv_galactique(d), level(u.p1.w)).rgb;
    float3 g4 = g * g, e4 = e * e;
    float3 x = u.p1.z * (g4 * g4 * (detail_centre(q, cg, u) * (1.0f - magellan(q)) * u.pos.w) + e4 * e4 * magellan(d));
    float l = dot(x, float3(0.2126f, 0.7152f, 0.0722f));                 // couleurs atténuées (réglage)
    x = l + u.droite.w * (x - l);
    if (u.ha.x > 0.0f) {
        float h = ha.sample(sv, uv, level(u.ha.y)).r;
        x += (u.p1.z * u.ha.x * h * h * u.pos.w) * float3(1.0f, 0.07f, 0.10f);
    }
    return x;
}

vertex Ecran vsEcran(uint vid [[vertex_id]]) {                 // un seul triangle qui couvre l'écran
    float2 p = float2(float((vid << 1) & 2u), float(vid & 2u));
    Ecran s; s.position = float4(p * 2.0f - 1.0f, 0.0f, 1.0f);
    return s;
}

static float vers_srgb(float x) {                             // lumière -> valeur (norme sRGB)
    return x <= 0.0031308f ? 12.92f * x : 1.055f * powr(x, 1.0f / 2.4f) - 0.055f;
}

// Luminosité (flèches) : gamma sur la luminance, les couleurs ne changent pas
static float3 gamma_lum(float3 x, float g) {
    if (fabs(g - 1.0f) < 0.001f) return x;
    float l = dot(x, float3(0.2126f, 0.7152f, 0.0722f));
    return l > 1e-20f ? x * powr(l, g - 1.0f) : float3(0.0f);
}

// Lumière des étoiles (taches et étoiles faibles) pour un pixel de l'écran centré en pe (pixels de l'écran).
// 0.7 : les étoiles sont calculées à une autre définition (u.ha.zw) ; chaque pixel d'écran prend la moyenne des
// pixels de calcul qu'il recouvre, pondérés par la surface commune (au plus 3 × 3 pour un rapport de 2) : toute
// la lumière déposée est comptée, une seule fois. Calcul moins fin que l'écran : même règle (agrandissement).
static float3 etoiles_ecran(float2 pe, texture2d<float> hdr, const device uint* acc, constant UniformesFinal& u) {
    float2 k = u.ha.zw / u.p0.zw;                             // pixels de calcul par pixel d'écran
    int2 m = int2(u.ha.zw) - 1;
    float2 a = (pe - 0.5f) * k, b = (pe + 0.5f) * k;          // surface du pixel d'écran, en pixels de calcul
    int2 i0 = int2(floor(a)), i1 = min(int2(ceil(b)) - 1, i0 + 3);
    float3 x = float3(0.0f);
    for (int j = i0.y; j <= i1.y; j++) {
        float wy = min(b.y, float(j + 1)) - max(a.y, float(j));
        if (wy <= 0.0f) continue;
        for (int i = i0.x; i <= i1.x; i++) {
            float w = (min(b.x, float(i + 1)) - max(a.x, float(i))) * wy;
            if (w <= 0.0f) continue;
            uint2 p = uint2(clamp(int2(i, j), int2(0), m));
            uint q = (p.y * uint(u.ha.z) + p.x) * 3u;
            float3 f = float3(float(acc[q]), float(acc[q + 1u]), float(acc[q + 2u])) * (1.0f / ECHELLE_ACC);
            x += w * (hdr.read(p).rgb + f);
        }
    }
    return x / (k.x * k.y);
}

// Toute la lumière vue dans une direction (repère caméra) : étoiles, nébuleuses et ciel, gammas compris.
// Pour la lentille d'un trou noir : on va chercher l'image là d'où la lumière vient réellement.
static float3 fond(float3 dc, texture2d<float> hdr, texture2d<float> neb, const device uint* acc,
                   texture2d<float> vl, texture2d<float> ha, texture2d<float> cg, constant UniformesFinal& u) {
    constexpr sampler bil(filter::linear, address::clamp_to_edge);
    float W = u.p0.z, H = u.p0.w, f = u.p1.y;
    float3 x = float3(0.0f);
    if (dc.z > 1e-4f) {
        float2 q = float2(0.5f * W + f * dc.x / dc.z, 0.5f * H - f * dc.y / dc.z);
        if (q.x >= 0.0f && q.y >= 0.0f && q.x < W && q.y < H) {
            float2 t = q / float2(W, H);
            x = gamma_lum(max(etoiles_ecran(q, hdr, acc, u) + neb.sample(bil, t).rgb, 0.0f), u.p1.x);
        }
    }
    if (u.p1.z > 0.0f) {
        float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
        x += gamma_lum(max(ciel(vl, ha, cg, d, u), 0.0f), u.haut.w);
    }
    return x;
}

// ------------------------------------------------------------------ trou noir (0.7)
// Trou noir de Schwarzschild, en unités de son rayon (r_s = 1). Loin de lui (paramètre d'impact b > 30 r_s), la
// déviation de la lumière est calculée d'un coup (formule du champ faible, deux premiers termes, corrigée pour
// une caméra à distance finie). Près de lui, on suit le rayon pas à pas : sa trajectoire obéit exactement à
// d²x/dλ² = -1,5 h² x / r⁵ (h = |x × dx/dλ|), la forme « newtonienne » de l'équation des orbites de la lumière.
// Le disque d'accrétion (mince) est traversé autant de fois que le rayon le croise : d'où l'anneau qui passe
// par-dessus le trou (l'arrière du disque, relevé par la lentille) et son image sous l'ombre. Une lueur épaisse
// (couche gaussienne, intégrée exactement sur chaque pas) lui donne du volume ; l'anneau de photons, au bord de
// l'ombre, est tracé d'après le paramètre d'impact (3√3/2 r_s) : net, sans dépendre de la longueur des pas.
// Prototype sur processeur (même calcul, en C) : images « Apercu 0.7 trous noirs ».
// Le compagnon (une étoile) est une sphère sur le trajet : il est lui aussi déformé quand il passe derrière.
struct Lentille { float3 dir; float3 emis; float trans; bool capture; float3 disque; };   // disque : sa seule lumière (0.9)

static float erfa(float x) {                          // fonction d'erreur approchée (Winitzki) : écart < 0,001
    float x2 = x * x, a = 0.147f;
    float r = sqrt(1.0f - exp(-x2 * (1.2732395f + a * x2) / (1.0f + a * x2)));
    return x < 0.0f ? -r : r;
}

static float3 couleur_disque(float t, float calme) {   // t : température relative (1 = la plus chaude)
    float3 chaud = mix(float3(1.0f, 0.80f, 0.45f), float3(1.0f, 0.80f, 0.70f), calme);    // actif : or ; calme : saumon
    float3 tiede = mix(float3(1.0f, 0.46f, 0.07f), float3(1.0f, 0.45f, 0.32f), calme);
    float3 froid = mix(float3(0.85f, 0.17f, 0.02f), float3(0.75f, 0.16f, 0.16f), calme);
    float3 c = t > 0.6f ? mix(tiede, chaud, clamp((t - 0.6f) / 0.4f, 0.0f, 1.0f))
                        : mix(froid, tiede, clamp((t - 0.25f) / 0.35f, 0.0f, 1.0f));
    return mix(c, float3(0.82f, 0.88f, 1.0f), clamp((t - 1.0f) / 0.6f, 0.0f, 1.0f));     // décalé vers le bleu
}

// Lumière et opacité d'un point du disque : profil de température d'un disque mince (maximum vers 1,36 fois le
// bord intérieur), filaments qui tournent à la vitesse de Kepler (deux couches fondues l'une dans l'autre, pour
// qu'ils ne s'enroulent jamais trop), effet Doppler (le côté qui vient vers nous est plus vif et plus bleu) et
// décalage gravitationnel vers le rouge.
static float4 lumiere_disque(float3 xh, float3 dv, float rh, float temps, constant UniformesFinal& u) {
    float3 n = u.tn1.xyz;
    float3 e1 = normalize(cross(n, fabs(n.y) < 0.9f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f)));
    float3 e2 = cross(n, e1);
    float phi = atan2(dot(xh, e2), dot(xh, e1));
    float rin = u.tn2.x, rout = u.tn2.y, calme = u.tn0.w > 1.5f ? 1.0f : 0.0f;
    float y = rin / rh;
    float prof = y * y * y * max(1.0f - sqrt(y), 0.0f) * 17.6f;           // 1 au maximum
    float bords = clamp((rh - rin) / (0.06f * rin), 0.0f, 1.0f) * (1.0f - doux((rh - 0.6f * rout) / (0.4f * rout)));
    // filaments
    bool actif = u.tn0.w < 1.5f;                                          // 0.8 : disque actif plus nerveux
    float om = 0.5f * pow(3.0f / rh, 1.5f) * (actif ? 1.6f : 1.0f);      // vitesse angulaire affichée (rad/s)
    float t1 = fmod(temps, 40.0f), t2 = fmod(temps + 20.0f, 40.0f);
    float w1 = 1.0f - fabs(t1 - 20.0f) / 20.0f;
    float lr = log(rh) * 7.0f;
    int oct = actif ? 5 : 4;
    float n1 = fbm3(float3(cos(phi - om * t1) * 3.0f, sin(phi - om * t1) * 3.0f, lr), oct);
    float n2 = fbm3(float3(cos(phi - om * t2) * 3.0f, sin(phi - om * t2) * 3.0f, lr + 17.0f), oct);
    float fil = mix(n2, n1, w1);
    fil = mix(actif ? 0.15f + 3.0f * fil * fil * fil : 0.25f + 1.5f * fil * fil, 0.45f + 1.1f * fil, calme);
    if (actif) {                                       // points chauds qui s'allument et s'éteignent en une demi-seconde
        float pc = phi - om * temps;
        float hs = bruit3(float3(cos(pc) * 4.0f + 9.0f, sin(pc) * 4.0f, lr * 0.8f + temps * 2.2f));
        fil *= 1.0f + 1.6f * doux((hs - 0.62f) / 0.12f);
    }
    // Doppler et décalage gravitationnel
    float v = min(sqrt(0.5f / max(rh - 1.0f, 0.05f)), 0.95f);
    float3 vphi = normalize(cross(n, xh));
    float mu = dot(vphi, -normalize(dv));                                // vers nous : mu > 0
    float g = sqrt(1.0f - v * v) / (1.0f - v * mu) * sqrt(max(1.0f - 1.0f / rh, 0.0f));
    g = mix(1.0f, g, u.tn2.z);
    float tr = sqrt(prof) * g;                                            // température vue
    float3 c = couleur_disque(tr, calme) * (u.tn1.w * prof * fil * bords * g * g * g);
    float a = clamp((0.25f + 0.7f * prof) * bords * u.tn2.w, 0.0f, 0.95f);
    return float4(c, a);
}

static Lentille lentille(float3 v, float temps, constant UniformesFinal& u) {
    Lentille L; L.dir = v; L.emis = float3(0.0f); L.trans = 1.0f; L.capture = false; L.disque = float3(0.0f);
    float3 P = u.tn0.xyz;
    float D = length(P);
    float3 ub = P / D;
    float ct = dot(v, ub);
    float st = sqrt(max(1.0f - ct * ct, 0.0f));
    float b = D * st;                                         // paramètre d'impact (r_s)
    float style = u.tn0.w;
    if (!(ct > -0.3f && b < 30.0f && D < 5.0e4f && u.tn4.w > 0.5f)) {    // champ faible : déviation d'un coup
        if (u.tn3.w > 0.0f) {                                 // compagnon : trajet presque droit jusqu'à lui
            float3 oc = -P - u.tn3.xyz;
            float bq = dot(oc, v), cq = dot(oc, oc) - u.tn3.w * u.tn3.w, dq = bq * bq - cq;
            if (dq > 0.0f && -bq - sqrt(dq) > 0.0f) {
                float3 hit = -P + (-bq - sqrt(dq)) * v;
                float mu = max(dot(normalize(hit - u.tn3.xyz), -v), 0.0f);
                L.emis = u.tn4.xyz * (0.35f + 0.65f * mu); L.trans = 0.0f; L.capture = true;
                return L;
            }
        }
        // qualité modeste (pas de calcul pas à pas) : disque vu en ligne droite, un seul croisement de son plan
        float4 qd = float4(0.0f);
        float td = -1.0f;
        if (u.tn4.w <= 0.5f && style < 2.5f) {
            float vn = dot(v, u.tn1.xyz);
            float t = fabs(vn) > 1e-5f ? dot(P, u.tn1.xyz) / vn : -1.0f;
            float3 xh = -P + t * v;
            float rh = length(xh);
            if (t > 0.0f && rh > u.tn2.x && rh < u.tn2.y) { qd = lumiere_disque(xh, v, rh, temps, u); td = t; }
        }
        float bc0 = 2.598076f * sqrt(max(1.0f - 1.0f / D, 0.0f));
        if (ct > 0.0f && b < bc0) {                           // ombre (le disque passe devant si plus proche)
            L.capture = true; L.trans = 0.0f;
            if (td > 0.0f && td < D * ct) { L.emis = qd.a * qd.rgb; L.disque = L.emis; }
            return L;
        }
        L.emis = qd.a * qd.rgb; L.disque = L.emis; L.trans = 1.0f - qd.a;
        if (ct > -0.999f && st > 1e-7f) {
            float a = min((1.0f + ct) * (1.0f / b + 1.4726216f / (b * b)), 1.5f);    // 15π/32 = 1,4726
            float th = atan2(st, ct) - a;
            float3 w = (v - ct * ub) / st;
            L.dir = cos(th) * ub + sin(th) * w;
        }
        return L;
    }
    float3 x = -P, dv = v;                                    // position du photon (par rapport au trou), vitesse
    float3 hv = cross(x, dv);
    float h2 = dot(hv, hv);
    float3 n = u.tn1.xyz;
    float rfin = max(1.2f * D, 40.0f);                       // au-delà : champ faible (correction finale)
    bool sorti = false;
    int pasMax = int(u.tn4.w);                                // selon la qualité (600 au mieux)
    for (int i = 0; i < pasMax; i++) {
        float r = length(x);
        float dl = min(0.11f * r, 40.0f);
        float r5 = r * r * r * r * r;
        float3 v1 = dv - (0.75f * dl * h2 / r5) * x;           // demi-pas de vitesse (saute-mouton)
        float3 xn = x + dl * v1;
        float rn = length(xn);
        float rn5 = rn * rn * rn * rn * rn;
        dv = v1 - (0.75f * dl * h2 / rn5) * xn;
        if (style < 2.5f) {                                   // disque : croisement de son plan
            float s0 = dot(x, n), s1 = dot(xn, n);
            // lueur épaisse (gaz chaud au-dessus et au-dessous du disque) : couche gaussienne intégrée exactement
            // sur le pas (pas de bandes), épaisseur croissante avec le rayon
            float sm = 0.5f * (s0 + s1);
            float rp = length(0.5f * (x + xn) - sm * n);
            if (rp > u.tn2.x && rp < 1.3f * u.tn2.y) {
                float hz = 0.35f + 0.06f * rp;
                float yv = u.tn2.x / rp;
                float pr = yv * yv * yv * max(1.0f - sqrt(yv), 0.0f) * 17.6f;
                float fade = 1.0f - doux((rp - 0.7f * u.tn2.y) / (0.6f * u.tn2.y));
                float I = fabs(s1 - s0) > 1e-4f * hz ? dl * hz * 0.8862269f * (erfa(s1 / hz) - erfa(s0 / hz)) / (s1 - s0)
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
        if (u.tn3.w > 0.0f) {                                 // compagnon : sphère sur ce morceau de trajet ?
            float3 C = u.tn3.xyz, seg = xn - x;
            float tt = clamp(dot(C - x, seg) / max(dot(seg, seg), 1e-12f), 0.0f, 1.0f);
            float3 pc = x + tt * seg - C;
            if (dot(pc, pc) < u.tn3.w * u.tn3.w) {
                float3 dn = normalize(seg), oc = x - C;
                float bq = dot(oc, dn), cq = dot(oc, oc) - u.tn3.w * u.tn3.w;
                float3 hit = x + max(-bq - sqrt(max(bq * bq - cq, 0.0f)), 0.0f) * dn;
                float mu = max(dot(normalize(hit - C), -dn), 0.0f);
                L.emis += L.trans * u.tn4.xyz * (0.35f + 0.65f * mu);
                L.trans = 0.0f; L.capture = true;
                return L;
            }
        }
        x = xn;
        if (rn < 1.0f) { L.capture = true; break; }
        if (L.trans < 0.02f) { L.capture = true; break; }
        if (rn > rfin && dot(xn, dv) > 0.0f) { sorti = true; break; }
    }
    float3 du = normalize(dv);
    if (sorti) {                                              // reste du trajet jusqu'à l'infini : champ faible
        float3 xu = normalize(x);
        float c0 = dot(xu, du);
        float bb = sqrt(h2) / max(length(dv), 1e-6f);
        float a = (1.0f - c0) / max(bb, 1e-3f);
        float3 vers = -(xu - c0 * du);
        float lv = length(vers);
        if (lv > 1e-6f) du = normalize(du + a * (vers / lv));
        if (u.tn3.w > 0.0f) {                                 // compagnon plus loin, sur le trajet (presque droit)
            float3 oc = x - u.tn3.xyz;
            float bq = dot(oc, du), cq = dot(oc, oc) - u.tn3.w * u.tn3.w, dq = bq * bq - cq;
            if (dq > 0.0f && -bq - sqrt(dq) > 0.0f) {
                float3 hit = x + (-bq - sqrt(dq)) * du;
                float mu = max(dot(normalize(hit - u.tn3.xyz), -du), 0.0f);
                L.emis += L.trans * u.tn4.xyz * (0.35f + 0.65f * mu);
                L.trans = 0.0f; L.capture = true;
            }
        }
    } else if (!L.capture) {
        L.capture = true;                                     // tourne encore autour : on le considère capturé
    }
    L.dir = du;
    float calme = style > 1.5f && style < 2.5f ? 1.0f : 0.0f;
    float3 ca = mix(float3(1.0f, 0.86f, 0.66f), float3(0.62f, 0.80f, 1.0f), calme);
    // anneau de photons : fin liseré au bord de l'ombre (paramètre d'impact critique 3√3/2, vu d'une distance D)
    float bc = 2.598076f * sqrt(max(1.0f - 1.0f / D, 0.0f));
    float q1 = (b - bc) / 0.035f, q2 = (b - bc) / 0.2f;
    L.emis += L.trans * ca * ((exp(-q1 * q1) + 0.3f * exp(-q2 * q2)) * (calme > 0.5f ? 1.3f : 0.7f) * max(u.tn1.w, 0.6f));
    if (L.capture && calme > 0.5f)                            // style calme : intérieur de l'ombre bleu profond
        L.emis += L.trans * float3(0.006f, 0.016f, 0.11f) * (0.3f + 0.7f * doux((b / bc - 0.4f) / 0.6f)) * u.tn1.w;
    return L;
}

// 0.8 : reflet d'objectif (point le plus chaud du disque d'un trou noir ; étoile visitée, plus fort si elle est
// bleue) : coeur, rayons en croix (et diagonales plus faibles), traînée horizontale, trois fantômes sur la droite qui
// passe par le centre de l'image. Le crépitement (néon usé) est calculé par Rendu dans l'intensité.
// Prototype : Outils/prototype_trou_noir.c (fonction reflet).
static float3 reflet_objectif(float2 p, float2 centre, constant UniformesFinal& u) {
    float I = u.fl0.z;
    if (I <= 0.0f) return float3(0.0f);
    float2 d = p - centre;
    float r = length(d), sz = u.fl0.w;
    float g = exp(-r * r / (2.0f * sz * sz)) + 0.25f * exp(-r / (2.5f * sz));
    float a = atan2(d.y, d.x) - u.fl1.w;
    float lg = max(u.fl2.w, 0.1f);
    float rayons = (powr(fabs(cos(2.0f * a)), 120.0f) + 0.35f * powr(fabs(sin(2.0f * a)), 160.0f)) * exp(-r / (9.0f * sz * lg));
    float trainee = exp(-fabs(d.y) / (0.06f * sz)) * exp(-fabs(d.x) / (14.0f * sz * lg)) * 0.6f;
    float3 x = u.fl1.xyz * (I * (g + u.fl2.x * rayons + u.fl2.y * trainee));
    float2 C = 0.5f * u.p0.zw;
    const float kk[3] = {0.45f, 0.8f, 1.35f}, rk[3] = {0.7f, 1.3f, 0.45f};
    const float3 tk[3] = {float3(0.5f, 1.0f, 0.6f), float3(1.0f, 0.6f, 0.9f), float3(0.6f, 0.8f, 1.0f)};
    for (int i = 0; i < 3; i++) {
        float2 gc = C + (C - centre) * kk[i];
        float dd = length(p - gc) / (rk[i] * sz * 2.0f);
        x += tk[i] * (I * u.fl2.z * doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd) * 0.05f);
    }
    return x;
}

// 0.9 : point le plus brillant du disque d'un trou noir, pour y centrer le reflet d'objectif. 64 × 64 rayons répartis
// sur le carré qui contient le cœur du disque (fl3 : centre et demi-côté, en pixels), chacun décalé au hasard dans sa
// case à chaque image ; seule compte la lumière du disque (ni le compagnon, ni l'anneau de photons). Barycentre
// pondéré par l'éclat puissance 8 : il se pose sur le point le plus chaud (côté du gaz qui vient vers nous) et bouge
// avec lui. 64 groupes de 8 × 8 ; le second noyau additionne les 64 parts et lisse un peu d'une image à l'autre.
kernel void point_chaud(uint2 g [[thread_position_in_grid]], uint li [[thread_index_in_threadgroup]],
                        uint2 gg [[threadgroup_position_in_grid]],
                        constant UniformesFinal& u [[buffer(0)]], device float4* parts [[buffer(1)]]) {
    threadgroup float4 t[64];
    uint n = uint(u.p0.x);
    float2 j = float2(alea(g, n), alea(g + 7919u, n));
    float2 p = u.fl3.yz + ((float2(g) + j) / 64.0f * 2.0f - 1.0f) * u.fl3.w;
    float2 cc = p - 0.5f * u.p0.zw;
    float3 dc = normalize(float3(cc.x / u.p1.y, -cc.y / u.p1.y, 1.0f));
    Lentille L = lentille(dc, u.avant.w, u);
    float l = max(dot(L.disque, float3(0.2126f, 0.7152f, 0.0722f)), 0.0f);
    float w = l * l; w *= w; w *= w;                          // éclat puissance 8
    t[li] = float4(w * p.x, w * p.y, w, l);
    threadgroup_barrier(mem_flags::mem_threadgroup);
    for (uint k = 32u; k > 0u; k >>= 1) {
        if (li < k) { float4 a = t[li], b = t[li + k]; t[li] = float4(a.xyz + b.xyz, max(a.w, b.w)); }
        threadgroup_barrier(mem_flags::mem_threadgroup);
    }
    if (li == 0u) parts[gg.y * 8u + gg.x] = t[0];
}

kernel void point_chaud_total(constant UniformesFinal& u [[buffer(0)]], device float4* parts [[buffer(1)]]) {
    float4 t = float4(0.0f);
    for (int i = 0; i < 64; i++) t = float4(t.xyz + parts[i].xyz, max(t.w, parts[i].w));
    float4 avant = parts[64];                                  // image précédente : centre, valide, éclat maximal
    if (t.z > 1e-30f) {
        float2 c = t.xy / t.z;
        bool neuf = avant.z < 0.5f || u.fl3.x > 1.5f || distance(avant.xy, c) > u.fl3.w;
        parts[64] = float4(neuf ? c : mix(avant.xy, c, 0.45f), 1.0f, t.w);
    } else {
        parts[64] = float4(u.fl0.xy, 0.0f, 0.0f);
    }
}

fragment float4 fsFinal(Ecran s [[stage_in]],
                        texture2d<float> hdr [[texture(0)]],
                        texture2d<float> txt [[texture(1)]],
                        texture2d<float> neb [[texture(2)]],
                        texture2d<float> vl [[texture(3)]],
                        texture2d<float> ha [[texture(4)]],
                        texture2d<float> cg [[texture(5)]],
                        constant UniformesFinal& u [[buffer(0)]],
                        const device uint* acc [[buffer(1)]],
                        const device float4* chaud [[buffer(2)]]) {
    constexpr sampler bil(filter::linear, address::clamp_to_edge);
    uint2 px = uint2(s.position.xy);
    float2 cc = s.position.xy - 0.5f * u.p0.zw;
    float3 dc = normalize(float3(cc.x / u.p1.y, -cc.y / u.p1.y, 1.0f));      // direction du pixel (repère caméra)
    float3 x;
    if (u.tn0.w > 0.5f) {                                     // un trou noir près d'ici : la lumière est déviée
        Lentille L = lentille(dc, u.avant.w, u);
        x = L.emis;
        if (!L.capture) x += L.trans * fond(L.dir, hdr, neb, acc, vl, ha, cg, u);
    } else {                                                  // étoiles (taches et faibles) + nébuleuses
        x = max(etoiles_ecran(s.position.xy, hdr, acc, u) + neb.sample(bil, s.position.xy / u.p0.zw).rgb, 0.0f);
        x = gamma_lum(x, u.p1.x);
        // Voie lactée : son propre gamma, puis simple addition de lumière (même effet que le mode « Superposition »)
        if (u.p1.z > 0.0f) {
            float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
            x += gamma_lum(max(ciel(vl, ha, cg, d, u), 0.0f), u.haut.w);
        }
    }
    float2 cf = (u.fl3.x > 0.5f && chaud[64].z > 0.5f) ? chaud[64].xy : u.fl0.xy;   // point chaud mesuré (0.9)
    x += reflet_objectif(s.position.xy, cf, u);
    float3 c = 1.0f - exp(-x);                                // courbe « film » : linéaire en bas, sature en douceur

    float2 q = s.position.xy - u.texte.xy;                     // texte : composé en lumière linéaire aussi
    if (u.p0.y > 0.0f && q.x >= 0.0f && q.y >= 0.0f && q.x < u.texte.z && q.y < u.texte.w) {
        int2 t = int2(q);
        int2 m = int2(u.texte.zw) - 1;
        float ombre = 0.0f;
        for (int j = -2; j <= 2; j++)
            for (int i = -2; i <= 2; i++)
                ombre = max(ombre, txt.read(uint2(clamp(t + int2(i, j), int2(0), m))).r);
        c *= 1.0f - 0.6f * ombre * u.p0.y;                     // halo sombre : lisible sur une étoile brillante
        c = mix(c, float3(0.9f), txt.read(uint2(t)).r * u.p0.y);
    }
    float3 e = float3(vers_srgb(c.r), vers_srgb(c.g), vers_srgb(c.b));
    uint n = uint(u.p0.x);
    e += (alea(px, n) - alea(px + 7919u, n)) / 255.0f;         // tramage triangulaire ±1 niveau : pas de marches
    return float4(e, 1.0f);
}
