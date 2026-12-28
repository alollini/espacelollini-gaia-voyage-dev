// GaiaVoyage 0.16 — shaders Metal.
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
    float4 p13;  // r23 : x = halos : seulement les étoiles plus bleues que cet indice B-V ; w = ou plus lumineuses
                 // que cette magnitude absolue (règles du jeu de données) ;
                 // y = force de la saturation des halos (réglage, 1 = normale, 0 = couleurs d'avant) ;
                 // z = saturation des halos de l'étoile visée (0 à 1 ; 0.15 : avec Roman, selon la distance) ; w = -
    float4 p14;  // 0.15 : compagnon 1 (étoile principale 1) : comme p9 ; p15 : compagnon 2
    float4 p15;
    float4 p16;  // 0.15 : part du cœur effacée des compagnons 1 et 2 (comme p11.w), saturation de leurs halos (comme p13.z)
    uint4  n2;   // 0.15 : mots des compagnons 1 et 2 (comme n1.w)
    float4 p17;  // 0.16 : rayon du disque (px de calcul) des étoiles principales 0, 1, 2 (0 = pas de disque) ; w = -
    float4 p18;  // 0.16 : apparition de leur disque (transition T, 0 à 1) : leur tache s'efface d'autant DEVANT le disque
                 // r23 : w = halos : magnitude à l'écran sous laquelle une étoile les garde toujours
    float4 p19;  // r23 : ce que le catalogue du jeu de données a gardé de Gaia DR4 : magnitude vue du Soleil, rayon
                 // autour du Soleil (pc), magnitude absolue, rayon des bulles autour des destinations (pc)
    float4 b0, b1, b2, b3;   // r23 : centres des 4 bulles les plus proches de la caméra (w = 1 : présente)
};

struct Etoile  { packed_float3 p; uint k; };                                   // 16 octets (forme décodée)
struct Feuille { float4 c; uint4 se; };          // centre (pc), demi-côté ; début, nombre d'étoiles, drapeaux, -
struct Lueur   { float4 c; float4 l; };          // centre des étoiles (pc), dispersion (pc) ; lumière à 10 pc, couleur
struct Galaxie { packed_float3 n; packed_float3 a; packed_float3 b; float f; uint c; uint x; };   // 48 octets
struct Ecran   { float4 position [[position]]; };      // passes plein écran et carrés calculés à part

// Compteurs (5 × 4 entiers ; les dessins indirects lisent le format MTLDrawPrimitivesIndirectArguments) :
//  [0] étoiles du complément ; [4..7] étoiles brillantes ; [8..11] aigrettes (2 par étoile) ;
//  [12..15] reflets (6 fantômes par étoile) ; [16] étoiles faibles déposées (pour les mesures) ;
//  [17] r36 : recul du seuil des reflets (1e-5 magnitude), gardé d'une image à l'autre
constant uint MAX_AIGRETTES = 4096u;
// 0.14 (demande d'Alex) : croix A pour toute étoile à moins de 30 AL ; passage à Roman C de 0,5 AL à 500 UA (fini à
// 500 UA), en distance logarithmique ; Roman C tourne un peu avec la distance (vite de loin, lentement de près).
// Distances en parsecs. Mêmes calculs dans Rendu.swift (morphRoman, rotRoman) pour l'étoile visée vue de près.
// 0.15 (demande d'Alex) : croix dès 50 AL ; pour une géante (rayon R), tout se passe R / 18 fois plus loin
// (distance divisée par max(1, R / 18)) : Roman a le temps de s'installer avant sa transition vers le disque.
constant float PC_50AL = 15.3300f, PC_05AL = 0.15330f, PC_500UA = 0.0024241f;
constant uint MAX_REFLETS = 64u;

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

// r40 (Alex : « un gamma en bosse, il faudrait qu'ils soient en creux ») : le halo n'est plus une gaussienne (un disque au bord doux) mais
// une rampe en creux : nulle au bord (rayon R), elle monte lentement, puis de plus en plus vite vers l'étoile : (1 - r/R)^6 (son choix sur
// une planche en noir et blanc, 28 déc. : « puissance 6 » ; lumière : 2 pi R^2 / 56 pour un point, + 2 R L / 7 le long d'un trait), r étant la
// distance au trait que l'étoile parcourt pendant la pose. Sa lumière vaut 1 en tout. Ni exponentielle ni erf : moins de calcul.
static float halo_etoile(float2 y, float2 d, float R) {
    float L2 = dot(d, d), k = L2 > 1e-6f ? clamp(dot(y, d) / L2, 0.0f, 1.0f) : 0.0f;
    float x = max(1.0f - length(y - k * d) / R, 0.0f);
    x = x * x * x;
    return x * x / (M_PI_F * R * R / 28.0f + R * sqrt(L2) / 3.5f);
}

static float3 sature(float3 c, float s) {
    float l = dot(c, float3(0.2126f, 0.7152f, 0.0722f));
    return max(l + s * (c - l), 0.0f);
}

static float doux(float x) { x = clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
static float morph_roman(float d) { return doux(log10(PC_05AL / max(d, 1e-9f)) / 1.8010300f); }   // log10(0,5 AL / 500 UA)
static float rot_roman(float d) { return 0.22f * log10(1.0f + d * (206264.8f / 500.0f)); }          // radians

// Couleur d'une étoile (indice de la table : B-V de -0,4 à 2). 0.7 : les plus froides (B-V de 1,2 à 2 : naines
// rouges, géantes rouges comme Bételgeuse) reçoivent un renfort de saturation (u.p6.w) : rouge plus profond.
static float3 couleur_etoile(constant float4* lut, uint i, constant Uniformes& u) {
    float froide = doux((float(i) - 170.0f) / 85.0f);
    return sature(lut[i].xyz, u.p2.w * (1.0f + u.p6.w * froide));
}

// 0.13 (demande d'Alex) : chroma d'une étoile selon B-V : 0 pour les blanches (B-V 0,32 à 0,40, saturation vraiment
// nulle), 1 pour les bleues franches et pour les jaunes, orangées et rouges.
static float chroma_bv(float bv) { return max(doux((0.32f - bv) / 0.57f), doux((bv - 0.40f) / 0.30f)); }
// Teinte vive selon B-V (choix artistique, sur maquettes) : bleu profond, bleu, blanc pur, jaune doré, orangé,
// rouge orangé, rouge profond. Luminance 1.
static float3 teinte_vive(float bv, float force) {
    const float b[7] = {-0.30f, 0.00f, 0.36f, 0.65f, 1.00f, 1.40f, 1.90f};
    const float3 c[7] = {float3(0.05f, 0.17f, 1.0f), float3(0.18f, 0.40f, 1.0f), float3(1.0f), float3(1.0f, 0.64f, 0.16f),
                         float3(1.0f, 0.52f, 0.10f), float3(1.0f, 0.30f, 0.05f), float3(1.0f, 0.10f, 0.02f)};
    const float3 L = float3(0.2126f, 0.7152f, 0.0722f);
    float3 r = c[0];
    for (int k = 0; k < 6; k++)
        if (bv > b[k]) r = mix(c[k], c[k + 1], clamp((bv - b[k]) / (b[k + 1] - b[k]), 0.0f, 1.0f));
    r /= dot(r, L);
    r = sature(r, (1.0f + (bv < 0.36f ? 0.5f : 0.35f) * chroma_bv(bv)) * max(force, 1.0f));
    return r / max(dot(r, L), 1e-4f);
}
// Couleur d'un halo ou d'une aigrette : celle de l'étoile tant qu'elle est petite, puis, à mesure qu'elle grandit à
// l'écran (taille de 0 à 1), sa teinte vive. force : réglage saturation_halos (0 = comme avant).
static float3 couleur_halo(float3 c, uint i, float taille, float force) {
    float bv = -0.4f + float(i) * (2.4f / 255.0f);
    return mix(c, teinte_vive(bv, force), clamp(taille * force, 0.0f, 1.0f));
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

// 0.16 : rectangle orienté selon une aigrette (axe e) : demi-longueur ra, demi-largeur rc, plus le déplacement d
// pendant la pose. Avant : un carré de côté 2 ra (des millions de pixels pour rien quand une aigrette est longue).
static float4 coin_axe(uint vid, float2 q0, float2 d, float2 e, float ra, float rc, float W, float H) {
    float2 n = float2(-e.y, e.x);
    float2 m = q0 + 0.5f * d;
    float la = ra + 0.5f * fabs(dot(d, e)) + 1.0f, lc = rc + 0.5f * fabs(dot(d, n)) + 1.0f;
    float sx = (vid & 1u) ? la : -la, sy = (vid & 2u) ? lc : -lc;
    float2 c = m + e * sx + n * sy;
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
    bool visee;             // 0.13 : l'étoile visée (destination) ; 0.15 : ou l'un de ses compagnons
    float dist;             // 0.14 : distance à la caméra (pc)
    float taille;           // 0.15 : étoile principale : saturation de ses halos (p13.z, p16.z, p16.w)
    float Rd;               // 0.16 : étoile principale : rayon de son disque (px), pour agrandir halos et aigrettes
    float creux;            // 0.16 : part de sa tache effacée devant son disque (apparition du disque)
    float fondu;            // 0.16 : 1 - part de ses halos et aigrettes effacée (tout près, à la fin)
};

// r36 (Alex) : la poussière d'une nébuleuse éteint les étoiles qui sont derrière elle (part laissée ; q : pixels, d : pc ; voir Gaz.image) ;
// un voile léger ne les cache pas, un nuage sombre les cache presque toutes
static float passe(float2 q, float d, texture2d<float> neb, constant Uniformes& u) {
    constexpr sampler bil(filter::linear, address::clamp_to_edge);
    float f = clamp((d - u.haut.w) * u.avant.w, 0.0f, 1.0f);
    return f > 0.0f ? 1.0f - 0.92f * f * smoothstep(0.3f, 0.9f, neb.sample(bil, q / u.p0.xy, level(0.0f)).a) : 1.0f;
}

static Eval evaluer(Etoile e, constant Uniformes& u, texture2d<float> neb) {
    Eval r;
    r.visible = false; r.brillante = false; r.diffus = false;
    r.q0 = 0.0f; r.q1 = 0.0f; r.flux = 0.0f; r.mapp = 99.0f; r.var0 = 1.0f; r.va = 0.0f; r.vb = 0.0f;
    r.w = 0.0f; r.couleur = 0u; r.visee = false; r.dist = 1.0e9f; r.taille = 0.0f;
    r.Rd = 0.0f; r.creux = 0.0f; r.fondu = 1.0f;
    float3 p = float3(e.p);
    float3 v1 = p - u.pos.xyz, v0 = p - u.posAv.xyz;
    // 0.12 : étoile visée reconnue à son mot, qui porte une marque (2 bits faibles de la couleur à 1 : jamais pour
    // le catalogue ni le complément) ; sa position est relative à la caméra, à toute distance (avant : < 0,2 pc).
    // 0.15 : trois étoiles principales (l'étoile visée et ses compagnons), chacune son mot
    int place = -1;
    if (((e.k >> 16) & 3u) == 3u) {
        if (u.p9.w > 1.5f && e.k == u.n1.w) place = 0;
        else if (u.p14.w > 1.5f && e.k == u.n2.x) place = 1;
        else if (u.p15.w > 1.5f && e.k == u.n2.y) place = 2;
    }
    bool visee = place >= 0;
    if (visee) { v1 = p; v0 = p + u.p12.xyz; }                            // étoile visée (position relative)
    float3 c1 = float3(dot(v1, u.droite.xyz), dot(v1, u.haut.xyz), dot(v1, u.avant.xyz));
    float3 c0 = float3(dot(v0, u.droiteAv.xyz), dot(v0, u.hautAv.xyz), dot(v0, u.avantAv.xyz));
    if (c1.z < 1e-7f || c0.z < 1e-7f) return r;                           // derrière la caméra
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    r.q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    r.q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    float m = visee ? 1.0e6f : u.p3.z;    // marge : les halos débordent (0.16 : étoile principale : jamais coupée,
                                          // ses halos grandissent avec son disque)
    float2 mn = min(r.q0, r.q1), mx = max(r.q0, r.q1);
    if (mx.x < -m || mx.y < -m || mn.x > W + m || mn.y > H + m) return r;

    uint k = e.k;
    float M = float(k & 0xFFFFu) * 0.001f - 20.0f;                        // magnitude absolue
    r.diffus = (k >> 31) != 0u;
    float dist = max(length(v1), 1e-6f);
    r.dist = dist;
    float flux0 = exp2(-1.3287712f * M) * (100.0f / (dist * dist));      // 10^(-0,4 M) × (10 pc / d)²
    if (!visee) flux0 *= passe(r.q1, dist, neb, u);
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
    // r23 : halos selon les règles du jeu de données : étoile plus bleue que p13.x (B-V), ou plus lumineuse que
    // p13.w (magnitude absolue), ou plus brillante à l'écran que p18.w ; cœur inchangé ; l'étoile visée les garde
    if (!visee && !(float((k >> 16) & 0xFFu) * (2.4f / 255.0f) - 0.4f < u.p13.x || M < u.p13.w || r.mapp < u.p18.w)) {
        r.w.y = 0.0f; r.w.z = 0.0f;
    }
    if (visee) {                                  // le disque apparaît : coeur effacé d'abord, halos plus tard
        float coeur = place == 0 ? u.p11.w : (place == 1 ? u.p16.x : u.p16.y);
        float halos = (place == 0 ? u.p9.w : (place == 1 ? u.p14.w : u.p15.w)) - 2.0f;
        // 0.16 : les halos ne sont plus effacés ici (vsEtoile les agrandit d'abord selon leur éclat entier, puis
        // applique le fondu) ; le cœur, oui (le processeur l'efface maintenant plus tôt, en magnitudes)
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
    // assez lumineuse pour la tache complète ? Sinon : simple point (invisible seul, mais il compte en lueur)
    r.brillante = r.w.x / (2.0f * M_PI_F * r.var0) > u.p3.w * u.p1.x || D > u.p11.z    // D > 1 px (à 1080 lignes)
                  || visee;                                               // (étoile visée : toujours en tache)
    return r;
}

// ------------------------------------------------------------------ calculs (compute)
kernel void raz(device uint* a [[buffer(0)]], constant Uniformes& u [[buffer(1)]]) {
    a[0] = 0u; a[1] = 0u; a[2] = 0u; a[3] = 0u;          // étoiles du complément
    a[4] = 4u; a[5] = 0u; a[6] = 0u; a[7] = 0u;          // brillantes : 4 sommets, n instances
    a[8] = 4u; a[9] = 24u; a[10] = 0u; a[11] = 0u;       // aigrettes (0.20 : 3 places gardées, 8 droites chacune)
    a[12] = 4u; a[13] = 0u; a[14] = 0u; a[15] = 0u;      // reflets
    a[16] = 0u; a[18] = 0u; a[19] = 0u;                  // étoiles faibles déposées (a[17] : le recul des reflets reste)
}

kernel void borner(device uint* a [[buffer(0)]], constant Uniformes& u [[buffer(1)]]) {
    a[5] = min(a[5], u.n0.y);                            // la liste des taches a une taille fixe
    // r36 (Alex : les reflets clignotaient dans le Double amas de Persée) : 16 étoiles au plus en avaient, prises au hasard à chaque
    // image. Maintenant les 6 à 9 plus brillantes : leur seuil recule ou revient en douceur selon leur nombre (n2.w : microsecondes)
    float n = float(a[13] / 6u), v = n > 9.0f ? 2.5f * log2(n / 9.0f) : (n < 6.0f ? -0.8f : 0.0f);
    a[17] = uint(clamp(float(a[17]) + v * 0.1f * float(u.n2.w), 0.0f, 3.0e6f));
    a[13] = min(a[13], 6u * MAX_REFLETS);
}

// Complément procédural : les étoiles que le catalogue du jeu de données n'a pas (surtout des naines rouges ; r23 :
// de toutes les couleurs, Mv -5 à 17, là où le jeu a été réduit : MINIMAL, TEST), dans une sphère autour de la caméra. Chaque cellule de l'espace a toujours les mêmes étoiles (graine = ses coordonnées) : rien ne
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
        } else {                                     // tirée dans la fonction de luminosité
            // r23 : table de M -5 à 17,5, quantiles au cube (étoiles lumineuses bien résolues) ; t.w : part de
            // géantes rouges à cette magnitude (mesurée dans le catalogue : Outils/mesurer_luminosite.py)
            float x = powr(max(a[3], 1.0e-9f), 0.3333333f) * 63.0f;
            int i = min(int(x), 62);
            float4 t = mix(fdl[i], fdl[i + 1], x - float(i));
            M = t.x; bv = t.y + 0.08f * (a[5] - 0.5f); lr = t.z;
            if (a[6] < t.w) { bv = clamp(1.05f - 0.09f * M, 0.85f, 1.4f) + 0.3f * (a[5] - 0.5f); lr = 0.593f - 0.6644f * (M - 4.83f); }
        }
        // Le catalogue réel (Gaia DR4 14M) contient-il déjà cette étoile ? Il garde les étoiles dont l'erreur de
        // parallaxe est sous 20 % (G < 13,1) ou sous 1 % (plus faibles). Erreur estimée : 0,01 mas jusqu'à G = 13,
        // puis × 40 à G = 20 (ordre de grandeur publié pour DR4).
        float dsol = max(length(p), 1.0f);
        float Gsol = M + 5.0f * log10(dsol * 0.1f) + u.p8.x * dsol;
        float sig = 0.01f * powr(40.0f, max(Gsol - 13.0f, 0.0f) / 7.0f);
        float prec = Gsol < u.p7.w ? u.p8.w : u.p8.z;
        if (Gsol < 20.7f && dsol < 1000.0f * prec / sig) {
            // r23 : Gaia DR4 a cette étoile ; le jeu de données l'a-t-il gardée ? (règles de reduire_ciel.py :
            // brillante vue du Soleil, proche du Soleil, très lumineuse, ou dans la bulle d'une destination)
            // Sinon on la recrée ici : le complément comble ce que le jeu a retiré.
            if (M + 5.0f * log10(dsol * 0.1f) <= u.p19.x || dsol <= u.p19.y || M <= u.p19.z) continue;
            float rb = u.p19.w;
            if ((u.b0.w > 0.5f && length(p - u.b0.xyz) <= rb) || (u.b1.w > 0.5f && length(p - u.b1.xyz) <= rb)
                || (u.b2.w > 0.5f && length(p - u.b2.xyz) <= rb) || (u.b3.w > 0.5f && length(p - u.b3.xyz) <= rb)) continue;
        }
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
        e.k = qm | ((qc & 0xFEu) << 16) | (qr << 24);           // 0.12 : couleur paire (marque de l'étoile visée : 3)
        comp[idx] = e;
    }
}

// Étoile du catalogue (0.12 : 8 octets = 2 entiers de 32 bits lo = s.x, hi = s.y) -> forme décodée :
//   position = centre de la feuille + 3 × 17 bits (x : lo 0-16 ; y : lo 17-31 et hi 0-1 ; z : hi 2-18) ;
//   magnitude absolue (-14 à +17,9, pas de 1/16) : la magnitude entière vient du rang de l'étoile dans sa feuille
//   (étoiles rangées de la plus brillante à la plus faible ; la table de comptage T de la feuille donne le nombre
//   d'étoiles plus brillantes que -10, -9, …, +21), les 16es dans hi 19-22 ;
//   couleur sur 6 bits (hi 23-28) ; diffus : hi 29 ; rayon lu dans une table.
static Etoile decoder(uint2 s, uint rang, Feuille f, const device ushort* T, const device uchar* rayons) {
    uint x = s.x & 0x1FFFFu, y = (s.x >> 17) | ((s.y & 3u) << 15), z = (s.y >> 2) & 0x1FFFFu;
    float3 q = float3(float(x), float(y), float(z)) * (1.0f / 65535.5f) - 1.0f;
    float3 p = f.c.xyz + q * f.c.w;
    uint lo = 0u, hi = 31u;                                   // plus petit j tel que T[j] > rang (T[31] = toutes)
    while (lo < hi) {
        uint m = (lo + hi) >> 1;
        if (uint(T[m]) > rang) hi = m; else lo = m + 1u;
    }
    uint fr = (s.y >> 19) & 15u;
    uint m9 = lo >= 1u ? 16u * (3u + lo) + fr : (fr << 2) + 2u;
    uint c6 = (s.y >> 23) & 63u;
    uint qm = uint((6.0f + 0.0625f * float(m9)) * 1000.0f + 0.5f);          // codage d'avant : (M + 20) × 1000
    Etoile e;
    e.p = packed_float3(p.x, p.y, p.z);
    e.k = qm | ((c6 * 4u + 2u) << 16) | (uint(rayons[(min(m9, 511u) << 6) | c6]) << 24) | (((s.y >> 29) & 1u) << 31);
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
                  const device uint2* cat [[buffer(0)]],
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
                  const device ushort* tables [[buffer(12)]],
                  texture2d<float> neb [[texture(0)]]) {
    Etoile e;                                                // par défaut : sur la caméra, donc écartée aussitôt
    e.p = packed_float3(u.pos.x, u.pos.y, u.pos.z); e.k = 0u;
    bool existe = false;
    // 0.20 : les 3 étoiles principales ont leurs places dans la liste des aigrettes (0, 1, 2 : jamais perdues quand
    // la liste est pleine) ; vides d'abord (une étoile posée sur la caméra n'est jamais dessinée)
    uint p0 = u.n0.x + u.n0.z;
    bool principale = i >= p0 && i < p0 + 3u;
    if (principale) aigrettes[i - p0] = e;
    float seuilR = u.p6.y + 1.2f - 1e-5f * float(atomic_load_explicit(&args[17], memory_order_relaxed));   // r36 : seuil des reflets,
    if (i == 0u) { Etoile s; s.p = packed_float3(seuilR, 0.0f, 0.0f); s.k = 0u; reflets[MAX_REFLETS] = s; }  // laissé à vsReflet
    if (i < u.n0.x && u.n1.x > 0u) {
        uint lo = 0u, hi = u.n1.x - 1u;                      // plage qui contient i (recherche dichotomique)
        while (lo < hi) {
            uint m = (lo + hi + 1u) >> 1;
            if (sel[m].y <= i) lo = m; else hi = m - 1u;
        }
        Feuille f = feuilles[sel[lo].x];
        uint rang = i - sel[lo].y;                           // rang dans la feuille (lue depuis la plus brillante)
        e = decoder(cat[f.se.x + rang], rang, f, tables + 32u * sel[lo].x, rayons);
        existe = true;
    } else if (i >= u.n0.x && i < u.n0.x + u.n0.z) {
        uint j = i - u.n0.x;
        if (j < min(atomic_load_explicit(&args[0], memory_order_relaxed), u.n0.z)) { e = comp[j]; existe = true; }
    } else if (i >= u.n0.x + u.n0.z && i < u.n0.x + u.n0.z + 3u) {   // étoiles principales, à leur position exacte
        uint j = i - u.n0.x - u.n0.z;                                 // (0.7 ; 0.15 : et les compagnons)
        float4 q = j == 0u ? u.p9 : (j == 1u ? u.p14 : u.p15);
        if (q.w > 1.5f) {                                             // (position relative : voir evaluer)
            e.p = packed_float3(q.x, q.y, q.z); e.k = j == 0u ? u.n1.w : (j == 1u ? u.n2.x : u.n2.y); existe = true;
        }
    }
    // doublon de l'étoile visée (le catalogue la place à quelques centièmes de parsec près), ou abords d'un trou
    // noir : masqués
    if (existe && u.p10.w > 0.0f && i < u.n0.x + u.n0.z) {
        float3 dp = float3(e.p) - u.p10.xyz;
        float M = float(e.k & 0xFFFFu) * 0.001f - 20.0f;
        if (dot(dp, dp) < u.p10.w * u.p10.w && fabs(M - u.p11.x) < u.p11.y) existe = false;
    }
    Eval v = evaluer(e, u, neb);                                  // (tous les fils jusqu'ici : groupes SIMD complets)
    v.visible = v.visible && existe;
    bool faible = v.visible && !v.brillante, forte = v.visible && v.brillante;
#if SANS_SIMD
    // 0.12 : processeurs graphiques sans fonctions de groupe SIMD (Intel HD 4000 de 2012…) : un compte par étoile
    uint pb = 0u, bb = 0u;
    if (faible) atomic_fetch_add_explicit(&args[16], 1u, memory_order_relaxed);
    if (forte) bb = atomic_fetch_add_explicit(&args[5], 1u, memory_order_relaxed);
#else
    uint nf = faible ? 1u : 0u, nb = forte ? 1u : 0u;
    uint pb = simd_prefix_exclusive_sum(nb);
    uint tf = simd_sum(nf), tb = simd_sum(nb);
    uint bb = 0u;
    if (simd_is_first()) {
        if (tf > 0u) atomic_fetch_add_explicit(&args[16], tf, memory_order_relaxed);
        if (tb > 0u) bb = atomic_fetch_add_explicit(&args[5], tb, memory_order_relaxed);
    }
    bb = simd_broadcast_first(bb);
#endif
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
    if ((v.mapp < u.p5.z || v.dist < PC_50AL) && u.p5.x > 0.0f) {     // 0.14 : aussi toute étoile proche (0.15 : 50 AL)
        if (principale) aigrettes[i - p0] = e;                        // 0.20 : sa place réservée
        else {
            uint a = atomic_fetch_add_explicit(&args[9], 8u, memory_order_relaxed) / 8u;   // 0.13 : 8 droites par étoile
            if (a < MAX_AIGRETTES) aigrettes[a] = e;
        }
    }
    if (v.mapp < min(u.p6.y, seuilR) && u.p6.x > 0.0f) {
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
    float3 couleurHalo [[flat]];   // 0.13 : couleur des halos (saturée selon le type et la taille à l'écran)
    float2 creux [[flat]];         // 0.16 : étoile principale : rayon de son disque (px) ; part effacée devant lui
};

static Tache vide() {
    Tache t;
    t.position = float4(2.0f, 2.0f, 0.0f, 1.0f);              // hors du cadre : le triangle est éliminé
    t.p0 = 0.0f; t.d = 0.0f; t.a = 0.0f; t.v = 0.0f; t.w = 0.0f; t.couleur = 0.0f; t.couleurHalo = 0.0f;
    t.creux = 0.0f;
    return t;
}

vertex Tache vsEtoile(uint vid [[vertex_id]], uint iid [[instance_id]],
                      constant Uniformes& u [[buffer(1)]],
                      constant float4* lut [[buffer(2)]],
                      const device Etoile* liste [[buffer(3)]], texture2d<float> neb [[texture(0)]]) {
    if (iid >= u.n0.y) return vide();
    Eval v = evaluer(liste[iid], u, neb);
    if (!v.visible) return vide();
    float s = u.p1.x * 0.2f;                                   // on dessine jusqu'au 1/5 du seuil visible
    float r = 3.0f * sqrt(v.var0);
    float va = v.var0 + v.va, vb = v.var0 + v.vb;
    float3 w = v.w;
    float pa = w.y / (2.0f * M_PI_F * va), pb = w.z / (2.0f * M_PI_F * vb);
    // 0.16 (demande d'Alex) : étoile principale vue de près : son halo sursaturé grandit avec son disque, au lieu
    // d'être avalé par lui. Chaque halo est agrandi (rayon × s, éclat au pic inchangé) : la partie vive du premier
    // (là où il vaut 0,35) reste juste au bord du disque (1,05 rayon) ; le second, pâle, va jusqu'à 3,5 rayons.
    // Agrandissement selon l'éclat entier (avant le fondu de la fin) : le halo pâlit sur place, sans s'étendre.
    if (v.visee) {
        if (v.Rd > 0.0f) {
            float sa = sqrt(va) * (pa > 0.5f ? sqrt(2.0f * log(pa / 0.35f)) : 0.845f);
            float s4 = 4.0f * u.p1.x;
            float sb = sqrt(vb) * (pb > 2.0f * s4 ? sqrt(2.0f * log(pb / s4)) : 1.18f);
            float k1 = 1.0f + (1.05f * v.Rd / sa) * (1.05f * v.Rd / sa), k2 = 1.0f + (3.5f * v.Rd / sb) * (3.5f * v.Rd / sb);
            va *= k1; vb *= k2;                                // variances × s²
            w.y *= k1; w.z *= k2;                              // lumière × s² : même éclat au pic
        }
        w.y *= v.fondu; w.z *= v.fondu;                        // fondu de la fin (tout près)
        pa = w.y / (2.0f * M_PI_F * va); pb = w.z / (2.0f * M_PI_F * vb);
    }
    // sur une longue traînée, la lumière s'étale et le pic baisse d'autant : les halos devenus invisibles ne sont
    // pas dessinés, et la tache est moins large (beaucoup moins de pixels à calculer en voyage)
    float L = length(v.q1 - v.q0);
    pa *= min(1.0f, sqrt(2.0f * M_PI_F * va) / max(L, 1e-3f));
    pb *= min(1.0f, sqrt(2.0f * M_PI_F * vb) / max(L, 1e-3f));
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
    t.couleur = couleur_etoile(lut, v.couleur, u);
    // 0.13 : halos de plus en plus francs quand l'étoile grandit à l'écran (étoile visée : sa taille réelle ;
    // les autres : selon les magnitudes au-delà du seuil des aigrettes, 4 à 10)
    float taille = v.visee ? v.taille : doux((u.p5.z - v.mapp - 4.0f) / 6.0f);
    t.couleurHalo = couleur_halo(t.couleur, v.couleur, taille, u.p13.y);
    return t;
}

// Aigrettes de diffraction, discrètes, pour les étoiles très brillantes. 0.13 (demande d'Alex) : de loin, la croix A
// (deux gaussiennes très allongées, à l'angle du réglage, 45°) ; puis Roman C : six droites, trois axes à 60° et deux
// droites à ±12,5° de chacun (la signature du télescope Roman). 8 instances par étoile : 0-1 la croix, 2-7 Roman.
// Couleur : celle des halos (couleur_halo).
// 0.14 (demande d'Alex) : toute étoile à moins de 30 AL a sa croix A, petite d'abord (elle dépasse juste le halo),
// qui grandit en approchant (sa longueur visible suit le halo : 1,15 fois à 30 AL, 2,25 fois à 0,5 AL) ; de 0,5 AL à
// 500 UA elle se change en Roman C, en fondu (distance logarithmique), et Roman C tourne un peu (rot_roman). Les
// étoiles plus brillantes que aigrettes_magnitude gardent aussi leurs aigrettes selon l'éclat : la plus longue des
// deux est dessinée.
// 0.15 (demande d'Alex) : croix dès 50 AL (fondu de 50 à 44 AL : à 48 AL elle a déjà l'air de celle de 29 AL en
// 0.14), qui grandit jusqu'au début de Roman ; géantes : distances divisées par max(1, R / 18).
vertex Tache vsAigrette(uint vid [[vertex_id]], uint iid [[instance_id]],
                        constant Uniformes& u [[buffer(1)]],
                        constant float4* lut [[buffer(2)]],
                        const device Etoile* liste [[buffer(3)]], texture2d<float> neb [[texture(0)]]) {
    uint j = iid / 8u, k = iid % 8u;
    if (j >= MAX_AIGRETTES) return vide();
    Eval v = evaluer(liste[j], u, neb);
    if (!v.visible || v.diffus) return vide();
    if (v.visee && k >= 2u) return vide();                     // 0.20 : étoile principale : Roman dans la passe finale
    float exces = u.p5.z - v.mapp;                             // magnitudes au-delà du seuil d'apparition
    float forceM = doux(exces / 2.0f);                         // selon l'éclat (comme avant)
    float forceD = doux((PC_50AL - v.dist) / (0.12f * PC_50AL));  // 0.15 : à moins de 50 AL (fondu de 50 à 44 AL)
    if (forceM <= 0.0f && forceD <= 0.0f) return vide();
    float Rr = exp2(float((liste[j].k >> 24) & 0x7Fu) * 0.125f - 4.0f);   // rayon (rayons du Soleil)
    float dR = v.dist / max(1.0f, Rr * (1.0f / 18.0f));      // 0.15 : distance « ramenée » pour une géante
    // 0 croix A, 1 Roman C : sous 50 AL selon la distance seulement (fini à 500 UA) ; au-delà, selon l'éclat
    float m = mix(doux((exces - 6.0f) / 4.0f), morph_roman(dR), forceD);
    float part = k < 2u ? 1.0f - m : 0.55f * m;
    if (part <= 0.002f) return vide();
    float s1 = u.p1.x, s = s1 * 0.2f;                          // seuil visible ; on dessine jusqu'à son 1/5
    float vc = (k < 2u ? 0.36f : 0.22f) * u.p11.z * u.p11.z + v.var0;
    float lg = k < 2u ? 1.0f : 1.25f;                          // Roman : un peu plus long
    // selon l'éclat : plus l'étoile est brillante, plus c'est long
    float Ls = min(u.p5.y * (1.0f + 0.25f * exces), 150.0f * u.p11.z) * lg;
    float vl = Ls * Ls + v.var0;
    float w = v.flux * u.p5.x * forceM * part * (1.0f + 0.8f * doux((111.0f - float(v.couleur)) / 70.0f));   // bleues : plus
    float pic = w / (2.0f * M_PI_F * sqrt(vl * vc));
    float s4 = 4.0f * s1;                                      // bord vu : 4 fois le seuil (le seuil seul est noir)
    float xm = pic > s4 ? sqrt(2.0f * vl * log(pic / s4)) : 0.0f;           // longueur vue
    if (forceD > 0.0f) {                                       // de proximité : réglée sur le halo vu
        float va = v.var0 + v.va, vb = v.var0 + v.vb;
        float pa = v.w.y / (2.0f * M_PI_F * va), pb = v.w.z / (2.0f * M_PI_F * vb);
        float rh = 2.0f * sqrt(v.var0);
        if (pa > s4) rh = max(rh, sqrt(2.0f * va * log(pa / s4)));
        if (pb > s4) rh = max(rh, sqrt(2.0f * vb * log(pb / s4)));
        // 0 à 50 AL, 1 au début de Roman (0,5 AL, plus loin pour une géante)
        float g = doux(log10(PC_50AL / max(v.dist, 1e-9f)) / max(log10(PC_50AL / (PC_05AL * max(v.dist / dR, 1.0f))), 0.3f));
        // éclat de l'étoile : une étoile faible (naine rouge de magnitude 8) n'a qu'une petite croix contre son halo ;
        // une étoile bien vue (le Soleil à 30 AL : magnitude 4,6) a sa croix d'au moins 12 px, qui grandit
        float b = doux((7.5f - v.mapp) / 3.5f);
        float Q0 = 1.0f + (50.0f + 150.0f * g) * (0.25f + 0.75f * b);    // pic / seuil à pleine force : ligne fine
        // 0.16 (demande d'Alex) : étoile principale vue de près : ses aigrettes grandissent avec son disque
        // (1,5 rayon de plus ; cachées devant le globe, elles en sortent d'autant) et ne s'effacent qu'à la fin
        float xd = (max(rh * (1.4f + 1.2f * g), (12.0f + 50.0f * g) * b * u.p11.z) + 1.5f * v.Rd) * lg;
        float vld = xd * xd / (2.0f * log(Q0 / 4.0f));
        float picd = Q0 * s1 * forceD * part * v.fondu         // fondus (50 à 44 AL, croix -> Roman) : plus courte
                     * (1.0f + 1.5f * v.creux);                // et plus pâle, jamais plus longue ; 0.16 : plus vive
        float xdn = picd > s4 ? sqrt(2.0f * vld * log(picd / s4)) : 0.0f;  // quand le disque apparaît
        if (xdn > xm) { vl = vld; pic = picd; }
        // 0.16 (demande d'Alex) : étoile principale, à mesure que son disque apparaît : l'aigrette de proximité (plus
        // vive, qui grandit avec le disque) remplace en douceur celle selon l'éclat (longue et pâle, qui se perdait
        // dans le halo et les rayons divins)
        if (v.visee && v.creux > 0.0f) {
            vl = mix(vl, vld, v.creux);
            pic = exp(mix(log(max(pic, 1e-30f)), log(max(picd, 1e-30f)), v.creux));
        }
        w = pic * 2.0f * M_PI_F * sqrt(vl * vc);
    }
    if (pic <= s) return vide();
    float ang;
    if (k < 2u) ang = u.p5.w + float(k) * (0.5f * M_PI_F);
    else {
        uint q = k - 2u;
        const float axe[3] = {90.0f, 30.0f, 150.0f};
        ang = u.p5.w - 0.25f * M_PI_F + (axe[q / 2u] + ((q & 1u) ? 12.5f : -12.5f)) * (M_PI_F / 180.0f)
              + rot_roman(dR);
    }
    float2 e = float2(cos(ang), sin(ang)), n = float2(-e.y, e.x);
    float3 A = float3(e.x * e.x / vl + n.x * n.x / vc, e.x * e.y / vl + n.x * n.y / vc, e.y * e.y / vl + n.y * n.y / vc);
    float lp = log(pic / s);
    float r = min(sqrt(2.0f * vl * lp), v.visee ? 2.0f * max(u.p0.x, u.p0.y) : u.p3.z);
    Tache t;
    t.position = coin_axe(vid, v.q0, v.q1 - v.q0, e, r, sqrt(2.0f * vc * lp), u.p0.x, u.p0.y);
    t.p0 = v.q0; t.d = v.q1 - v.q0;
    t.a = A; t.v = 0.0f; t.w = float3(w, 0.0f, 0.0f);
    t.creux = float2(v.Rd, v.visee ? v.creux : 0.0f);
    float taille = v.visee ? v.taille : doux((exces - 4.0f) / 6.0f);
    t.couleur = couleur_halo(couleur_etoile(lut, v.couleur, u), v.couleur, taille, u.p13.y);
    t.couleurHalo = t.couleur;
    return t;
}

fragment float4 fsTache(Tache t [[stage_in]]) {
    float2 y = t.position.xy - t.p0;          // position.xy = centre du pixel (x+0,5 ; y+0,5)
    float e = t.w.x * noyau(y, t.d, t.a);
    float h = 0.0f;                                         // 0.13 : les halos ont leur couleur
    if (t.w.y > 0.0f) h += t.w.y * halo_etoile(y, t.d, t.v.x);
    if (t.w.z > 0.0f) h += t.w.z * halo_etoile(y, t.d, t.v.y);
    float3 x = t.couleur * e + t.couleurHalo * h;
    // 0.16 : étoile principale : rien de sa tache (cœur, halos, aigrettes) devant son disque, à mesure qu'il apparaît
    // (bord adouci sur 2 px) : le halo et les aigrettes partent du bord du globe, comme ceux de l'objectif
    if (t.creux.y > 0.0f) {
        float rr = length(y - t.d);                         // distance au centre de l'étoile (fin de la pose)
        x *= 1.0f - t.creux.y * (1.0f - doux((rr - t.creux.x + 1.0f) / 2.0f));
    }
    return float4(x, 0.0f);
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
                       const device Etoile* liste [[buffer(3)]], texture2d<float> neb [[texture(0)]]) {
    Reflet o;
    o.position = float4(2.0f, 2.0f, 0.0f, 1.0f); o.centre = 0.0f; o.rayon = 1.0f; o.e = 0.0f;
    uint j = iid / 6u, k = iid % 6u;
    if (j >= MAX_REFLETS) return o;
    Eval v = evaluer(liste[j], u, neb);
    if (!v.visible || v.diffus) return o;
    float2 C = float2(u.p0.x, u.p0.y) * 0.5f;
    float2 rel = (v.q1 - C) / C;                               // -1..1 dans l'image
    float dedans = doux((1.3f - max(fabs(rel.x), fabs(rel.y))) / 0.3f);   // s'éteint quand l'étoile sort du cadre
    float force = doux((u.p6.y - v.mapp) / 3.0f) * doux((liste[MAX_REFLETS].p.x - v.mapp) / 1.2f) * dedans;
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
                     const device Lueur* lu [[buffer(3)]], texture2d<float> neb [[texture(0)]]) {
    Lueur L = lu[iid];
    float3 v1 = L.c.xyz - u.pos.xyz, v0 = L.c.xyz - u.posAv.xyz;
    float3 c1 = float3(dot(v1, u.droite.xyz), dot(v1, u.haut.xyz), dot(v1, u.avant.xyz));
    float3 c0 = float3(dot(v0, u.droiteAv.xyz), dot(v0, u.hautAv.xyz), dot(v0, u.avantAv.xyz));
    if (c1.z < 1e-3f || c0.z < 1e-3f) return vide();
    float W = u.p0.x, H = u.p0.y, f = u.p0.z;
    float2 q1 = float2(W * 0.5f + f * c1.x / c1.z, H * 0.5f - f * c1.y / c1.z);
    float2 q0 = float2(W * 0.5f + f * c0.x / c0.z, H * 0.5f - f * c0.y / c0.z);
    float flux = min(L.l.x * (100.0f / max(dot(v1, v1), 1e-6f)) * u.p0.w, 3.0e4f) * passe(q1, length(v1), neb, u);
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
    t.couleurHalo = t.couleur;
    t.creux = 0.0f;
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
    float4 s;      // 0.13 : part de la teinte vive dans le halo (0 = comme avant ; 1 = au loin, toute) ; B-V ; force ;
                   // w = 0.16 : opacité du globe (0 = transparent, comme avant ; supergéantes rouges)
    float4 o1;     // 0.15 : une autre étoile du système : centre (même repère, en rayons de celle-ci) ; w = son rayon
    float4 o2;     //        (0 = aucune) : si elle passe devant, elle cache celle-ci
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
// 0.15 : surface et abords en deux fonctions, pour qu'un compagnon (d'un trou noir aussi) ait exactement la même.

// lumière de la surface (sans l'éclat d.col.w) au point de normale n (repère caméra) vu dans la direction v ;
// pix = taille d'un pixel sur l'étoile (en rayons de l'étoile)
static float3 surface_etoile(float3 n, float3 v, float pix, Disque d) {
    float t = d.p.y;
    int detail = int(d.m.y + 0.5f);
    float mu = clamp(-dot(n, v), 0.0f, 1.0f);
    float3 m = tourner_y(n, d.r.x);                   // l'étoile tourne lentement sur elle-même
    float k = d.p.x;
    float cel = cellules(m * k, t * 0.25f);           // centres chauds et vifs, bords sombres
    float gr = detail >= 1 ? fbm3(m * (k * 3.0f) + t * 0.04f, 3) : 0.5f;
    // 0.14 : motifs plus serrés (étoiles bleues) : sous 3 pixels par cellule, ils se fondent dans leur moyenne
    // (sinon ils scintillent en crénelage sur un petit disque)
    float net = 1.0f - doux((k * pix - 0.12f) / 0.25f), net3 = 1.0f - doux((3.0f * k * pix - 0.12f) / 0.25f);
    gr = mix(0.5f, gr, net3);
    float conv = mix(0.67f, clamp(1.15f - 1.1f * cel, 0.0f, 1.0f) * 0.75f + 0.45f * gr, net);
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
    return col;
}

// contour (1 = rond ; irrégulier pour une supergéante) dans la direction dirb (du centre vers le bord)
static float bord_etoile(float3 dirb, Disque d) {
    return 1.0f + d.p.w * (fbm3(dirb * 2.5f + d.p.y * 0.02f, 3) - 0.5f);
}

// lumière autour du disque, à la distance h du centre (en rayons) : atmosphère, halo de l'objectif (en pixels),
// couronne en rayons, protubérances, éjections de masse coronale. dirb : direction du centre vers le point le plus
// proche du rayon ; c : centre (repère caméra, pour orienter les éjections) ; pix : taille d'un pixel (en rayons) ;
// ech : pixels calculés / 1080. À multiplier par « dehors » (rien sur le disque lui-même).
static float3 abords_etoile(float h, float bord, float3 dirb, float3 c, float pix, float ech, Disque d) {
    float t = d.p.y;
    int detail = int(d.m.y + 0.5f);
    float ex = max(h - bord, 0.0f);
    float epx = ex / max(pix, 1e-6f) / ech;           // distance au bord en pixels (à 1080 lignes)
    // 0.13 (demande d'Alex) : halo blanc contre le disque, de plus en plus franc vers l'extérieur (bleu profond pour
    // Rigel) ; saturation selon le type d'étoile et sa taille à l'écran (d.s.x, calculée par le processeur)
    float3 ch = mix(mix(d.col.xyz, float3(1.0f), 0.35f), teinte_vive(d.s.y, d.s.z), d.s.x * (0.35f + 0.65f * doux(epx / 90.0f)));
    // atmosphère (en rayons) et halo de l'objectif (en pixels) : on garde le halo de près, un peu surexposé
    float3 L = ch * (d.col.w * (0.25f * exp(-ex / 0.05f) + d.m.z * (0.14f * exp(-epx / 28.0f) + 0.03f * exp(-epx / 140.0f))));
    if (detail >= 1 && d.r.w > 0.0f && ex < 4.5f) {
        float3 m3 = tourner_y(dirb, d.r.x);
        float ray = fbm3(m3 * 4.0f + float3(0.0f, t * 0.01f, 0.0f), 3);              // couronne en rayons
        L += ch * (d.col.w * d.r.w * (0.5f + ray) * exp(-ex / 0.35f) * exp(-epx / 400.0f) * 0.06f);
        if (detail >= 2 && ex < 0.6f) {                   // protubérances : filaments en crêtes, longitudes actives
            float act = doux((fbm3(m3 * 1.7f + float3(d.m.x * 5.0f, 0.0f, 0.0f), 2) - 0.50f) / 0.08f);
            if (act > 0.001f) {
                float cr = 1.0f - fabs(2.0f * fbm3(m3 * 6.0f + float3(0.0f, 0.0f, ex * 9.0f - t * 0.06f), 4) - 1.0f);
                float pr = powr(cr, 8.0f) * exp(-ex / 0.10f) * act;
                float3 cp = mix(d.col.xyz, float3(1.0f, 0.30f, 0.12f), 0.6f);        // rouge-rose (H-alpha)
                L += cp * (d.col.w * pr * 1.5f * d.r.w);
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
                L += cc * (d.col.w * (coq * tex + rem) * (1.0f - sv) * (1.0f - sv) * 0.55f * d.r.w);
            }
        }
    }
    return L;
}

// 0.15 : part de ce qui est vu à la profondeur prof (le long du rayon v, en rayons de l'étoile) qui n'est pas cachée
// par la sphère o (centre xyz, rayon w ; w = 0 : aucune) ; po = taille d'un pixel à sa distance (bord adouci)
// r40 (Alex) : le globe d'une étoile vue de près est très légèrement brûlé, comme par une caméra vidéo : un peu surexposé ; la lumière la
// plus forte est écrêtée, à plat et presque blanche ; à la lisière de la zone écrêtée, un fin liseré de fausse couleur, violet sur les
// étoiles bleues, rouge sur les jaunes, qui pétille un peu. Deux façons, entre lesquelles chaque étoile a son mélange, tiré au sort, qui
// dérive lentement (son choix du 28 déc. : « un juste équilibre, voire une randomisation » entre ses échantillons 2 et 3) :
// a = 0 : ce sont les grains les plus clairs qui brûlent ; a = 1 : une zone au centre du globe, et un liseré autour de lui.
// force : d.c.w (réglage globe_brule ; 0 : comme avant la r40). MÊME CALCUL dans PC/shaders/commun.inc et Sources/GaiaVoyage.metal.
static float3 frange_etoile(Disque d) {
    return mix(float3(1.0f, 0.08f, 0.03f), float3(0.55f, 0.14f, 1.0f), clamp((d.m.z - 1.0f) / 0.6f, 0.0f, 1.0f));
}
static float melange_brule(Disque d) {
    return clamp(0.15f + 0.7f * fract(sin(d.m.x * 91.7f + 3.1f) * 43758.5453f) + 0.12f * sin(d.p.y * 0.13f + d.m.x * 40.0f), 0.0f, 1.0f);
}
static float petille(float2 pos, float ech, Disque d) {              // des points de deux pixels (à 1080 lignes), 24 fois par seconde de l'horloge de l'étoile
    float p = alea(uint2(pos / (2.0f * max(ech, 0.25f))), uint(d.p.y * 24.0f));
    return 1.0f + 0.25f * (p > 0.84f ? (p - 0.84f) * 12.0f : -0.3f * p);
}
// L : la lumière de la surface ; limb : son assombrissement au bord, sans les grains (la zone écrêtée suit l'un et l'autre, selon a)
static float3 bruler(float3 L, float limb, float2 pos, float ech, Disque d) {
    float force = d.c.w, ref = max(d.col.x, max(d.col.y, d.col.z)) * d.col.w;
    if (force <= 0.0f || ref <= 0.0f) return L;
    float a = melange_brule(d), k = 1.0f + mix(0.16f, 0.14f, a) * force;
    float seuil = mix(1.14f, 1.02f, a), large = mix(0.16f, 0.22f, a);
    float3 s = L * k;
    float m = max(s.x, max(s.y, s.z)), i = mix(m / ref, 1.08f * k * limb, 0.65f * a);
    float e = doux((i - seuil + 0.5f * large) / large) * min(force, 1.0f);           // part écrêtée
    float haut = max((seuil + large) * ref, 3.2f);                                   // le blanc de l'écrêtage
    float3 x = mix(s, mix(s, float3(haut), mix(0.60f, 0.40f, a)), e);
    float lis = 4.0f * e * (1.0f - e);                                               // la lisière
    return mix(x, frange_etoile(d) * (m * petille(pos, ech, d)), mix(0.40f, 0.45f, a) * lis);
}
// le liseré autour du globe, à cheval sur son bord ; dp : pixels (à 1080 lignes) hors du bord
static float3 lisere_etoile(float dp, float2 pos, float ech, Disque d) {
    float f = 0.35f * melange_brule(d) * min(d.c.w, 1.0f);
    if (f <= 0.0f) return float3(0.0f);
    float q = dp - 0.6f;
    return frange_etoile(d) * (max(d.col.x, max(d.col.y, d.col.z)) * d.col.w * f * exp(-q * q / 4.5f) * petille(pos, ech, d));
}

static float non_cache(float3 v, float prof, float4 o, float po) {
    if (o.w <= 0.0f) return 1.0f;
    float bo = dot(v, o.xyz);
    if (bo <= 0.0f) return 1.0f;
    float ho = sqrt(max(dot(o.xyz, o.xyz) - bo * bo, 0.0f));
    if (ho > o.w + po) return 1.0f;
    float to = bo - sqrt(max(o.w * o.w - min(ho, o.w) * min(ho, o.w), 0.0f));
    if (to >= prof) return 1.0f;
    return clamp((ho - o.w) / max(po, 1e-6f) + 0.5f, 0.0f, 1.0f);
}

fragment float4 fsDisque(Ecran s [[stage_in]],
                         constant Uniformes& u [[buffer(1)]],
                         constant Disque& dc [[buffer(4)]]) {
    Disque d = dc;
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
    float bord = bord_etoile(dirb, d);                    // contour (irrégulier ou rond)
    float3 L = float3(0.0f);
    float prof = b;                                       // profondeur de ce qu'on voit ici (pour les éclipses)
    float couv = 0.0f;                                    // 0.16 : part du pixel couverte par le globe
    if (h < bord) {
        float tt = b - sqrt(max(bord * bord - h2, 0.0f));
        prof = tt;
        float3 n = normalize(v * tt - c);                 // normale à la surface
        couv = clamp((bord - h) / max(pix, 1e-5f), 0.0f, 1.0f);                      // bord adouci
        float mu = clamp(-dot(n, v), 0.0f, 1.0f);
        float limb = max(1.0f - d.p.z * (1.0f - mu) - 0.2f * (1.0f - mu) * (1.0f - mu), 0.05f);
        L = bruler(surface_etoile(n, v, pix, d) * d.col.w, limb, s.position.xy, u.p11.z, d) * couv;     // r40
    }
    // 0.12 : la lumière autour du disque s'éteint en douceur avant le bord du carré dessiné (avant : coupée net, un
    // carré plus clair se voyait autour d'une étoile encore petite)
    float fen = d.e.z >= max(W, H) ? 1.0f : 1.0f - smoothstep(0.55f * d.e.z, 0.97f * d.e.z, length(s.position.xy - d.e.xy));
    float dehors = clamp((h - bord) / max(pix, 1e-5f) + 1.0f, 0.0f, 1.0f) * fen;
    if (dehors > 0.0f) L += abords_etoile(h, bord, dirb, c, pix, u.p11.z, d) * dehors;
    if (d.c.w > 0.0f) L += lisere_etoile((h - bord) / max(pix, 1e-6f) / u.p11.z, s.position.xy, u.p11.z, d) * fen;      // r40
    // 0.15 : une autre étoile du système passe devant ? (éclipses : Algol, Spica)
    float k = non_cache(v, prof, d.o1, length(d.o1.xyz) / f) * non_cache(v, prof, d.o2, length(d.o2.xyz) / f);
    // 0.16 (demande d'Alex) : le globe cache ce qui est derrière lui (mélange « par-dessus » : couleur + (1 - a) ×
    // ce qui était là ; a dans le canal alpha, pour que la passe finale cache aussi les étoiles faibles, les
    // nébuleuses et la Voie lactée). Opacité selon le type (d.s.w) : les supergéantes rouges restent transparentes
    return float4(L * (d.e.w * k), d.s.w * couv * d.e.w * k);
}

// ------------------------------------------------------------------ galaxies lointaines (à l'infini)
vertex Tache vsGalaxie(uint vid [[vertex_id]], uint iid [[instance_id]],
                       const device Galaxie* ga [[buffer(0)]],
                       constant Uniformes& u [[buffer(1)]],
                       constant float4* lut [[buffer(2)]], texture2d<float> neb [[texture(0)]]) {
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
    float flux = min(g.f * u.p0.w * u.p2.z, 3.0e4f) * passe(q1, 1e9f, neb, u);
    if (flux < 2e-4f * u.p1.x) return vide();
    Tache t;
    t.position = coin(vid, q0, q1 - q0, min(3.5f * sqrt(max(s11, s22)), u.p3.z), W, H);
    t.p0 = q0; t.d = q1 - q0;
    t.a = float3(s22 / det, -s12 / det, s11 / det);
    t.v = 0.0f;
    t.w = float3(flux, 0.0f, 0.0f);
    t.couleur = sature(lut[g.c & 0xFFu].xyz, u.p2.w);
    t.couleurHalo = t.couleur;
    t.creux = 0.0f;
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
// r34 : le gaz : une tache = un rectangle couché le long de son fil (Gaz.swift) ; la texture garde la racine de la lumière
struct GazE { float4 position [[position]]; float3 uv; float4 couleur [[flat]]; };      // uv.z : flou, de 0 (de près) à 1 (de loin)
vertex GazE vsGaz(uint vid [[vertex_id]], uint iid [[instance_id]],
                  constant Uniformes& u [[buffer(1)]], const device float4* taches [[buffer(3)]]) {
    float4 p = taches[3u * iid], t = taches[3u * iid + 1u];
    float2 k = float2(float(vid & 1u), float(vid >> 1)), q = p.xy + (2.0f * k.x - 1.0f) * p.zw + (2.0f * k.y - 1.0f) * t.xy;
    uint a = uint(t.z);                                      // 16 textures de 256 × 256 (une matière par rangée), 4 sens
    if ((a & 16u) != 0u) k.x = 1.0f - k.x;
    if ((a & 32u) != 0u) k.y = 1.0f - k.y;
    GazE g;
    g.position = float4(q.x / u.p0.x * 2.0f - 1.0f, 1.0f - q.y / u.p0.y * 2.0f, 0.0f, 1.0f);
    g.uv = float3((float2(float(a & 3u), float((a >> 2) & 3u)) + 0.004f + k * 0.992f) * 0.25f, t.w);
    g.couleur = taches[3u * iid + 2u];
    return g;
}
fragment float4 fsGaz(GazE g [[stage_in]], texture2d<float> gaz [[texture(0)]]) {
    constexpr sampler s(filter::linear, mip_filter::linear, address::clamp_to_edge);
    float d = mix(gaz.sample(s, g.uv.xy).r, gaz.sample(s, g.uv.xy, level(4.0f)).r, g.uv.z);       // la racine de la lumière
    return float4(g.couleur.rgb * (d * d), g.couleur.a < 0.0f ? 1.0f - exp(g.couleur.a * d) : g.couleur.a * d);      // opacité négative : de la poussière, une épaisseur (r36)
}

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
    // décalage fixe par pixel : pas de scintillement (0.20 : tournage : un autre à chaque sous-image, moyennées)
    float j = alea(uint2(s.position.xy), 17u + uint(u.p17.w));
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
    float4 fl4;     // 0.13 : étoile visée : poids de la croix A, de Roman C, des rayons divins, de la couronne d'éclipse
    float4 fl5;     // couleur des aigrettes, des rayons et de la couronne (saturée) ; w = demi-largeur des aigrettes à la base (px)
    float4 fl6;     // couleur de la traînée anamorphique (bleue ou dorée) ; w = rayon du disque (px, 0 = pas de disque)
    float4 fl7;     // longueur des aigrettes (px) ; force de la traînée ; longueur de la croix (part de la longueur, 0.20) ;
                    // w = 1 : reflet 0.13 de l'étoile visée (0 : reflet d'avant, point chaud d'un trou noir)
    // 0.15 : reflets des compagnons (étoiles principales 1 et 2 ; même sens que fl0 à fl7 ; fm3, fn3 : -)
    float4 fm0, fm1, fm2, fm3, fm4, fm5, fm6, fm7;
    float4 fn0, fn1, fn2, fn3, fn4, fn5, fn6, fn7;
    // 0.15 : surface du compagnon d'un trou noir (struct Disque : cs0 -, cs1 couleur et éclat, cs2 cellules…, cs4
    // rotation…, cs5 graine…, cs6 saturation du halo, B-V, force, w = transition T vers l'étoile résolue) ;
    // cs3 : son point de loin : lumière du cœur, variance du cœur (px²), lumière et variance totale du premier
    // halo (0.16 : séparés ; le halo agrandi avec le disque)
    float4 cs0, cs1, cs2, cs3, cs4, cs5, cs6;
    float4 hors;    // 0.20 : tournage : décalage du pixel (px) pour la lentille d'un trou noir (lissage) ; zw : -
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
// 0.16 : w = part du pixel cachée par un globe d'étoile (canal alpha) : les étoiles faibles (déposées à part)
// sont cachées d'autant, et l'appelant cache de même les nébuleuses et la Voie lactée
static float4 etoiles_ecran(float2 pe, texture2d<float> hdr, const device uint* acc, constant UniformesFinal& u) {
    float2 k = u.ha.zw / u.p0.zw;                             // pixels de calcul par pixel d'écran
    int2 m = int2(u.ha.zw) - 1;
    float2 a = (pe - 0.5f) * k, b = (pe + 0.5f) * k;          // surface du pixel d'écran, en pixels de calcul
    int2 i0 = int2(floor(a)), i1 = min(int2(ceil(b)) - 1, i0 + 3);
    float4 x = float4(0.0f);
    for (int j = i0.y; j <= i1.y; j++) {
        float wy = min(b.y, float(j + 1)) - max(a.y, float(j));
        if (wy <= 0.0f) continue;
        for (int i = i0.x; i <= i1.x; i++) {
            float w = (min(b.x, float(i + 1)) - max(a.x, float(i))) * wy;
            if (w <= 0.0f) continue;
            uint2 p = uint2(clamp(int2(i, j), int2(0), m));
            uint q = (p.y * uint(u.ha.z) + p.x) * 3u;
            float3 f = float3(float(acc[q]), float(acc[q + 1u]), float(acc[q + 2u])) * (1.0f / ECHELLE_ACC);
            float4 h = hdr.read(p);
            float a = clamp(h.a, 0.0f, 1.0f);
            x += w * float4(h.rgb + f * (1.0f - a), a);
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
    float cache = 1.0f;                                       // 0.16 : 0 derrière un globe d'étoile opaque
    float voile = 1.0f;                                       // r34 : le gaz et sa poussière voilent la Voie lactée
    if (dc.z > 1e-4f) {
        float2 q = float2(0.5f * W + f * dc.x / dc.z, 0.5f * H - f * dc.y / dc.z);
        if (q.x >= 0.0f && q.y >= 0.0f && q.x < W && q.y < H) {
            float2 t = q / float2(W, H);
            float4 e = etoiles_ecran(q, hdr, acc, u);
            cache = 1.0f - clamp(e.w, 0.0f, 1.0f);
            float4 g = neb.sample(bil, t);
            x = gamma_lum(max(e.xyz + g.rgb * cache, 0.0f), u.p1.x);
            voile = 1.0f - g.a;
        }
    }
    if (u.p1.z > 0.0f) {
        float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
        x += gamma_lum(max(ciel(vl, ha, cg, d, u), 0.0f), u.haut.w) * (cache * voile);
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
// 0.15 (demande d'Alex) : le compagnon est une étoile principale : même surface animée que les étoiles visitées,
// atmosphère, halo, couronne, protubérances, éjections de masse coronale (au plus près du trajet du rayon, donc
// déviés eux aussi) ; de loin, un point (tache : cœur et premier halo) qui cède la place à l'étoile résolue.
struct Lentille { float3 dir; float3 emis; float trans; bool capture; float3 disque; };   // disque : sa seule lumière (0.9)

static Disque disque_compagnon(constant UniformesFinal& u) {
    Disque d;
    d.c = u.cs0; d.col = u.cs1; d.p = u.cs2; d.e = u.cs3; d.r = u.cs4; d.m = u.cs5; d.s = u.cs6;
    d.o1 = float4(0.0f); d.o2 = float4(0.0f);
    return d;
}
// surface du compagnon touchée en hit (r_s, par rapport au trou), rayon de direction dn ; Pc = position du trou
// vue de la caméra (r_s) : sert à la taille d'un pixel
static float3 compagnon_surface(float3 hit, float3 dn, constant UniformesFinal& u) {
    Disque d = disque_compagnon(u);
    float3 C = u.tn3.xyz;
    float pix = length(u.tn0.xyz + C) / (u.p1.y * u.tn3.w);           // taille d'un pixel, en rayons du compagnon
    return surface_etoile(normalize(hit - C), dn, pix, d) * (d.col.w * u.cs6.w);
}
// lumière autour du compagnon pour un rayon passé à hm (r_s, vecteur du centre du compagnon vers le point le plus
// proche du trajet) : abords de l'étoile (× T) et point de loin (× (1 - T)).
// 0.16 : touche = le rayon a touché le globe (hm = point touché, dir = sens du rayon) : pas d'abords sur le globe
// (en 0.15, l'atmosphère et le halo s'y ajoutaient partout : un voile qui affadissait la surface) ; le point de
// loin y est effacé à mesure que le globe apparaît, comme la tache d'une étoile visitée. Le point : cœur (cs3.x) et
// premier halo (cs3.z), séparés : le cœur s'efface tôt, le halo (sursaturé, agrandi avec le disque) tard.
static float3 compagnon_abords(float3 hm, bool touche, float3 dir, constant UniformesFinal& u) {
    Disque d = disque_compagnon(u);
    float3 C = u.tn3.xyz;
    float rc = u.tn3.w;
    float3 cc = (u.tn0.xyz + C) / rc;                                 // centre vu de la caméra, en rayons
    float pix = length(cc) / u.p1.y;
    float h = length(hm) / rc;
    float3 L = float3(0.0f);
    float ech = u.p0.w / 1080.0f;
    // abords : seulement assez près (au-delà de 4,5 rayons et de 1 500 px, leur lumière est négligeable)
    if (!touche && u.cs6.w > 0.001f && (h < 5.6f || (h - 1.1f) / max(pix, 1e-9f) / ech < 1500.0f)) {
        float3 dirb = hm / max(length(hm), 1e-9f);
        float bord = bord_etoile(dirb, d);
        float dehors = clamp((h - bord) / max(pix, 1e-6f) + 1.0f, 0.0f, 1.0f);
        if (dehors > 0.0f) L += abords_etoile(h, bord, dirb, cc, pix, ech, d) * (dehors * u.cs6.w);
    }
    if (u.cs3.x > 0.0f || u.cs3.z > 0.0f) {                          // point de loin : comme une tache
        float hv = touche ? length(hm - dot(hm, dir) * dir) / rc : h;   // distance du rayon au centre (rayons)
        float hp = hv / max(pix, 1e-9f) * (u.ha.w / u.p0.w);          // pixels de l'écran -> de calcul (variances)
        float v0 = u.cs3.y, va = max(u.cs3.w, v0);
        float3 ch = mix(d.col.xyz, teinte_vive(d.s.y, d.s.z), clamp(d.s.x, 0.0f, 1.0f));   // halo sursaturé
        float3 P = d.col.xyz * (u.cs3.x / (2.0f * M_PI_F * v0) * exp(-0.5f * hp * hp / v0))
                 + ch * (u.cs3.z / (2.0f * M_PI_F * va) * exp(-0.5f * hp * hp / va));
        L += touche ? P * (1.0f - u.cs6.w) : P;
    }
    return L;
}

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
        float bc0 = 2.598076f * sqrt(max(1.0f - 1.0f / D, 0.0f));
        // compagnon. r28 : jusqu'ici, trajet droit jusqu'à lui : il sautait de sa largeur en passant à 30 rayons du trou
        // (là où commence le calcul pas à pas). Déviation au premier ordre : le rayon est rabattu de dev vers le trou à
        // hauteur du compagnon (intégrale exacte de la même force) ; on écarte le compagnon d'autant. Et derrière
        // l'ombre, il est caché (machines modestes : il passait devant).
        float3 pm = -P + (D * ct) * v;                        // point du rayon le plus proche du trou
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
            if (-bq > 0.0f) L.emis += compagnon_abords(oc + (-bq) * v, false, v, u);   // le rayon passe à côté : ses abords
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
        if (ct > 0.0f && b < bc0) {                           // ombre (le disque passe devant si plus proche)
            L.capture = true; L.trans = 0.0f;
            if (td > 0.0f && td < D * ct) { L.emis += qd.a * qd.rgb; L.disque = qd.a * qd.rgb; }
            return L;
        }
        L.emis = L.emis * (1.0f - qd.a) + qd.a * qd.rgb; L.disque = qd.a * qd.rgb; L.trans = 1.0f - qd.a;
        if (ct > -0.999f && st > 1e-7f) {
            float a = min((1.0f + ct) * (1.0f / b + 1.4726216f / (b * b)), 1.5f);    // 15π/32 = 1,4726
            float th = atan2(st, ct) - a;
            float3 w = (v - ct * ub) / st;
            L.dir = cos(th) * ub + sin(th) * w;
        }
        return L;
    }
    // r28 : de loin, le rayon part à 300 rayons du trou (avant, il va tout droit), et finit de même (rfin) : les pas
    // (40 rayons au plus) n'y suffisaient pas au-delà de 6 000 rayons (qualité modeste) : tache noire, sans disque ni
    // compagnon ; et l'approche coûte moins
    float3 x = -P, dv = v;                                    // position du photon (par rapport au trou), vitesse
    if (D * ct > 400.0f) x += (D * ct - 300.0f) * v;
    float3 hv = cross(x, dv);
    float h2 = dot(hv, hv);
    float3 n = u.tn1.xyz;
    float rfin = clamp(1.2f * D, 40.0f, 300.0f);                       // au-delà : champ faible (correction finale)
    bool sorti = false;
    int pasMax = int(u.tn4.w);                                // selon la qualité (600 au mieux)
    float hmin = 1e30f, tmin = 1.0f;                          // 0.15 : passage au plus près du compagnon
    float3 hvec = float3(0.0f);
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
                L.emis += L.trans * (compagnon_surface(hit, du, u) + compagnon_abords(hit - u.tn3.xyz, true, du, u));
                L.trans = 0.0f; L.capture = true;
                hmin = 1e30f;                                 // (ses abords sont déjà comptés)
            } else if (-bq > 0.0f) {
                float3 pc = oc + (-bq) * du;
                if (dot(pc, pc) < hmin) { hmin = dot(pc, pc); hvec = pc; tmin = L.trans; }
            }
        }
    } else if (!L.capture) {
        L.capture = true;                                     // tourne encore autour : on le considère capturé
    }
    if (u.tn3.w > 0.0f && hmin < 1e29f) L.emis += tmin * compagnon_abords(hvec, false, du, u);   // 0.15 : abords du compagnon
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
// ------------------------------------------------------------------ 0.13 : l'étoile visée (demande d'Alex)
// Aigrettes effilées : elles partent du bord du disque (jamais devant le globe), larges à la base, pointues au bout.
static float effilee(float2 d, float ang, float R0, float w0, float L, float e) {
    float2 a = float2(cos(ang), sin(ang));
    float le = dot(d, a), tr = d.y * a.x - d.x * a.y;
    float sl = le - R0;
    if (sl < -2.0f * e) return 0.0f;
    float t = max(sl, 0.0f) / L;
    if (t >= 1.0f) return 0.0f;
    float w = w0 * powr(1.0f - t, 1.8f) + 0.55f * e;
    return exp(-0.5f * tr * tr / (w * w)) * (1.0f - t) * (1.0f - t) * (0.30f + 0.70f * exp(-5.0f * t))
           * doux((sl + 2.0f * e) / (5.0f * e));
}
// bruit angulaire périodique (N cases par tour), v libre (temps, distance)
static float h2i(int i, int j) {
    uint h = uint(i) * 374761393u + uint(j) * 668265263u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777215.0f;
}
static float bruit_ang(float x, float y, int N) {
    float fx0 = floor(x), fy0 = floor(y);
    int i0 = int(fx0), j0 = int(fy0);
    float fx = x - fx0, fy = y - fy0;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    int ia = ((i0 % N) + N) % N, ib = (ia + 1) % N;
    return mix(mix(h2i(ia, j0), h2i(ib, j0), fx), mix(h2i(ia, j0 + 1), h2i(ib, j0 + 1), fx), fy);
}
// rayons divins pour une graine g : beaucoup de rayons tout autour du bord, de longueurs inégales
static float divins(float a, float x, float R, float t, float e, float g) {
    float o = g * 37.0f;
    float n1 = bruit_ang(a * 56.0f + o, t * 0.10f + g * 11.0f, 56);
    float n2 = bruit_ang(a * 128.0f + o * 2.1f, t * 0.17f + 40.0f + g * 7.0f, 128);
    float n3 = bruit_ang(a * 300.0f + o * 4.3f, t * 0.25f + 90.0f, 300);
    float A = 0.75f * doux((n1 - 0.50f) / 0.45f) + 0.35f * doux((n2 - 0.60f) / 0.40f) + 0.12f * powr(n3, 4.0f) + 0.06f;
    float nl = bruit_ang(a * 18.0f + o * 0.7f, t * 0.05f + 7.0f + g * 3.0f, 18);
    return A * exp(-x / (R * (0.10f + 0.85f * nl * nl) + 22.0f * e));
}
// couronne d'éclipse pour une graine g : jets en pétales (larges au pied, pointus), panaches, fines stries ; xx en rayons
static float couronne(float th, float a, float xx, float t, float g) {
    float fines = 0.65f + 0.7f * bruit_ang(a * 360.0f + g * 50.0f, xx * 1.5f + t * 0.02f, 360);
    float jets = 0.0f;
    int k0 = int(g * 16.0f);
    for (int k = 0; k < 6; k++) {
        float tk = 6.2831853f * h2i(k + k0, 71), wk = 0.20f + 0.22f * h2i(k + k0, 72);
        float xk = 0.9f + 1.4f * h2i(k + k0, 73), ak = 0.5f + 0.7f * h2i(k + k0, 74);
        if (xx >= xk) continue;
        float q = 1.0f - xx / xk;
        float da = th - tk; da -= 6.2831853f * floor(da / 6.2831853f + 0.5f);
        float sg = wk * powr(q, 0.9f) + 0.01f;
        jets += ak * exp(-0.5f * da * da / (sg * sg)) * powr(q, 1.6f) * exp(-xx / 0.9f);
    }
    float pole = 0.0f, p0 = 1.2f + 6.2831853f * h2i(k0, 75);
    for (int k = 0; k < 2; k++) {
        float da = th - (p0 + 3.14159265f * float(k)); da -= 6.2831853f * floor(da / 6.2831853f + 0.5f);
        pole += exp(-0.5f * da * da / (0.32f * 0.32f));
    }
    float st = bruit_ang(a * 220.0f + g * 30.0f, t * 0.03f, 220);
    return 0.6f * powr(1.0f + xx, -5.0f) * fines + 1.1f * jets * fines + 0.9f * pole * st * st * st * exp(-xx / 0.35f);
}
// arc-en-ciel discret : h de 0 (rouge) à 1 (violet), luminance ramenée à 0,35
static float3 spectre(float h) {
    float H6 = clamp(h, 0.0f, 1.0f) * 4.6f;
    float3 c = float3(clamp(fabs(H6 - 3.0f) - 1.0f, 0.0f, 1.0f), clamp(2.0f - fabs(H6 - 2.0f), 0.0f, 1.0f),
                      clamp(2.0f - fabs(H6 - 4.0f), 0.0f, 1.0f));
    return c * (0.35f / max(dot(c, float3(0.2126f, 0.7152f, 0.0722f)), 0.08f));
}

// 0.15 : les 8 vecteurs d'un reflet (fl0 à fl7, fm0 à fm7, fn0 à fn7 : 3 étoiles principales)
struct Reflet8 { float4 f0, f1, f2, f4, f5, f6, f7; };
static Reflet8 reflet8(float4 a0, float4 a1, float4 a2, float4 a4, float4 a5, float4 a6, float4 a7) {
    Reflet8 R; R.f0 = a0; R.f1 = a1; R.f2 = a2; R.f4 = a4; R.f5 = a5; R.f6 = a6; R.f7 = a7;
    return R;
}

static float3 reflet_objectif(float2 p, float2 centre, Reflet8 R8, constant UniformesFinal& u) {
    float I = R8.f0.z;
    if (I <= 0.0f && R8.f4.x <= 0.002f && R8.f4.y <= 0.002f) return float3(0.0f);   // 0.20 : ou aigrettes seules
    float2 d = p - centre;
    float r = length(d), sz = R8.f0.w;
    float g = exp(-r * r / (2.0f * sz * sz)) + 0.25f * exp(-r / (2.5f * sz));
    float2 C = 0.5f * u.p0.zw;
    const float kk[3] = {0.45f, 0.8f, 1.35f}, rk[3] = {0.7f, 1.3f, 0.45f};
    const float3 tk[3] = {float3(0.5f, 1.0f, 0.6f), float3(1.0f, 0.6f, 0.9f), float3(0.6f, 0.8f, 1.0f)};
    if (R8.f7.w < 0.5f) {                     // reflet d'avant (point chaud d'un trou noir) : rayons en croix, traînée
        float a = atan2(d.y, d.x) - R8.f1.w;
        float lg = max(R8.f2.w, 0.1f);
        float rayons = (powr(fabs(cos(2.0f * a)), 120.0f) + 0.35f * powr(fabs(sin(2.0f * a)), 160.0f)) * exp(-r / (9.0f * sz * lg));
        // 0.16 (demande d'Alex) : traînée plus épaisse et plus courte, moitié moins forte (elle passe par l'objet),
        // de sa propre couleur sursaturée (f6 : doré cuivré orangé pour un trou noir actif, qui se nourrit ; bleu
        // pour un calme, au disque bleuté)
        float trainee = (exp(-fabs(d.y) / (0.14f * sz)) * 0.75f + exp(-fabs(d.y) / (0.6f * sz)) * 0.25f)
                        * exp(-fabs(d.x) / (10.0f * sz * lg)) * 0.3f;
        float3 ct = R8.f6.x + R8.f6.y + R8.f6.z > 0.0f ? R8.f6.xyz : R8.f1.xyz;
        float3 x = R8.f1.xyz * (I * (g + R8.f2.x * rayons)) + ct * (I * R8.f2.y * trainee);
        for (int i = 0; i < 3; i++) {
            float2 gc = C + (C - centre) * kk[i];
            float dd = length(p - gc) / (rk[i] * sz * 2.0f);
            x += tk[i] * (I * R8.f2.z * doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd) * 0.035f);
        }
        return x;
    }
    // 0.13 : étoile visée. Rien ne passe devant le globe : tout est masqué par le disque (rayon fl6.w).
    float e = u.p0.w / 1080.0f;               // pixels de l'écran par pixel à 1 080 lignes
    float R = R8.f6.w;
    float dehors = R > 0.5f ? doux((r - R + 0.7f) / 1.4f) : 1.0f;
    float3 x = R8.f1.xyz * (I * g * dehors);
    // aigrettes : croix A de loin, Roman C en approchant (jusqu'à un disque de 64 px)
    float sa = 0.0f, R0 = R8.f6.w, w0 = R8.f5.w, L = R8.f7.x;      // 0.20 : départ au bord du disque (f6.w)
    if (R8.f4.x > 0.002f)
        for (int k = 0; k < 4; k++) sa += R8.f4.x * effilee(d, R8.f1.w + float(k) * 0.5f * M_PI_F, R0, w0, L * R8.f7.z, e);   // 0.20 : f7.z
    if (R8.f4.y > 0.002f) {
        const float axe[3] = {90.0f, 30.0f, 150.0f};
        for (int k = 0; k < 6; k++) {
            float an = R8.f1.w - 0.25f * M_PI_F + (axe[k / 2] + ((k & 1) ? 12.5f : -12.5f)) * (M_PI_F / 180.0f)
                       + R8.f2.w;                    // 0.14 : rotation selon la distance (rot_roman)
            float lg = (k & 1) ? 1.0f : 0.9f;
            sa += R8.f4.y * 0.85f * (effilee(d, an, R0, 0.8f * w0, 1.6f * L * lg, e)        // 0.20 : 1,6 (1,2)
                                     + effilee(d, an + M_PI_F, R0, 0.8f * w0, 1.6f * L * lg, e));
        }
    }
    x += R8.f5.xyz * (R8.f2.x * 1.1f * sa);
    // 0.20 (demande d'Alex) : halo sursaturé de la phase Roman (f2.y), le même pour toutes les étoiles principales
    // (étoiles visitées, leurs compagnons, compagnon d'un trou noir) : teinte des aigrettes poussée (bleu plus profond :
    // moins de vert), large lueur autour du cœur blanc, qui grandit un peu avec le disque
    if (R8.f2.y > 0.002f) {
        float3 c = R8.f5.xyz / max(max(R8.f5.x, max(R8.f5.y, R8.f5.z)), 1e-4f);
        c = powr(c, float3(1.0f + 1.4f * clamp(c.z - c.x, 0.0f, 1.0f)));
        float sg = sqrt(1.96f * sz * sz + 1.69f * R * R);
        float pr = exp(-0.5f * r * r / (sg * sg)) + 0.22f * exp(-r / (1.6f * sg));
        x += c * (2.2f * R8.f2.y * pr * dehors);
    }
    // tout près (disque de plus de 64 px) : rayons divins (bleues), couronne d'éclipse (rouges), mélange entre les
    // deux ; trois graines enchaînées en fondu (2,5 s toutes les 9 s) et un tour très lent : ça vit sans s'agiter
    float xb = r - R;
    if (R > 0.5f && xb > -e && (R8.f4.z > 0.002f || R8.f4.w > 0.002f)) {
        float t = u.avant.w;
        float T = 9.0f, kt = floor(t / T), ph = t / T - kt;
        int i0 = int(kt) % 3;
        const float G[3] = {0.13f, 0.47f, 0.81f};
        float g0 = G[i0], g1 = G[(i0 + 1) % 3], fg = doux((ph - (1.0f - 2.5f / T)) / (2.5f / T));
        float th = atan2(-d.y, d.x), a = th * (0.5f / M_PI_F) + 0.5f + fmod(t * 0.0015f, 1.0f), xx = max(xb, 0.0f);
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
    // traînée anamorphique (bleue pour les étoiles chaudes, dorée pour les froides), hors du disque. 0.14 (demande
    // d'Alex) : elle fait partie du reflet : rien quand l'étoile est au centre de l'image, elle vient avec le
    // décentrement ; la principale passe par un fantôme, sur la droite étoile -> centre, de l'autre côté du centre :
    // quand l'étoile sort de l'écran, elle y entre ; une plus faible passe par l'étoile.
    // 0.16 (demande d'Alex) : plus courte (0,20 de la largeur au lieu de 0,45) et plus épaisse (cœur de 2,6 px au
    // lieu de 1,2 ; voile de 11 px au lieu de 7) ; bleu sursaturé, ou doré cuivré orangé pour les étoiles orange et
    // rouges (couleur f6, choisie par Rendu) ; celle qui passe par l'étoile : moitié moins forte ; celle du reflet :
    // même force qu'avant.
    if (R8.f7.y > 0.0f) {
        float2 ds = centre - C;
        float rho = length(ds) / (0.5f * u.p0.w);             // décentrement : 1 = étoile au bord haut ou bas
        float kOff = doux((rho - 0.12f) / 0.55f) * (1.0f - doux((rho - 1.9f) / 0.9f));
        if (kOff > 0.001f) {
            float2 q = p - (C - 0.7f * ds);                    // la traînée du fantôme
            float Lx = 0.20f * u.p0.z;
            float t1 = exp(-fabs(q.y) / (2.6f * e)) * 0.75f + exp(-fabs(q.y) / (11.0f * e)) * 0.25f;
            float t0 = exp(-fabs(d.y) / (2.6f * e)) * 0.75f + exp(-fabs(d.y) / (11.0f * e)) * 0.25f;
            x += R8.f6.xyz * (R8.f7.y * kOff * (t1 * exp(-fabs(q.x) / Lx) + 0.15f * t0 * exp(-fabs(d.x) / Lx)) * dehors);
        }
    }
    // fantômes sur la droite étoile -> centre de l'image, bord irisé (un peu d'arc-en-ciel) ; cachés par le disque
    for (int i = 0; i < 3; i++) {
        float2 gc = C + (C - centre) * kk[i];
        float dd = length(p - gc) / (rk[i] * sz * 2.0f);
        float disque = doux((1.0f - dd) / 0.15f) * (0.6f + 0.4f * dd);
        float bi = exp(-(dd - 0.93f) * (dd - 0.93f) / (2.0f * 0.05f * 0.05f));
        x += (tk[i] * disque + spectre((1.05f - dd) / 0.25f) * (0.9f * bi)) * (I * R8.f2.z * 0.035f * dehors);
    }
    {                                          // grand anneau fantôme irisé, entre l'étoile et le centre de l'image
        float2 gc = C + (C - centre) * 0.25f;
        float dd = length(p - gc) / (0.16f * u.p0.w);
        float an = exp(-(dd - 1.0f) * (dd - 1.0f) / (2.0f * 0.06f * 0.06f));
        x += spectre((1.12f - dd) / 0.24f) * (I * R8.f2.z * 0.0175f * an * dehors);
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

// 0.20 : lumière d'un pixel en deux parts : A (étoiles et nébuleuses, avant le gamma de la luminosité) et B (le reste,
// déjà en lumière finale : Voie lactée, trou noir et sa lentille, reflets d'objectif). L'image : gamma(A) + B.
// Au tournage (vidéos calculées hors ligne), A et B sont moyennés sur les sous-images avant le gamma : un flou de bougé
// découpé en N traînées N fois plus courtes garde l'éclat de celui de l'économiseur. gigue : décalage du pixel (px)
// pour la seule lentille d'un trou noir (les étoiles, gaussiennes intégrées sur le pixel, n'en ont pas besoin).
static void lumiere_pixel(float2 pe, float2 gigue, texture2d<float> hdr, texture2d<float> neb, texture2d<float> vl,
                          texture2d<float> ha, texture2d<float> cg, constant UniformesFinal& u,
                          const device uint* acc, const device float4* chaud, thread float3& A, thread float3& B) {
    constexpr sampler bil(filter::linear, address::clamp_to_edge);
    A = float3(0.0f); B = float3(0.0f);
    if (u.tn0.w > 0.5f) {                                     // un trou noir près d'ici : la lumière est déviée
        float2 cc = pe + gigue - 0.5f * u.p0.zw;
        float3 dc = normalize(float3(cc.x / u.p1.y, -cc.y / u.p1.y, 1.0f));
        Lentille L = lentille(dc, u.avant.w, u);
        B = L.emis;
        if (!L.capture) B += L.trans * fond(L.dir, hdr, neb, acc, vl, ha, cg, u);
    } else {                                                  // étoiles (taches et faibles) + nébuleuses
        float2 cc = pe - 0.5f * u.p0.zw;
        float3 dc = normalize(float3(cc.x / u.p1.y, -cc.y / u.p1.y, 1.0f));      // direction du pixel (repère caméra)
        float4 e = etoiles_ecran(pe, hdr, acc, u);
        float cache = 1.0f - clamp(e.w, 0.0f, 1.0f);           // 0.16 : derrière un globe d'étoile opaque
        float4 g = neb.sample(bil, pe / u.p0.zw);
        A = max(e.xyz + g.rgb * cache, 0.0f);
        // Voie lactée : son propre gamma, puis simple addition de lumière (même effet que le mode « Superposition »)
        if (u.p1.z > 0.0f) {
            float3 d = normalize(dc.x * u.droite.xyz + dc.y * u.haut.xyz + dc.z * u.avant.xyz);
            B = gamma_lum(max(ciel(vl, ha, cg, d, u), 0.0f), u.haut.w) * (cache * (1.0f - g.a));
        }
    }
    float2 cf = (u.fl3.x > 0.5f && chaud[64].z > 0.5f) ? chaud[64].xy : u.fl0.xy;   // point chaud mesuré (0.9)
    B += reflet_objectif(pe, cf, reflet8(u.fl0, u.fl1, u.fl2, u.fl4, u.fl5, u.fl6, u.fl7), u);
    // 0.15 : les compagnons (étoiles doubles et triples, compagnon d'un trou noir) ont aussi leur reflet
    if (u.fm0.z > 0.0f || u.fm4.z > 0.0f || u.fm4.w > 0.0f || u.fm4.x > 0.0f || u.fm4.y > 0.0f)
        B += reflet_objectif(pe, u.fm0.xy, reflet8(u.fm0, u.fm1, u.fm2, u.fm4, u.fm5, u.fm6, u.fm7), u);
    if (u.fn0.z > 0.0f || u.fn4.z > 0.0f || u.fn4.w > 0.0f || u.fn4.x > 0.0f || u.fn4.y > 0.0f)
        B += reflet_objectif(pe, u.fn0.xy, reflet8(u.fn0, u.fn1, u.fn2, u.fn4, u.fn5, u.fn6, u.fn7), u);
}

// Texte des annonces, composé en lumière linéaire (avant le sRGB) : halo sombre (5 × 5), puis les lettres
static float3 avec_texte(float3 c, float2 q, float4 cadre, float opacite, texture2d<float> txt) {
    if (opacite > 0.0f && q.x >= 0.0f && q.y >= 0.0f && q.x < cadre.z && q.y < cadre.w) {
        int2 t = int2(q);
        int2 m = int2(cadre.zw) - 1;
        float ombre = 0.0f;
        for (int j = -2; j <= 2; j++)
            for (int i = -2; i <= 2; i++)
                ombre = max(ombre, txt.read(uint2(clamp(t + int2(i, j), int2(0), m))).r);
        c *= 1.0f - 0.6f * ombre * opacite;                    // halo sombre : lisible sur une étoile brillante
        c = mix(c, float3(0.9f), txt.read(uint2(t)).r * opacite);
    }
    return c;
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
    uint2 px = uint2(s.position.xy);
    float3 A, B;
    lumiere_pixel(s.position.xy, float2(0.0f), hdr, neb, vl, ha, cg, u, acc, chaud, A, B);
    float3 x = gamma_lum(A, u.p1.x) + B;
    float3 c = 1.0f - exp(-x);                                // courbe « film » : linéaire en bas, sature en douceur
    c = avec_texte(c, s.position.xy - u.texte.xy, u.texte, u.p0.y, txt);   // texte : en lumière linéaire aussi
    float3 e = float3(vers_srgb(c.r), vers_srgb(c.g), vers_srgb(c.b));
    uint n = uint(u.p0.x);
    e += (alea(px, n) - alea(px + 7919u, n)) / 255.0f;         // tramage triangulaire ±1 niveau : pas de marches
    return float4(e, 1.0f);
}

// ------------------------------------------------------------------ 0.20 : tournage (vidéos calculées hors ligne)
// Chaque image de la vidéo est la moyenne de N sous-images (instants répartis sur la pose : flou de bougé de tout, reflets
// d'objectif compris ; décalages du pixel : lissage). Sous-image : les deux parts A et B (lumiere_pixel) dans deux images
// flottantes, puis ajoutées aux cumuls (noyau cumuler) ; à la fin, developper fait ce que fait fsFinal (gamma de A,
// courbe « film », texte, sRGB), pose le bandeau et écrit la valeur du pixel pour la vidéo.
struct SortieHors { float4 a [[color(0)]]; float4 b [[color(1)]]; };

fragment SortieHors fsFinalHors(Ecran s [[stage_in]],
                                texture2d<float> hdr [[texture(0)]],
                                texture2d<float> neb [[texture(2)]],
                                texture2d<float> vl [[texture(3)]],
                                texture2d<float> ha [[texture(4)]],
                                texture2d<float> cg [[texture(5)]],
                                constant UniformesFinal& u [[buffer(0)]],
                                const device uint* acc [[buffer(1)]],
                                const device float4* chaud [[buffer(2)]]) {
    float3 A, B;
    lumiere_pixel(s.position.xy, u.hors.xy, hdr, neb, vl, ha, cg, u, acc, chaud, A, B);
    SortieHors o;
    o.a = float4(A, 0.0f);
    o.b = float4(B, 0.0f);
    return o;
}

// p.x : poids de la sous-image (1/N) ; p.y = 1 : première sous-image de l'image (les cumuls repartent de zéro)
kernel void cumuler(uint2 g [[thread_position_in_grid]],
                    texture2d<float> a [[texture(0)]],
                    texture2d<float> b [[texture(1)]],
                    device float4* ca [[buffer(0)]],
                    device float4* cb [[buffer(1)]],
                    constant float4& p [[buffer(2)]]) {
    uint W = a.get_width(), H = a.get_height();
    if (g.x >= W || g.y >= H) return;
    uint i = g.y * W + g.x;
    float4 x = p.x * a.read(g), y = p.x * b.read(g);
    if (p.y > 0.5f) { ca[i] = x; cb[i] = y; }
    else { ca[i] += x; cb[i] += y; }
}

struct ParamDev {
    float4 p0;      // largeur, hauteur (px), gamma de la luminosité, n° d'image (tramage)
    float4 texte;   // x, y, largeur, hauteur du texte (px)
    float4 p1;      // opacité du texte ; bandeau : y de son haut (px), sa hauteur (px) ; sortie : 0 = BGRA 8 bits,
                    // 1 = RGBA 16 bits petit-boutiste, 2 = ARGB 16 bits gros-boutiste
};

static ushort gros_boutiste(ushort x) { return ushort((x >> 8) | (x << 8)); }

kernel void developper(uint2 g [[thread_position_in_grid]],
                       const device float4* ca [[buffer(0)]],
                       const device float4* cb [[buffer(1)]],
                       constant ParamDev& p [[buffer(2)]],
                       device uchar4* s8 [[buffer(3)]],
                       device ushort4* s16 [[buffer(4)]],
                       texture2d<float> txt [[texture(0)]],
                       texture2d<float> ban [[texture(1)]]) {
    uint W = uint(p.p0.x), H = uint(p.p0.y);
    if (g.x >= W || g.y >= H) return;
    uint i = g.y * W + g.x;
    float3 x = gamma_lum(max(ca[i].xyz, 0.0f), p.p0.z) + max(cb[i].xyz, 0.0f);
    float3 c = 1.0f - exp(-x);
    c = avec_texte(c, float2(g) + 0.5f - p.texte.xy, p.texte, p.p1.x, txt);
    float3 e = float3(vers_srgb(c.r), vers_srgb(c.g), vers_srgb(c.b));
    // bandeau : image sRGB prémultipliée (dessinée par AppKit, comme à l'écran), posée par-dessus
    int yb = int(g.y) - int(p.p1.y);
    if (yb >= 0 && yb < int(p.p1.z) && g.x < ban.get_width() && uint(yb) < ban.get_height()) {
        float4 b = ban.read(uint2(g.x, uint(yb)));
        e = e * (1.0f - b.a) + b.rgb;
    }
    // tramage triangulaire : ±1 niveau de 8 bits ; sortie 16 bits : ±1 niveau de 10 bits (celui de ProRes 422)
    uint n = uint(p.p0.w);
    float pas = p.p1.w > 0.5f ? 1.0f / 1023.0f : 1.0f / 255.0f;
    e = clamp(e + (alea(g, n) - alea(g + 7919u, n)) * pas, 0.0f, 1.0f);
    if (p.p1.w < 0.5f) {
        s8[i] = uchar4(uint4(round(float4(e.b, e.g, e.r, 1.0f) * 255.0f)));
    } else {
        ushort4 v = ushort4(uint4(round(float4(e, 1.0f) * 65535.0f)));
        if (p.p1.w > 1.5f) v = ushort4(gros_boutiste(v.w), gros_boutiste(v.x), gros_boutiste(v.y), gros_boutiste(v.z));
        s16[i] = v;
    }
}
