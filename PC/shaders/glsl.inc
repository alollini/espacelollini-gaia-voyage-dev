// GaiaVoyage 0.20 — Linux : GLSL 4.30 (OpenGL 4.3, calcul sur la carte). Le programme assemble : « #version 430 »,
// la ligne « #define ETAPE_... », ce fichier jusqu'à @@TYPES@@ (noms du dialecte commun), les types de commun.inc,
// ce fichier jusqu'à @@SUITE@@ (ressources de l'étape), la suite de commun.inc, la fin de ce fichier (entrées).
// Rangs (layout(binding)) : ceux de la table RES de rendu.c.
// Passes hors écran : y retourné (comme Metal, la ligne 0 des textures est le haut de l'image, et gl_FragCoord donne
// les mêmes coordonnées de pixel que position.xy de Metal) ; l'affichage à l'écran garde le sens d'OpenGL.

#define float2 vec2
#define float3 vec3
#define float4 vec4
#define uint2 uvec2
#define uint3 uvec3
#define uint4 uvec4
#define int2 ivec2
#define int3 ivec3
#define atan2(y, x) atan(y, x)
#define fmod(a, b) mod(a, b)
#define V2(x) vec2(x)
#define V3(x) vec3(x)
#define V4(x) vec4(x)

#if defined(ETAPE_VS_ETOILE) || defined(ETAPE_VS_AIGRETTE) || defined(ETAPE_VS_REFLET) || defined(ETAPE_VS_LUEUR) || defined(ETAPE_VS_GALAXIE) || defined(ETAPE_TRIER)
#define A_LUT 1
#endif
#if defined(ETAPE_FS_FINAL) || defined(ETAPE_POINT_CHAUD) || defined(ETAPE_POINT_CHAUD_TOTAL)
#define A_UF 1
#endif

@@TYPES@@

struct EtoileG { vec3 p; uint k; };
struct FeuilleG { vec4 c; uvec4 se; };

// ---- ressources (déclarées seulement par les étapes qui s'en servent)
#if defined(ETAPE_RAZ) || defined(ETAPE_BORNER) || defined(ETAPE_COMPLEMENT) || defined(ETAPE_TRIER)
layout(std430, binding = 0) buffer B_args { uint args_d[]; };
uint lire_args(uint i) { return args_d[i]; }
void ecrire_args(uint i, uint v) { args_d[i] = v; }
uint ajouter_args(uint i, uint v) { return atomicAdd(args_d[i], v); }
#endif
#if defined(ETAPE_TRIER) || defined(ETAPE_EFFACER)
layout(std430, binding = 1) buffer B_acc { uint acc_d[]; };
void ajouter_acc(uint i, uint v) { atomicAdd(acc_d[i], v); }
void ecrire_acc(uint i, uint v) { acc_d[i] = v; }
#endif
#if defined(ETAPE_FS_FINAL)
layout(std430, binding = 1) readonly buffer B_accl { uint acc_d[]; };
uint lire_acc(uint i) { return acc_d[i]; }
#endif
#if defined(ETAPE_TRIER)
layout(std430, binding = 2) readonly buffer B_cat { uvec2 cat_d[]; };
uvec2 lire_cat(uint i) { return cat_d[i]; }
layout(std430, binding = 5) readonly buffer B_feuilles { FeuilleG feuilles_d[]; };
Feuille lire_feuille(uint i) { Feuille f; f.c = feuilles_d[i].c; f.se = feuilles_d[i].se; return f; }
layout(std430, binding = 6) readonly buffer B_sel { uvec2 sel_d[]; };
uvec2 lire_sel(uint i) { return sel_d[i]; }
layout(std430, binding = 7) readonly buffer B_compl { EtoileG compl_d[]; };
Etoile lire_comp(uint i) { Etoile e; e.p = compl_d[i].p; e.k = compl_d[i].k; return e; }
layout(std430, binding = 8) readonly buffer B_rayons { uint rayons_d[]; };
uint lire_rayon(uint i) { return (rayons_d[i >> 2] >> ((i & 3u) * 8u)) & 0xFFu; }
layout(std430, binding = 9) readonly buffer B_tables { uint tables_d[]; };
uint lire_table(uint i) { return (tables_d[i >> 1] >> ((i & 1u) * 16u)) & 0xFFFFu; }
layout(std430, binding = 10) buffer B_brillantes { EtoileG brillantes_d[]; };
void ecrire_brillante(uint i, Etoile e) { brillantes_d[i].p = e.p; brillantes_d[i].k = e.k; }
layout(std430, binding = 11) buffer B_aigrettes { EtoileG aigrettes_d[]; };
void ecrire_aigrette(uint i, Etoile e) { aigrettes_d[i].p = e.p; aigrettes_d[i].k = e.k; }
layout(std430, binding = 12) buffer B_reflets { EtoileG reflets_d[]; };
void ecrire_reflet(uint i, Etoile e) { reflets_d[i].p = e.p; reflets_d[i].k = e.k; }
#endif
#if defined(A_LUT)
layout(std430, binding = 3) readonly buffer B_lut { vec4 lut_d[]; };
uniform sampler2D t_voile;
float lire_voile(vec2 uv) { return textureLod(t_voile, uv, 0.0).a; }
vec4 lire_lut(uint i) { return lut_d[i]; }
#endif
#if defined(ETAPE_COMPLEMENT)
layout(std430, binding = 4) readonly buffer B_fdl { vec4 fdl_d[]; };
vec4 lire_fdl(uint i) { return fdl_d[i]; }
layout(std430, binding = 7) buffer B_comp { EtoileG comp_d[]; };
void ecrire_comp(uint i, Etoile e) { comp_d[i].p = e.p; comp_d[i].k = e.k; }
#endif
#if defined(ETAPE_VS_ETOILE) || defined(ETAPE_VS_AIGRETTE) || defined(ETAPE_VS_REFLET)
layout(std430, binding = 13) readonly buffer B_liste { EtoileG liste_d[]; };
Etoile lire_liste(uint i) { Etoile e; e.p = liste_d[i].p; e.k = liste_d[i].k; return e; }
#endif
#if defined(ETAPE_VS_GALAXIE)
layout(std430, binding = 13) readonly buffer B_gal { vec4 gal_d[]; };
Galaxie lire_galaxie(uint i) {
    Galaxie g; vec4 a = gal_d[3u * i], b = gal_d[3u * i + 1u], c = gal_d[3u * i + 2u];
    g.n = a.xyz; g.f = a.w; g.a = b.xyz; g.c = floatBitsToUint(b.w); g.b = c.xyz; g.x = floatBitsToUint(c.w);
    return g;
}
#endif
#if defined(ETAPE_VS_LUEUR)
layout(std430, binding = 13) readonly buffer B_lueurs { vec4 lueurs_d[]; };
Lueur lire_lueur(uint i) { Lueur l; l.c = lueurs_d[2u * i]; l.l = lueurs_d[2u * i + 1u]; return l; }
#endif
#if defined(ETAPE_VS_GAZ)
layout(std430, binding = 13) readonly buffer B_gaz { vec4 gaz_d[]; };
vec4 lire_gaz(uint i) { return gaz_d[i]; }
#endif
#if defined(ETAPE_FS_GAZ)
uniform sampler2D t_gaz;
float echant_gaz(vec3 uv) { return mix(texture(t_gaz, uv.xy).r, textureLod(t_gaz, uv.xy, 4.0).r, uv.z); }
#endif
#if defined(ETAPE_POINT_CHAUD) || defined(ETAPE_POINT_CHAUD_TOTAL)
layout(std430, binding = 2) buffer B_parts { vec4 parts_d[]; };
vec4 lire_parts(uint i) { return parts_d[i]; }
void ecrire_parts(uint i, vec4 v) { parts_d[i] = v; }
#endif
#if defined(ETAPE_FS_FINAL)
layout(std430, binding = 2) readonly buffer B_chaud { vec4 chaud_d[]; };
vec4 lire_chaud(uint i) { return chaud_d[i]; }
uniform sampler2D t_hdr;
uniform sampler2D t_neb;
uniform sampler2D t_vl;
uniform sampler2D t_ha;
uniform sampler2D t_cg;
vec4 lire_hdr(ivec2 p) { return texelFetch(t_hdr, p, 0); }
vec4 echant_neb(vec2 uv) { return textureLod(t_neb, uv, 0.0); }
vec4 echant_vl(vec2 uv, float lod) { return textureLod(t_vl, uv, lod); }
float echant_ha(vec2 uv, float lod) { return textureLod(t_ha, uv, lod).r; }
float echant_cg(vec2 uv, float lod) { return textureLod(t_cg, uv, lod).r; }
#endif
#if defined(ETAPE_FS_NEBULEUSE)
uniform sampler2D t_img;
uniform sampler3D t_bruit;
vec4 echant_img(vec2 uv, float lod) { return textureLod(t_img, uv, lod); }
float echant_bruit(vec3 c, float lod) { return textureLod(t_bruit, c, lod).r; }
#endif
#if defined(ETAPE_FS_AFFICHAGE)
uniform sampler2D t_image;
uniform sampler2D t_texte0;
uniform sampler2D t_texte1;
vec4 echant_image(vec2 uv) { return textureLod(t_image, uv, 0.0); }
vec2 lire_texte(int qui, ivec2 p) { return qui == 0 ? texelFetch(t_texte0, p, 0).rg : texelFetch(t_texte1, p, 0).rg; }
#endif

// ---- uniformes : tableaux de vec4 (sokol les envoie d'un bloc), relus en structures
#if !defined(A_UF) && !defined(ETAPE_FS_AFFICHAGE) && !defined(ETAPE_EFFACER) && !defined(ETAPE_RAZ)
uniform vec4 U[35];
Uniformes lire_u() {
    Uniformes u;
    u.pos = U[0]; u.droite = U[1]; u.haut = U[2]; u.avant = U[3];
    u.posAv = U[4]; u.droiteAv = U[5]; u.hautAv = U[6]; u.avantAv = U[7];
    u.p0 = U[8]; u.p1 = U[9]; u.p2 = U[10]; u.p3 = U[11]; u.p4 = U[12]; u.p5 = U[13]; u.p6 = U[14]; u.p7 = U[15];
    u.p8 = U[16]; u.p9 = U[17]; u.p10 = U[18]; u.p11 = U[19]; u.p12 = U[20];
    u.n0 = floatBitsToUint(U[21]); u.n1 = floatBitsToUint(U[22]);
    u.p13 = U[23]; u.p14 = U[24]; u.p15 = U[25]; u.p16 = U[26];
    u.n2 = floatBitsToUint(U[27]);
    u.p17 = U[28]; u.p18 = U[29];
    u.p19 = U[30]; u.b0 = U[31]; u.b1 = U[32]; u.b2 = U[33]; u.b3 = U[34];
    return u;
}
#endif
#if defined(ETAPE_VS_DISQUE) || defined(ETAPE_FS_DISQUE)
uniform vec4 DQ[9];
Disque lire_dq() {
    Disque d;
    d.c = DQ[0]; d.col = DQ[1]; d.p = DQ[2]; d.e = DQ[3]; d.r = DQ[4]; d.m = DQ[5]; d.s = DQ[6]; d.o1 = DQ[7]; d.o2 = DQ[8];
    return d;
}
#endif
#if defined(ETAPE_FS_NEBULEUSE)
uniform vec4 NB[12];
Nebuleuse lire_nb() {
    Nebuleuse n;
    n.centre = NB[0]; n.est = NB[1]; n.nord = NB[2]; n.visee = NB[3]; n.bmin = NB[4]; n.bmax = NB[5];
    n.forme = NB[6]; n.epaisseur = NB[7]; n.ell0 = NB[8]; n.ell1 = NB[9]; n.ell2 = NB[10]; n.rendu = NB[11];
    return n;
}
#endif
#if defined(A_UF)
uniform vec4 UF[47];
UniformesFinal lire_uf() {
    UniformesFinal u;
    u.p0 = UF[0]; u.texte = UF[1]; u.p1 = UF[2]; u.droite = UF[3]; u.haut = UF[4]; u.avant = UF[5]; u.pos = UF[6];
    u.ha = UF[7]; u.tn0 = UF[8]; u.tn1 = UF[9]; u.tn2 = UF[10]; u.tn3 = UF[11]; u.tn4 = UF[12];
    u.fl0 = UF[13]; u.fl1 = UF[14]; u.fl2 = UF[15]; u.fl3 = UF[16]; u.cg0 = UF[17]; u.cg1 = UF[18]; u.cg2 = UF[19];
    u.fl4 = UF[20]; u.fl5 = UF[21]; u.fl6 = UF[22]; u.fl7 = UF[23];
    u.fm0 = UF[24]; u.fm1 = UF[25]; u.fm2 = UF[26]; u.fm3 = UF[27]; u.fm4 = UF[28]; u.fm5 = UF[29]; u.fm6 = UF[30]; u.fm7 = UF[31];
    u.fn0 = UF[32]; u.fn1 = UF[33]; u.fn2 = UF[34]; u.fn3 = UF[35]; u.fn4 = UF[36]; u.fn5 = UF[37]; u.fn6 = UF[38]; u.fn7 = UF[39];
    u.cs0 = UF[40]; u.cs1 = UF[41]; u.cs2 = UF[42]; u.cs3 = UF[43]; u.cs4 = UF[44]; u.cs5 = UF[45]; u.cs6 = UF[46];
    return u;
}
#endif
#if defined(ETAPE_FS_AFFICHAGE)
uniform vec4 AF[3];
#endif
#if defined(ETAPE_EFFACER)
uniform vec4 EF[1];
#endif

@@SUITE@@

// ---------------------------------------------------------------- points d'entrée
#if defined(ETAPE_RAZ)
layout(local_size_x = 1) in;
void main() { cs_raz(); }
#endif
#if defined(ETAPE_BORNER)
layout(local_size_x = 1) in;
void main() { cs_borner(lire_u()); }
#endif
#if defined(ETAPE_EFFACER)
layout(local_size_x = 256) in;
void main() {
    uint i = gl_GlobalInvocationID.x + gl_GlobalInvocationID.y * floatBitsToUint(EF[0].y);
    cs_effacer(i, floatBitsToUint(EF[0].x));
}
#endif
#if defined(ETAPE_COMPLEMENT)
layout(local_size_x = 64) in;
void main() { cs_complement(gl_GlobalInvocationID.x, lire_u()); }
#endif
#if defined(ETAPE_TRIER)
layout(local_size_x = 256) in;
void main() {
    Uniformes u = lire_u();
    uint i = gl_GlobalInvocationID.x + gl_GlobalInvocationID.y * u.n2.z;
    if (i < u.n0.x + u.n0.z + 3u) cs_trier(i, u);
}
#endif
#if defined(ETAPE_POINT_CHAUD)
layout(local_size_x = 8, local_size_y = 8) in;
shared vec4 t_parts[64];
void main() {
    UniformesFinal u = lire_uf();
    uint li = gl_LocalInvocationIndex;
    t_parts[li] = point_chaud_part(gl_GlobalInvocationID.xy, u);
    memoryBarrierShared(); barrier();
#define ETAGE(k) if (li < k) { vec4 a = t_parts[li], b = t_parts[li + k]; t_parts[li] = vec4(a.xyz + b.xyz, max(a.w, b.w)); } memoryBarrierShared(); barrier();
    ETAGE(32u) ETAGE(16u) ETAGE(8u) ETAGE(4u) ETAGE(2u) ETAGE(1u)
    if (li == 0u) ecrire_parts(gl_WorkGroupID.y * 8u + gl_WorkGroupID.x, t_parts[0]);
}
#endif
#if defined(ETAPE_POINT_CHAUD_TOTAL)
layout(local_size_x = 1) in;
void main() { cs_point_chaud_total(lire_uf()); }
#endif

// sommets : quatre coins (bande de triangles) ou un triangle plein écran ; y retourné hors écran
#define SORTIE(p) gl_Position = vec4((p).x, -(p).y, (p).z, (p).w)

#if defined(ETAPE_VS_ETOILE) || defined(ETAPE_VS_AIGRETTE) || defined(ETAPE_VS_LUEUR) || defined(ETAPE_VS_GALAXIE)
flat out vec2 v_p0; flat out vec2 v_d; flat out vec3 v_a; flat out vec3 v_v; flat out vec3 v_w;
flat out vec3 v_couleur; flat out vec3 v_couleurHalo; flat out vec2 v_creux;
void main() {
    Uniformes u = lire_u();
    uint vid = uint(gl_VertexID), iid = uint(gl_InstanceID);
#if defined(ETAPE_VS_ETOILE)
    Tache t = vs_etoile(vid, iid, u);
#elif defined(ETAPE_VS_AIGRETTE)
    Tache t = vs_aigrette(vid, iid, u);
#elif defined(ETAPE_VS_LUEUR)
    Tache t = vs_lueur(vid, iid, u);
#else
    Tache t = vs_galaxie(vid, iid, u);
#endif
    SORTIE(t.position);
    v_p0 = t.p0; v_d = t.d; v_a = t.a; v_v = t.v; v_w = t.w; v_couleur = t.couleur; v_couleurHalo = t.couleurHalo; v_creux = t.creux;
}
#endif
#if defined(ETAPE_FS_TACHE)
flat in vec2 v_p0; flat in vec2 v_d; flat in vec3 v_a; flat in vec3 v_v; flat in vec3 v_w;
flat in vec3 v_couleur; flat in vec3 v_couleurHalo; flat in vec2 v_creux;
out vec4 couleur;
void main() {
    Tache t;
    t.position = gl_FragCoord; t.p0 = v_p0; t.d = v_d; t.a = v_a; t.v = v_v; t.w = v_w;
    t.couleur = v_couleur; t.couleurHalo = v_couleurHalo; t.creux = v_creux;
    couleur = fs_tache(t, gl_FragCoord.xy);
}
#endif
#if defined(ETAPE_VS_GAZ)
out vec3 v_uv; flat out vec4 v_couleur;
void main() {
    Gaze g = vs_gaz(uint(gl_VertexID), uint(gl_InstanceID), lire_u());
    SORTIE(g.position);
    v_uv = g.uv; v_couleur = g.couleur;
}
#endif
#if defined(ETAPE_FS_GAZ)
in vec3 v_uv; flat in vec4 v_couleur;
out vec4 couleur;
void main() { couleur = fs_gaz(v_uv, v_couleur); }
#endif
#if defined(ETAPE_VS_REFLET)
flat out vec2 v_centre; flat out float v_rayon; flat out vec3 v_e;
void main() {
    Reflet r = vs_reflet(uint(gl_VertexID), uint(gl_InstanceID), lire_u());
    SORTIE(r.position);
    v_centre = r.centre; v_rayon = r.rayon; v_e = r.e;
}
#endif
#if defined(ETAPE_FS_REFLET)
flat in vec2 v_centre; flat in float v_rayon; flat in vec3 v_e;
out vec4 couleur;
void main() {
    Reflet r; r.position = gl_FragCoord; r.centre = v_centre; r.rayon = v_rayon; r.e = v_e;
    couleur = fs_reflet(r, gl_FragCoord.xy);
}
#endif
#if defined(ETAPE_VS_DISQUE)
void main() { SORTIE(vs_disque(uint(gl_VertexID), lire_u(), lire_dq())); }
#endif
#if defined(ETAPE_FS_DISQUE)
out vec4 couleur;
void main() { couleur = fs_disque(gl_FragCoord.xy, lire_u(), lire_dq()); }
#endif
#if defined(ETAPE_VS_ECRAN)
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    SORTIE(vec4(p * 2.0 - 1.0, 0.0, 1.0));
}
#endif
#if defined(ETAPE_VS_AFFICHAGE)
void main() {                                   // à l'écran : pas de retournement
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
#endif
#if defined(ETAPE_FS_NEBULEUSE)
out vec4 couleur;
void main() { couleur = fs_nebuleuse(gl_FragCoord.xy, lire_u(), lire_nb()); }
#endif
#if defined(ETAPE_FS_FINAL)
out vec4 couleur;
void main() { couleur = fs_final(gl_FragCoord.xy, lire_uf()); }
#endif
#if defined(ETAPE_FS_AFFICHAGE)
layout(origin_upper_left) in vec4 gl_FragCoord;
out vec4 couleur;
void main() { couleur = fs_affichage(gl_FragCoord.xy, AF[0], AF[1], AF[2]); }
#endif
