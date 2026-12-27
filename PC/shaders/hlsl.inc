// GaiaVoyage 0.20 — Windows : HLSL 5.0 (Direct3D 11, compilé au lancement par d3dcompiler_47.dll). Même assemblage
// que glsl.inc : ce fichier jusqu'à @@TYPES@@ (noms du dialecte commun), les types de commun.inc, ce fichier jusqu'à
// @@SUITE@@ (ressources de l'étape), la suite de commun.inc, la fin de ce fichier (entrées).
// Direct3D a déjà le haut de l'image en ligne 0 (comme Metal) : rien n'est retourné.
// Tampons de stockage : ByteAddressBuffer (lecture, registre t) ou RWByteAddressBuffer (écriture, registre u), comme
// sokol_gfx les crée ; registres : ceux de la table RES de rendu.c.

#define mix lerp
#define fract frac
#define V2(x) ((float2)(x))
#define V3(x) ((float3)(x))
#define V4(x) ((float4)(x))

#if defined(ETAPE_VS_ETOILE) || defined(ETAPE_VS_AIGRETTE) || defined(ETAPE_VS_REFLET) || defined(ETAPE_VS_LUEUR) || defined(ETAPE_VS_GALAXIE) || defined(ETAPE_TRIER)
#define A_LUT 1
#endif
#if defined(ETAPE_FS_FINAL) || defined(ETAPE_POINT_CHAUD) || defined(ETAPE_POINT_CHAUD_TOTAL)
#define A_UF 1
#endif

@@TYPES@@

Etoile etoile_de(uint4 q) { Etoile e; e.p = asfloat(q.xyz); e.k = q.w; return e; }
uint4 bits_de(Etoile e) { return uint4(asuint(e.p), e.k); }

// ---- ressources (déclarées seulement par les étapes qui s'en servent)
#if defined(ETAPE_RAZ) || defined(ETAPE_BORNER) || defined(ETAPE_COMPLEMENT) || defined(ETAPE_TRIER)
RWByteAddressBuffer args_d : register(u0);
uint lire_args(uint i) { return args_d.Load(i * 4u); }
void ecrire_args(uint i, uint v) { args_d.Store(i * 4u, v); }
uint ajouter_args(uint i, uint v) { uint o; args_d.InterlockedAdd(i * 4u, v, o); return o; }
#endif
#if defined(ETAPE_TRIER) || defined(ETAPE_EFFACER)
RWByteAddressBuffer acc_d : register(u1);
void ajouter_acc(uint i, uint v) { uint o; acc_d.InterlockedAdd(i * 4u, v, o); }
void ecrire_acc(uint i, uint v) { acc_d.Store(i * 4u, v); }
#endif
#if defined(ETAPE_FS_FINAL)
ByteAddressBuffer acc_d : register(t1);
uint lire_acc(uint i) { return acc_d.Load(i * 4u); }
#endif
#if defined(ETAPE_TRIER)
ByteAddressBuffer cat_d : register(t2);
uint2 lire_cat(uint i) { return cat_d.Load2(i * 8u); }
ByteAddressBuffer feuilles_d : register(t5);
Feuille lire_feuille(uint i) { Feuille f; f.c = asfloat(feuilles_d.Load4(i * 32u)); f.se = feuilles_d.Load4(i * 32u + 16u); return f; }
ByteAddressBuffer sel_d : register(t6);
uint2 lire_sel(uint i) { return sel_d.Load2(i * 8u); }
ByteAddressBuffer compl_d : register(t7);
Etoile lire_comp(uint i) { return etoile_de(compl_d.Load4(i * 16u)); }
ByteAddressBuffer rayons_d : register(t8);
uint lire_rayon(uint i) { return (rayons_d.Load((i >> 2) * 4u) >> ((i & 3u) * 8u)) & 0xFFu; }
ByteAddressBuffer tables_d : register(t9);
uint lire_table(uint i) { return (tables_d.Load((i >> 1) * 4u) >> ((i & 1u) * 16u)) & 0xFFFFu; }
RWByteAddressBuffer brillantes_d : register(u3);
void ecrire_brillante(uint i, Etoile e) { brillantes_d.Store4(i * 16u, bits_de(e)); }
RWByteAddressBuffer aigrettes_d : register(u4);
void ecrire_aigrette(uint i, Etoile e) { aigrettes_d.Store4(i * 16u, bits_de(e)); }
RWByteAddressBuffer reflets_d : register(u5);
void ecrire_reflet(uint i, Etoile e) { reflets_d.Store4(i * 16u, bits_de(e)); }
#endif
#if defined(A_LUT)
ByteAddressBuffer lut_d : register(t3);
Texture2D<float4> t_voile : register(t16);
SamplerState s_voile : register(s0);
float lire_voile(float2 uv) { return t_voile.SampleLevel(s_voile, uv, 0.0f).a; }
float4 lire_lut(uint i) { return asfloat(lut_d.Load4(i * 16u)); }
#endif
#if defined(ETAPE_COMPLEMENT)
ByteAddressBuffer fdl_d : register(t4);
float4 lire_fdl(uint i) { return asfloat(fdl_d.Load4(i * 16u)); }
RWByteAddressBuffer comp_d : register(u2);
void ecrire_comp(uint i, Etoile e) { comp_d.Store4(i * 16u, bits_de(e)); }
#endif
#if defined(ETAPE_VS_ETOILE) || defined(ETAPE_VS_AIGRETTE) || defined(ETAPE_VS_REFLET)
ByteAddressBuffer liste_d : register(t13);
Etoile lire_liste(uint i) { return etoile_de(liste_d.Load4(i * 16u)); }
#endif
#if defined(ETAPE_VS_GALAXIE)
ByteAddressBuffer gal_d : register(t13);
Galaxie lire_galaxie(uint i) {
    uint4 a = gal_d.Load4(i * 48u), b = gal_d.Load4(i * 48u + 16u), c = gal_d.Load4(i * 48u + 32u);
    Galaxie g; g.n = asfloat(a.xyz); g.f = asfloat(a.w); g.a = asfloat(b.xyz); g.c = b.w; g.b = asfloat(c.xyz); g.x = c.w;
    return g;
}
#endif
#if defined(ETAPE_VS_LUEUR)
ByteAddressBuffer lueurs_d : register(t13);
Lueur lire_lueur(uint i) { Lueur l; l.c = asfloat(lueurs_d.Load4(i * 32u)); l.l = asfloat(lueurs_d.Load4(i * 32u + 16u)); return l; }
#endif
#if defined(ETAPE_VS_GAZ)
ByteAddressBuffer gaz_d : register(t13);
float4 lire_gaz(uint i) { return asfloat(gaz_d.Load4(i * 16u)); }
#endif
#if defined(ETAPE_FS_GAZ)
Texture2D<float4> t_gaz : register(t16);
SamplerState s_gaz : register(s0);
float echant_gaz(float3 uv) { return lerp(t_gaz.Sample(s_gaz, uv.xy).r, t_gaz.SampleLevel(s_gaz, uv.xy, 4.0f).r, uv.z); }
#endif
#if defined(ETAPE_POINT_CHAUD) || defined(ETAPE_POINT_CHAUD_TOTAL)
RWByteAddressBuffer parts_d : register(u6);
float4 lire_parts(uint i) { return asfloat(parts_d.Load4(i * 16u)); }
void ecrire_parts(uint i, float4 v) { parts_d.Store4(i * 16u, asuint(v)); }
#endif
#if defined(ETAPE_FS_FINAL)
ByteAddressBuffer chaud_d : register(t2);
float4 lire_chaud(uint i) { return asfloat(chaud_d.Load4(i * 16u)); }
Texture2D<float4> t_hdr : register(t16);
Texture2D<float4> t_neb : register(t17);
Texture2D<float4> t_vl : register(t18);
Texture2D<float4> t_ha : register(t19);
Texture2D<float4> t_cg : register(t20);
SamplerState s_proche : register(s0);
SamplerState s_lin : register(s1);
SamplerState s_vl : register(s2);
SamplerState s_cg : register(s3);
float4 lire_hdr(int2 p) { return t_hdr.Load(int3(p, 0)); }
float4 echant_neb(float2 uv) { return t_neb.SampleLevel(s_lin, uv, 0.0f); }
float4 echant_vl(float2 uv, float lod) { return t_vl.SampleLevel(s_vl, uv, lod); }
float echant_ha(float2 uv, float lod) { return t_ha.SampleLevel(s_vl, uv, lod).r; }
float echant_cg(float2 uv, float lod) { return t_cg.SampleLevel(s_cg, uv, lod).r; }
#endif
#if defined(ETAPE_FS_NEBULEUSE)
Texture2D<float4> t_img : register(t16);
Texture3D<float4> t_bruit : register(t17);
SamplerState s_img : register(s0);
SamplerState s_bruit : register(s1);
float4 echant_img(float2 uv, float lod) { return t_img.SampleLevel(s_img, uv, lod); }
float echant_bruit(float3 c, float lod) { return t_bruit.SampleLevel(s_bruit, c, lod).r; }
#endif
#if defined(ETAPE_FS_AFFICHAGE)
Texture2D<float4> t_image : register(t16);
Texture2D<float4> t_texte0 : register(t17);
Texture2D<float4> t_texte1 : register(t18);
SamplerState s_lin : register(s0);
SamplerState s_proche : register(s1);
float4 echant_image(float2 uv) { return t_image.SampleLevel(s_lin, uv, 0.0f); }
float2 lire_texte(int qui, int2 p) { return qui == 0 ? t_texte0.Load(int3(p, 0)).rg : t_texte1.Load(int3(p, 0)).rg; }
#endif

// ---- uniformes : tableaux de float4 (un bloc par étape), relus en structures
#if !defined(A_UF) && !defined(ETAPE_FS_AFFICHAGE) && !defined(ETAPE_EFFACER) && !defined(ETAPE_RAZ)
cbuffer CU : register(b0) { float4 U[35]; };
Uniformes lire_u() {
    Uniformes u;
    u.pos = U[0]; u.droite = U[1]; u.haut = U[2]; u.avant = U[3];
    u.posAv = U[4]; u.droiteAv = U[5]; u.hautAv = U[6]; u.avantAv = U[7];
    u.p0 = U[8]; u.p1 = U[9]; u.p2 = U[10]; u.p3 = U[11]; u.p4 = U[12]; u.p5 = U[13]; u.p6 = U[14]; u.p7 = U[15];
    u.p8 = U[16]; u.p9 = U[17]; u.p10 = U[18]; u.p11 = U[19]; u.p12 = U[20];
    u.n0 = asuint(U[21]); u.n1 = asuint(U[22]);
    u.p13 = U[23]; u.p14 = U[24]; u.p15 = U[25]; u.p16 = U[26];
    u.n2 = asuint(U[27]);
    u.p17 = U[28]; u.p18 = U[29];
    u.p19 = U[30]; u.b0 = U[31]; u.b1 = U[32]; u.b2 = U[33]; u.b3 = U[34];
    return u;
}
#endif
#if defined(ETAPE_VS_DISQUE) || defined(ETAPE_FS_DISQUE)
cbuffer CDQ : register(b1) { float4 DQ[9]; };
Disque lire_dq() {
    Disque d;
    d.c = DQ[0]; d.col = DQ[1]; d.p = DQ[2]; d.e = DQ[3]; d.r = DQ[4]; d.m = DQ[5]; d.s = DQ[6]; d.o1 = DQ[7]; d.o2 = DQ[8];
    return d;
}
#endif
#if defined(ETAPE_FS_NEBULEUSE)
cbuffer CNB : register(b1) { float4 NB[12]; };
Nebuleuse lire_nb() {
    Nebuleuse n;
    n.centre = NB[0]; n.est = NB[1]; n.nord = NB[2]; n.visee = NB[3]; n.bmin = NB[4]; n.bmax = NB[5];
    n.forme = NB[6]; n.epaisseur = NB[7]; n.ell0 = NB[8]; n.ell1 = NB[9]; n.ell2 = NB[10]; n.rendu = NB[11];
    return n;
}
#endif
#if defined(A_UF)
cbuffer CUF : register(b0) { float4 UF[47]; };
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
cbuffer CAF : register(b0) { float4 AF[3]; };
#endif
#if defined(ETAPE_EFFACER)
cbuffer CEF : register(b0) { float4 EF[1]; };
#endif

@@SUITE@@

// ---------------------------------------------------------------- points d'entrée
#if defined(ETAPE_RAZ)
[numthreads(1, 1, 1)] void main() { cs_raz(); }
#endif
#if defined(ETAPE_BORNER)
[numthreads(1, 1, 1)] void main() { cs_borner(lire_u()); }
#endif
#if defined(ETAPE_EFFACER)
[numthreads(256, 1, 1)] void main(uint3 g : SV_DispatchThreadID) { cs_effacer(g.x + g.y * asuint(EF[0].y), asuint(EF[0].x)); }
#endif
#if defined(ETAPE_COMPLEMENT)
[numthreads(64, 1, 1)] void main(uint3 g : SV_DispatchThreadID) { cs_complement(g.x, lire_u()); }
#endif
#if defined(ETAPE_TRIER)
[numthreads(256, 1, 1)] void main(uint3 g : SV_DispatchThreadID) {
    Uniformes u = lire_u();
    uint i = g.x + g.y * u.n2.z;
    if (i < u.n0.x + u.n0.z + 3u) cs_trier(i, u);
}
#endif
#if defined(ETAPE_POINT_CHAUD)
groupshared float4 t_parts[64];
[numthreads(8, 8, 1)] void main(uint3 g : SV_DispatchThreadID, uint3 gr : SV_GroupID, uint li : SV_GroupIndex) {
    UniformesFinal u = lire_uf();
    t_parts[li] = point_chaud_part(g.xy, u);
    GroupMemoryBarrierWithGroupSync();
#define ETAGE(k) if (li < k) { float4 a = t_parts[li], b = t_parts[li + k]; t_parts[li] = float4(a.xyz + b.xyz, max(a.w, b.w)); } GroupMemoryBarrierWithGroupSync();
    ETAGE(32u) ETAGE(16u) ETAGE(8u) ETAGE(4u) ETAGE(2u) ETAGE(1u)
    if (li == 0u) ecrire_parts(gr.y * 8u + gr.x, t_parts[0]);
}
#endif
#if defined(ETAPE_POINT_CHAUD_TOTAL)
[numthreads(1, 1, 1)] void main() { cs_point_chaud_total(lire_uf()); }
#endif

struct SortieTache {
    float4 pos : SV_Position;
    nointerpolation float2 p0 : TEXCOORD0;
    nointerpolation float2 d : TEXCOORD1;
    nointerpolation float3 a : TEXCOORD2;
    nointerpolation float3 v : TEXCOORD3;
    nointerpolation float3 w : TEXCOORD4;
    nointerpolation float3 couleur : TEXCOORD5;
    nointerpolation float3 couleurHalo : TEXCOORD6;
    nointerpolation float2 creux : TEXCOORD7;
};
#if defined(ETAPE_VS_ETOILE) || defined(ETAPE_VS_AIGRETTE) || defined(ETAPE_VS_LUEUR) || defined(ETAPE_VS_GALAXIE)
SortieTache main(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Uniformes u = lire_u();
#if defined(ETAPE_VS_ETOILE)
    Tache t = vs_etoile(vid, iid, u);
#elif defined(ETAPE_VS_AIGRETTE)
    Tache t = vs_aigrette(vid, iid, u);
#elif defined(ETAPE_VS_LUEUR)
    Tache t = vs_lueur(vid, iid, u);
#else
    Tache t = vs_galaxie(vid, iid, u);
#endif
    SortieTache o;
    o.pos = t.position; o.p0 = t.p0; o.d = t.d; o.a = t.a; o.v = t.v; o.w = t.w;
    o.couleur = t.couleur; o.couleurHalo = t.couleurHalo; o.creux = t.creux;
    return o;
}
#endif
#if defined(ETAPE_FS_TACHE)
float4 main(SortieTache i) : SV_Target0 {
    Tache t;
    t.position = i.pos; t.p0 = i.p0; t.d = i.d; t.a = i.a; t.v = i.v; t.w = i.w;
    t.couleur = i.couleur; t.couleurHalo = i.couleurHalo; t.creux = i.creux;
    return fs_tache(t, i.pos.xy);
}
#endif
struct SortieGaz {
    float4 pos : SV_Position;
    float3 uv : TEXCOORD0;
    nointerpolation float4 couleur : TEXCOORD1;
};
#if defined(ETAPE_VS_GAZ)
SortieGaz main(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Gaze g = vs_gaz(vid, iid, lire_u());
    SortieGaz o; o.pos = g.position; o.uv = g.uv; o.couleur = g.couleur;
    return o;
}
#endif
#if defined(ETAPE_FS_GAZ)
float4 main(SortieGaz i) : SV_Target0 { return fs_gaz(i.uv, i.couleur); }
#endif
struct SortieReflet {
    float4 pos : SV_Position;
    nointerpolation float2 centre : TEXCOORD0;
    nointerpolation float rayon : TEXCOORD1;
    nointerpolation float3 e : TEXCOORD2;
};
#if defined(ETAPE_VS_REFLET)
SortieReflet main(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Reflet r = vs_reflet(vid, iid, lire_u());
    SortieReflet o; o.pos = r.position; o.centre = r.centre; o.rayon = r.rayon; o.e = r.e;
    return o;
}
#endif
#if defined(ETAPE_FS_REFLET)
float4 main(SortieReflet i) : SV_Target0 {
    Reflet r; r.position = i.pos; r.centre = i.centre; r.rayon = i.rayon; r.e = i.e;
    return fs_reflet(r, i.pos.xy);
}
#endif
#if defined(ETAPE_VS_DISQUE)
float4 main(uint vid : SV_VertexID) : SV_Position { return vs_disque(vid, lire_u(), lire_dq()); }
#endif
#if defined(ETAPE_FS_DISQUE)
float4 main(float4 pos : SV_Position) : SV_Target0 { return fs_disque(pos.xy, lire_u(), lire_dq()); }
#endif
#if defined(ETAPE_VS_ECRAN) || defined(ETAPE_VS_AFFICHAGE)
float4 main(uint vid : SV_VertexID) : SV_Position {             // triangle qui couvre l'écran
    float2 p = float2(float((vid << 1) & 2u), float(vid & 2u));
    return float4(p.x * 2.0f - 1.0f, 1.0f - p.y * 2.0f, 0.0f, 1.0f);
}
#endif
#if defined(ETAPE_FS_NEBULEUSE)
float4 main(float4 pos : SV_Position) : SV_Target0 { return fs_nebuleuse(pos.xy, lire_u(), lire_nb()); }
#endif
#if defined(ETAPE_FS_FINAL)
float4 main(float4 pos : SV_Position) : SV_Target0 { return fs_final(pos.xy, lire_uf()); }
#endif
#if defined(ETAPE_FS_AFFICHAGE)
float4 main(float4 pos : SV_Position) : SV_Target0 { return fs_affichage(pos.xy, AF[0], AF[1], AF[2]); }
#endif
