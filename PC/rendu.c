/* GaiaVoyage (Windows, Linux) — moteur de rendu : traduction de Sources/Rendu.swift sur sokol_gfx (Direct3D 11 sous
   Windows, OpenGL 4.3 sous Linux). Mêmes étapes, mêmes uniformes que sur le Mac ; les shaders (PC/shaders) sont la
   traduction de GaiaVoyage.metal, compilés au lancement.
   Différences (0.20) :
    - les étoiles et la passe finale sont calculées à 1 080 lignes au plus (niveau de qualité), puis une passe
      d'affichage agrandit l'image jusqu'à l'écran et y compose les textes (annonces, bandeau), nets à la
      définition de l'écran (sur le Mac : macOS agrandit, AppKit dessine le bandeau) ;
    - pas de lecture des compteurs du GPU (le Mac les lit pour sa barre de titre) : la part « brillante » reste à
      0,15, et les mesures de l'app ne donnent que les images par seconde ;
    - le tampon des étoiles faibles est remis à zéro par un petit calcul (le Mac : une copie « blit »). */
#include "gv.h"
#include "images.h"
#include "rendu.h"
#include "texte.h"
#include "shaders_gen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ECHELLE_VL 0.4
#define K0 2e-4
#define NIVEAU_MAX 15

/* ================================================================ uniformes (mêmes dispositions que les shaders) */
typedef struct {
    F4 pos, droite, haut, avant, posAv, droiteAv, hautAv, avantAv;
    F4 p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12;
    U4 n0, n1;
    F4 p13, p14, p15, p16;
    U4 n2;                  /* n2.z (Windows, Linux) : fils par rangée de la grille du tri ; n2.w (r36) : microsecondes depuis l'image d'avant */
    F4 p17, p18;
    F4 p19, bulles[4];            /* r23 : règles du jeu pour le complément ; 4 bulles les plus proches de la caméra */
} Uniformes;
typedef struct { F4 c, col, p, e, r, m, s, o1, o2; } DisqueU;
typedef struct {
    F4 p0, texte, p1, droite, haut, avant, pos, ha, tn0, tn1, tn2, tn3, tn4, fl0, fl1, fl2, fl3, cg0, cg1, cg2;
    F4 fl4, fl5, fl6, fl7;
    F4 fm0, fm1, fm2, fm3, fm4, fm5, fm6, fm7;
    F4 fn0, fn1, fn2, fn3, fn4, fn5, fn6, fn7;
    F4 cs0, cs1, cs2, cs3, cs4, cs5, cs6;
} UniformesFinal;
typedef char verif_u[sizeof(Uniformes) == 560 ? 1 : -1];
typedef char verif_uf[sizeof(UniformesFinal) == 752 ? 1 : -1];

/* ================================================================ programmes (shaders) et leurs liaisons
   Tampons de stockage : rang GLSL (binding) et registre HLSL (t en lecture, u en écriture), comme glsl.inc, hlsl.inc */
enum { R_ARGS, R_ACC, R_CAT, R_LUT, R_FDL, R_FEUILLES, R_SEL, R_COMP, R_RAYONS, R_TABLES, R_BRILL, R_AIGR, R_REFL,
       R_GAL, R_LUEURS, R_PARTS, R_GAZ, N_TAMPONS };
enum { X_HDR, X_NEB, X_VL, X_HA, X_CG, X_IMG, X_BRUIT, X_FIN, X_T0, X_T1, X_GAZ, N_TEX };
enum { E_PROCHE, E_LIN, E_VL, E_CG, E_IMG, E_BRUIT, N_ECH };
enum { V_ = SG_SHADERSTAGE_VERTEX, F_ = SG_SHADERSTAGE_FRAGMENT, C_ = SG_SHADERSTAGE_COMPUTE };
typedef struct { int etage; const char *nom; int nvec4, reg; } DBloc;
typedef struct { int etage, res, rw, gl, reg; } DTampon;
typedef struct { int etage, tex, reg, d3; const char *nom; int ech; } DTex;      /* ech : rang dans echant[] */
typedef struct { int etage, quel, reg; } DEch;
typedef struct {
    const char *nom, *vs, *fs, *cs;
    DBloc blocs[4]; DTampon tampons[12]; DTex tex[5]; DEch ech[4];
} DProg;

enum { P_RAZ, P_BORNER, P_EFFACER, P_COMPLEMENT, P_TRIER, P_CHAUD, P_CHAUD_TOTAL, P_GAL, P_LUEUR, P_ETOILE, P_AIGR,
       P_REFL, P_DISQUE, P_GAZ, P_NEB, P_FINAL, P_AFF, N_PROG };
#define U35(e) { e, "U", 35, 0 }
static const DProg PROGS[N_PROG] = {
    [P_RAZ] = { "raz", 0, 0, "RAZ", .tampons = { { C_, R_ARGS, 1, 0, 0 } } },
    [P_BORNER] = { "borner", 0, 0, "BORNER", { U35(C_) }, { { C_, R_ARGS, 1, 0, 0 } } },
    [P_EFFACER] = { "effacer", 0, 0, "EFFACER", { { C_, "EF", 1, 0 } }, { { C_, R_ACC, 1, 1, 1 } } },
    [P_COMPLEMENT] = { "complement", 0, 0, "COMPLEMENT", { U35(C_) },
        { { C_, R_ARGS, 1, 0, 0 }, { C_, R_FDL, 0, 4, 4 }, { C_, R_COMP, 1, 7, 2 } } },
    [P_TRIER] = { "trier", 0, 0, "TRIER", { U35(C_) },
        { { C_, R_ARGS, 1, 0, 0 }, { C_, R_ACC, 1, 1, 1 }, { C_, R_CAT, 0, 2, 2 }, { C_, R_LUT, 0, 3, 3 },
          { C_, R_FEUILLES, 0, 5, 5 }, { C_, R_SEL, 0, 6, 6 }, { C_, R_COMP, 0, 7, 7 }, { C_, R_RAYONS, 0, 8, 8 },
          { C_, R_TABLES, 0, 9, 9 }, { C_, R_BRILL, 1, 10, 3 }, { C_, R_AIGR, 1, 11, 4 }, { C_, R_REFL, 1, 12, 5 } },
        { { C_, X_NEB, 16, 0, "t_voile", 0 } }, { { C_, E_LIN, 0 } } },
    [P_CHAUD] = { "point_chaud", 0, 0, "POINT_CHAUD", { { C_, "UF", 47, 0 } }, { { C_, R_PARTS, 1, 2, 6 } } },
    [P_CHAUD_TOTAL] = { "point_chaud_total", 0, 0, "POINT_CHAUD_TOTAL", { { C_, "UF", 47, 0 } }, { { C_, R_PARTS, 1, 2, 6 } } },
    [P_GAL] = { "galaxies", "VS_GALAXIE", "FS_TACHE", 0, { U35(V_) }, { { V_, R_LUT, 0, 3, 3 }, { V_, R_GAL, 0, 13, 13 } },
        { { V_, X_NEB, 16, 0, "t_voile", 0 } }, { { V_, E_LIN, 0 } } },
    [P_LUEUR] = { "lueurs", "VS_LUEUR", "FS_TACHE", 0, { U35(V_) }, { { V_, R_LUT, 0, 3, 3 }, { V_, R_LUEURS, 0, 13, 13 } },
        { { V_, X_NEB, 16, 0, "t_voile", 0 } }, { { V_, E_LIN, 0 } } },
    [P_ETOILE] = { "etoiles", "VS_ETOILE", "FS_TACHE", 0, { U35(V_) }, { { V_, R_LUT, 0, 3, 3 }, { V_, R_BRILL, 0, 13, 13 } },
        { { V_, X_NEB, 16, 0, "t_voile", 0 } }, { { V_, E_LIN, 0 } } },
    [P_AIGR] = { "aigrettes", "VS_AIGRETTE", "FS_TACHE", 0, { U35(V_) }, { { V_, R_LUT, 0, 3, 3 }, { V_, R_AIGR, 0, 13, 13 } },
        { { V_, X_NEB, 16, 0, "t_voile", 0 } }, { { V_, E_LIN, 0 } } },
    [P_REFL] = { "reflets", "VS_REFLET", "FS_REFLET", 0, { U35(V_) }, { { V_, R_LUT, 0, 3, 3 }, { V_, R_REFL, 0, 13, 13 } },
        { { V_, X_NEB, 16, 0, "t_voile", 0 } }, { { V_, E_LIN, 0 } } },
    [P_DISQUE] = { "disque", "VS_DISQUE", "FS_DISQUE", 0,
        { U35(V_), { V_, "DQ", 9, 1 }, U35(F_), { F_, "DQ", 9, 1 } } },
    [P_GAZ] = { "gaz", "VS_GAZ", "FS_GAZ", 0, { U35(V_) }, { { V_, R_GAZ, 0, 13, 13 } },
        { { F_, X_GAZ, 16, 0, "t_gaz", 0 } }, { { F_, E_IMG, 0 } } },
    [P_NEB] = { "nebuleuse", "VS_ECRAN", "FS_NEBULEUSE", 0, { U35(F_), { F_, "NB", 12, 1 } }, { { 0 } },
        { { F_, X_IMG, 16, 0, "t_img", 0 }, { F_, X_BRUIT, 17, 1, "t_bruit", 1 } },
        { { F_, E_IMG, 0 }, { F_, E_BRUIT, 1 } } },
    [P_FINAL] = { "final", "VS_ECRAN", "FS_FINAL", 0, { { F_, "UF", 47, 0 } },
        { { F_, R_ACC, 0, 1, 1 }, { F_, R_PARTS, 0, 2, 2 } },
        { { F_, X_HDR, 16, 0, "t_hdr", 0 }, { F_, X_NEB, 17, 0, "t_neb", 1 }, { F_, X_VL, 18, 0, "t_vl", 2 },
          { F_, X_HA, 19, 0, "t_ha", 2 }, { F_, X_CG, 20, 0, "t_cg", 3 } },
        { { F_, E_PROCHE, 0 }, { F_, E_LIN, 1 }, { F_, E_VL, 2 }, { F_, E_CG, 3 } } },
    [P_AFF] = { "affichage", "VS_AFFICHAGE", "FS_AFFICHAGE", 0, { { F_, "AF", 3, 0 } }, { { 0 } },
        { { F_, X_FIN, 16, 0, "t_image", 0 }, { F_, X_T0, 17, 0, "t_texte0", 1 }, { F_, X_T1, 18, 0, "t_texte1", 1 } },
        { { F_, E_LIN, 0 }, { F_, E_PROCHE, 1 } } },
};

/* ================================================================ état */
static struct {
    char dossier[1024], gpu[256];
    int app, journalSuivi;
    Reglages r;
    Jeu jeu;                      /* r23 : le jeu de données ouvert (jeu.c) et ses règles */
    Ciel ciel;
    Nebuleuses nebs; int avecNebs;
    Gaz gaz; int avecGaz, gazCalques; float *gazCPU;    /* r34 ; calques par tache : 1 (TEST, MINIMAL), 2 (MEDIUM), 3 (ENORME) */
    Destination *dest; int ndest;
    Voyage v;
    double puissance;
    int niveau, niveauQualite;
    /* temps */
    double debut, tPrec, tTexte, finMessage, tCompteur, tJournal, tFichiers, tBandeau;
    int compteur; double ips;
    uint32_t image;
    Camera camPrec; int aCamPrec;
    int enPause, texteVisible, aideVisible;
    char message[160];
    float coupure;
    int capaciteTaches, dernierTrou;
    Regulateur g;                 /* r40 : niveau (-1 à 9 ; niveauQualite : le même, 0 au moins) et plafond d'étoiles, réglés d'après les images par seconde */
    double hz;                    /* r39 : rythme de l'écran (0 : inconnu) */
    int lignesCalculees, nLues;
    long datesFichiers[3];
    /* choix des feuilles */
    int32_t *idx; float *mLim0; uint32_t *selCPU; float *lueursCPU;
    /* GPU */
    sg_buffer tampon[N_TAMPONS]; sg_view vt[N_TAMPONS];
    sg_image img[N_TEX]; sg_view vx[N_TEX];
    sg_image noir, vide, videRG; sg_view vNoir, vVide, vVideRG;
    sg_image *imNebs; sg_view *vxNebs;
    sg_sampler ech[N_ECH];
    sg_shader shd[N_PROG]; sg_pipeline pip[N_PROG];
    sg_view caHdr, caNeb, caFin;          /* cibles de rendu */
    int W, H, hn, wn;
    int vlL, haL;                          /* largeurs des textures de la Voie lactée et du voile H-alpha (0 : absentes) */
    int avecCentre; float cgH1[3], cgH2[3], cgC[3]; double cgTexel;
    /* textes */
    Calque cAnn, cBan; int t0w, t0h, t1w, t1h;
    char cleAnnonces[2048], cleBandeau[2048];
    int verLisse;
} S;

static const Niveau *qualite(void) { return &NIVEAUX[S.niveauQualite]; }

/* ================================================================ journal */
static void journal(const char *format, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void journal(const char *format, ...) {
    char l[2048];
    va_list a;
    va_start(a, format);
    vsnprintf(l, sizeof l, format, a);
    va_end(a);
    pf_journal(l);
}

static void journal_sokol(const char *tag, uint32_t niveau, uint32_t id, const char *msg, uint32_t ligne,
                          const char *fichier, void *u) {
    (void)tag; (void)fichier; (void)u;
    if (niveau > 2) return;                     /* informations : rien */
    journal("sokol_gfx %s %u (ligne %u) : %s", niveau == 0 ? "panique" : niveau == 1 ? "erreur" : "attention", id, ligne,
            msg ? msg : "-");
}

/* ================================================================ assemblage des shaders (voir commun.inc) */
static const char *chercher(const char *s, const char *marque) {
    const char *p = s;
    size_t n = strlen(marque);
    while ((p = strstr(p, marque)) != 0) {
        if ((p == s || p[-1] == '\n') && (p[n] == '\n' || p[n] == '\r')) return p;
        p += n;
    }
    return 0;
}

const char *rendu_glsl = "#version 430\n";              /* linux.c le change pour les pilotes en OpenGL 4.2 (r28) */

static char *assembler(const char *etape) {
    int gl = sg_query_backend() == SG_BACKEND_GLCORE;
    const char *env = gl ? SRC_GLSL : SRC_HLSL, *com = SRC_COMMUN;
    const char *w1 = chercher(env, "@@TYPES@@"), *w2 = chercher(env, "@@SUITE@@"), *c1 = chercher(com, "@@SUITE@@");
    if (!w1 || !w2 || !c1) return 0;
    char tete[256];
    snprintf(tete, sizeof tete, "%s#define ETAPE_%s 1\n", gl ? rendu_glsl : "", etape);
    size_t n = strlen(tete) + strlen(env) + strlen(com) + 16;
    char *s = malloc(n);
    if (!s) return 0;
    size_t lt = strlen("@@TYPES@@"), ls = strlen("@@SUITE@@");
    snprintf(s, n, "%s%.*s%.*s%.*s%s%s", tete, (int)(w1 - env), env, (int)(c1 - com), com,
             (int)(w2 - (w1 + lt)), w1 + lt, c1 + ls, w2 + ls);
    return s;
}

/* en cas d'échec : la source assemblée est gardée à côté du journal (pour la recherche de l'erreur) */
static void garder_source(const char *etape, const char *s) {
    char c[1200];
    snprintf(c, sizeof c, "%s/erreur_shader_%s.txt", S.dossier, etape);
    FILE *f = fopen(c, "wb");
    if (!f) return;
    int ligne = 1;
    for (const char *p = s; *p; ) {                     /* numéros de ligne : ceux des messages du compilateur */
        const char *q = strchr(p, '\n');
        size_t l = q ? (size_t)(q - p) : strlen(p);
        fprintf(f, "%5d  %.*s\n", ligne++, (int)l, p);
        p += l + (q ? 1 : 0);
    }
    fclose(f);
    journal("source du shader %s gardee dans %s", etape, c);
}

/* ---- codes objets des shaders Direct3D 11, gardés d'un lancement à l'autre (shaders_d3d11.bin) :
   « GVSC », puis des entrées (clé 64 bits : empreinte de la cible et de la source ; taille 32 bits ; octets) */
void *(*rendu_hlsl)(const char *source, const char *cible, size_t *n) = 0;
static uint8_t *cache; static size_t tailleCache, placeCache; static int cacheModifie;

static uint64_t empreinte(const char *a, const char *b) {
    uint64_t h = 1469598103934665603ull;
    for (const char *p = a; *p; p++) h = (h ^ (uint8_t)*p) * 1099511628211ull;
    for (const char *p = b; *p; p++) h = (h ^ (uint8_t)*p) * 1099511628211ull;
    return h;
}

static void cache_lire(void) {
    char c[1200];
    snprintf(c, sizeof c, "%s/shaders_d3d11.bin", S.dossier);
    FILE *f = fopen(c, "rb");
    tailleCache = 0;
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > 4 && n < (64 << 20)) {
        cache = malloc((size_t)n); placeCache = (size_t)n;
        if (cache && fread(cache, 1, (size_t)n, f) == (size_t)n && memcmp(cache, "GVSC", 4) == 0) tailleCache = (size_t)n;
    }
    fclose(f);
}

static const uint8_t *cache_chercher(uint64_t cle, size_t *n) {
    size_t o = 4;
    while (o + 12 <= tailleCache) {
        uint64_t k; uint32_t t;
        memcpy(&k, cache + o, 8); memcpy(&t, cache + o + 8, 4);
        if (o + 12 + t > tailleCache) break;
        if (k == cle) { *n = t; return cache + o + 12; }
        o += 12 + t;
    }
    return 0;
}

static void cache_ajouter(uint64_t cle, const void *p, size_t n) {
    if (tailleCache == 0) tailleCache = 4;
    if (tailleCache + 12 + n > placeCache) {
        size_t place = 2 * (tailleCache + 12 + n);
        uint8_t *t = realloc(cache, place);
        if (!t) return;
        cache = t; placeCache = place;
    }
    memcpy(cache, "GVSC", 4);
    uint32_t t = (uint32_t)n;
    memcpy(cache + tailleCache, &cle, 8); memcpy(cache + tailleCache + 8, &t, 4);
    memcpy(cache + tailleCache + 12, p, n);
    tailleCache += 12 + n;
    cacheModifie = 1;
}

static void cache_ecrire(void) {
    if (cacheModifie) {
        char c[1200];
        snprintf(c, sizeof c, "%s/shaders_d3d11.bin", S.dossier);
        FILE *f = fopen(c, "wb");
        if (f) { fwrite(cache, 1, tailleCache, f); fclose(f); }
    }
    free(cache); cache = 0; tailleCache = placeCache = 0; cacheModifie = 0;
}

static sg_shader faire_programme(int k) {
    const DProg *p = &PROGS[k];
    int gl = sg_query_backend() == SG_BACKEND_GLCORE;
    sg_shader_desc d;
    memset(&d, 0, sizeof d);
    d.label = p->nom;
    char *src[3] = { 0, 0, 0 };
    void *code[3] = { 0, 0, 0 };                     /* codes objets Direct3D 11 (copies, libérées plus bas) */
    const char *etapes[3] = { p->vs, p->fs, p->cs };
    sg_shader_function *fn[3] = { &d.vertex_func, &d.fragment_func, &d.compute_func };
    const char *cibles[3] = { "vs_5_0", "ps_5_0", "cs_5_0" };
    for (int i = 0; i < 3; i++) {
        if (!etapes[i]) continue;
        src[i] = assembler(etapes[i]);
        if (!src[i]) { journal("shader %s : assemblage impossible", etapes[i]); return (sg_shader){ 0 }; }
        fn[i]->source = src[i];
        fn[i]->entry = "main";
        if (!gl) {
            fn[i]->d3d11_target = cibles[i];
            uint64_t cle = empreinte(cibles[i], src[i]);
            size_t n = 0;
            const uint8_t *c = cache_chercher(cle, &n);
            if (c && (code[i] = malloc(n)) != 0) memcpy(code[i], c, n);
            else if (rendu_hlsl && (code[i] = rendu_hlsl(src[i], cibles[i], &n)) != 0) cache_ajouter(cle, code[i], n);
            if (code[i]) { fn[i]->bytecode = (sg_range){ code[i], n }; fn[i]->source = 0; }   /* compilé une fois */
        }
    }
    for (int i = 0; i < 4 && p->blocs[i].nom; i++) {
        sg_shader_uniform_block *b = &d.uniform_blocks[i];
        b->stage = (sg_shader_stage)p->blocs[i].etage;
        b->size = (uint32_t)(16 * p->blocs[i].nvec4);
        b->hlsl_register_b_n = (uint8_t)p->blocs[i].reg;
        b->layout = SG_UNIFORMLAYOUT_STD140;
        b->glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT4;
        b->glsl_uniforms[0].array_count = (uint16_t)p->blocs[i].nvec4;
        b->glsl_uniforms[0].glsl_name = p->blocs[i].nom;
    }
    int v = 0;
    for (int i = 0; i < 12 && p->tampons[i].etage; i++, v++) {
        sg_shader_storage_buffer_view *t = &d.views[v].storage_buffer;
        t->stage = (sg_shader_stage)p->tampons[i].etage;
        t->readonly = !p->tampons[i].rw;
        t->glsl_binding_n = (uint8_t)p->tampons[i].gl;
        if (p->tampons[i].rw) t->hlsl_register_u_n = (uint8_t)p->tampons[i].reg;
        else t->hlsl_register_t_n = (uint8_t)p->tampons[i].reg;
    }
    int premiereTex = v;
    for (int i = 0; i < 5 && p->tex[i].etage; i++, v++) {
        sg_shader_texture_view *t = &d.views[v].texture;
        t->stage = (sg_shader_stage)p->tex[i].etage;
        t->image_type = p->tex[i].d3 ? SG_IMAGETYPE_3D : SG_IMAGETYPE_2D;
        t->sample_type = SG_IMAGESAMPLETYPE_FLOAT;
        t->hlsl_register_t_n = (uint8_t)p->tex[i].reg;
        sg_shader_texture_sampler_pair *q = &d.texture_sampler_pairs[i];
        q->stage = t->stage;
        q->view_slot = (uint8_t)v;
        q->sampler_slot = (uint8_t)p->tex[i].ech;
        q->glsl_name = p->tex[i].nom;
    }
    (void)premiereTex;
    for (int i = 0; i < 4 && p->ech[i].etage; i++) {
        d.samplers[i].stage = (sg_shader_stage)p->ech[i].etage;
        d.samplers[i].sampler_type = SG_SAMPLERTYPE_FILTERING;
        d.samplers[i].hlsl_register_s_n = (uint8_t)p->ech[i].reg;
    }
    double t0 = pf_secondes();
    sg_shader s = sg_make_shader(&d);
    int ok = sg_query_shader_state(s) == SG_RESOURCESTATE_VALID;
    if (!ok) {
        journal("shader %s : echec de la compilation (message de sokol_gfx juste au-dessus)", p->nom);
        for (int i = 0; i < 3; i++) if (src[i]) garder_source(etapes[i], src[i]);
    } else if (pf_secondes() - t0 > 0.5) {
        journal("shader %s compile en %.1f s", p->nom, pf_secondes() - t0);
    }
    for (int i = 0; i < 3; i++) { free(src[i]); free(code[i]); }
    return ok ? s : (sg_shader){ 0 };
}

/* liaisons d'un programme avec les ressources du moment (même ordre que faire_programme) */
static sg_bindings lier(int k) {
    const DProg *p = &PROGS[k];
    sg_bindings b;
    memset(&b, 0, sizeof b);
    int v = 0;
    for (int i = 0; i < 12 && p->tampons[i].etage; i++, v++) b.views[v] = S.vt[p->tampons[i].res];
    for (int i = 0; i < 5 && p->tex[i].etage; i++, v++) b.views[v] = S.vx[p->tex[i].tex];
    for (int i = 0; i < 4 && p->ech[i].etage; i++) b.samplers[i] = S.ech[p->ech[i].quel];
    return b;
}

static void lier_appliquer(int k) {
    const DProg *p = &PROGS[k];
    if (!p->tampons[0].etage && !p->tex[0].etage) return;    /* rien à lier (disque) : sokol refuse une liaison vide */
    sg_bindings b = lier(k);
    sg_apply_bindings(&b);
}

static sg_pipeline faire_pipeline(int k, sg_pixel_format format, int melange, sg_primitive_type prim) {
    sg_pipeline_desc d;
    memset(&d, 0, sizeof d);
    d.shader = S.shd[k];
    d.label = PROGS[k].nom;
    if (PROGS[k].cs) { d.compute = true; return sg_make_pipeline(&d); }
    d.primitive_type = prim;
    d.colors[0].pixel_format = format;
    d.depth.pixel_format = SG_PIXELFORMAT_NONE;
    if (melange) {                                   /* 1 : la lumière s'additionne ; 2 : globe d'étoile (devant) */
        sg_blend_state *m = &d.colors[0].blend;
        m->enabled = true;
        m->src_factor_rgb = SG_BLENDFACTOR_ONE; m->src_factor_alpha = SG_BLENDFACTOR_ONE;
        m->dst_factor_rgb = melange == 2 ? SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA : SG_BLENDFACTOR_ONE;
        m->dst_factor_alpha = m->dst_factor_rgb;
        m->op_rgb = SG_BLENDOP_ADD; m->op_alpha = SG_BLENDOP_ADD;
    }
    d.color_count = 1;
    return sg_make_pipeline(&d);
}

/* ================================================================ ressources du GPU */
static sg_buffer tampon_gpu(const void *donnees, size_t taille, int indirect, int transitoire, const char *nom) {
    sg_buffer_desc d;
    memset(&d, 0, sizeof d);
    d.size = taille;
    d.usage.storage_buffer = true;
    d.usage.indirect_buffer = indirect != 0;
    d.label = nom;
    void *zero = 0;
    if (transitoire) d.usage.write_transient = true;
    else if (donnees) d.data = (sg_range){ donnees, taille };
    else { zero = calloc(1, taille); d.data = (sg_range){ zero, taille }; }
    sg_buffer b = (transitoire || donnees || zero) ? sg_make_buffer(&d) : (sg_buffer){ 0 };
    free(zero);
    return b;
}

static sg_view vue_tampon(sg_buffer b) {
    sg_view_desc d;
    memset(&d, 0, sizeof d);
    d.storage_buffer.buffer = b;
    return sg_make_view(&d);
}

static sg_image image_gpu(int w, int h, int prof, sg_pixel_format f, int nmips, const void *donnees, size_t taille,
                          int cible, const char *nom) {
    sg_image_desc d;
    memset(&d, 0, sizeof d);
    d.type = prof > 1 ? SG_IMAGETYPE_3D : SG_IMAGETYPE_2D;
    d.width = w; d.height = h; d.num_slices = prof > 1 ? prof : 1;
    d.num_mipmaps = nmips > 0 ? nmips : 1;
    d.pixel_format = f;
    d.label = nom;
    if (cible) d.usage.color_attachment = true;
    else d.data = (sg_range){ donnees, taille };
    return sg_make_image(&d);
}

static sg_view vue_texture(sg_image i) {
    sg_view_desc d;
    memset(&d, 0, sizeof d);
    d.texture.image = i;
    return sg_make_view(&d);
}

static sg_view vue_cible(sg_image i) {
    sg_view_desc d;
    memset(&d, 0, sizeof d);
    d.color_attachment.image = i;
    return sg_make_view(&d);
}

static sg_sampler echantillonneur(sg_filter filtre, sg_filter mip, sg_wrap u, sg_wrap v, sg_wrap w) {
    sg_sampler_desc d;
    memset(&d, 0, sizeof d);
    d.min_filter = filtre; d.mag_filter = filtre; d.mipmap_filter = mip;
    d.wrap_u = u; d.wrap_v = v; d.wrap_w = w;
    d.border_color = SG_BORDERCOLOR_TRANSPARENT_BLACK;
    return sg_make_sampler(&d);
}

static void detruire_image(sg_image *i, sg_view *v, sg_view *c) {
    if (v && v->id) { sg_destroy_view(*v); v->id = 0; }
    if (c && c->id) { sg_destroy_view(*c); c->id = 0; }
    if (i->id) { sg_destroy_image(*i); i->id = 0; }
}

/* ================================================================ chemins et fichiers */
static void chemin(char *c, size_t n, const char *nom) { snprintf(c, n, "%s/%s", S.dossier, nom); }

static void dates(long d[3]) {
    const char *noms[3] = { "reglages.txt", "destinations.txt", "langues.txt" };
    char c[1200];
    for (int i = 0; i < 3; i++) { chemin(c, sizeof c, noms[i]); d[i] = pf_date_fichier(c); }
}

/* 0.12 : chaque étoile de destinations.txt posée exactement sur son point du catalogue (voir Rendu.surCatalogue).
   Le catalogue n'est plus en mémoire après l'envoi au GPU : il est relu le temps de la recherche. */
static void sur_catalogue(Destination *d, int n) {
    int relu = 0;
    if (!S.ciel.bloc) {
        Ciel t;
        size_t tc;
        uint8_t *dc = jeu_lire(&S.jeu, "ciel", "ciel-5", &tc);
        if (ciel_ouvrir(&t, dc, tc) != 0) return;
        S.ciel.bloc = t.bloc; S.ciel.etoiles = t.etoiles; S.ciel.rayons = t.rayons;
        free(t.centres); free(t.centresEtoiles); free(t.rayonsFeuilles); free(t.dispersions); free(t.nombres);
        free(t.debuts); free(t.diffuses); free(t.tables); free(t.lumieres); free(t.couleursLueur); free(t.centresF);
        free(t.demiCotes); free(t.galaxies);
        relu = 1;
    }
    for (int i = 0; i < n; i++) {
        Destination *e = &d[i];
        int serree = 0;
        for (int k = 0; k < e->ncomp; k++) serree |= e->comp[k].serree;
        double M = serree ? mv_ensemble(e) : e->mv;
        V3 p; uint32_t mot; double Mc;
        if (strcmp(e->type, "etoile") == 0 && e->rayon > 0 && e->mv < 50 && e->distanceAL > 0
            && ciel_jumeau(&S.ciel, e->centre, M, 0.05, 1.3, &p, &mot, &Mc)) {
            e->centre = p; e->motCatalogue = mot; e->mCatalogue = Mc;
        }
    }
    if (relu) ciel_liberer_fichier(&S.ciel);
}

static int lire_destinations(Destination **d) {
    char c[1200];
    chemin(c, sizeof c, "destinations.txt");
    int n = destinations_lire(c, S.r.champ, S.r.tailleEtoiles, d);
    if (n > 0) sur_catalogue(*d, n);
    return n;
}

static void annoncer(const char *m) {
    snprintf(S.message, sizeof S.message, "%s", m);
    S.finMessage = pf_secondes() + 2.5;
    S.tTexte = 0;
}

void rendu_annoncer(const char *m) { annoncer(L(m)); S.finMessage += 12; }      /* r29 : un avertissement, 15 s */

static void relire(void) {
    char c[1200];
    dates(S.datesFichiers);
    chemin(c, sizeof c, "reglages.txt"); reglages_defaut(&S.r); reglages_lire(&S.r, c);
    chemin(c, sizeof c, "langues.txt"); langue_charger(c);
    langue_choisir(S.r.langue);
    S.niveau = (int)borne(floor(S.r.luminosite + 0.5), 0, NIVEAU_MAX);
    S.v.r = S.r;
    Destination *d = 0;
    int n = lire_destinations(&d);
    if (n > 0 && n != S.v.ndest) {
        voyage_liberer(&S.v);
        free(S.dest);
        S.dest = d; S.ndest = n;
        voyage_creer(&S.v, S.dest, S.ndest, &S.r);
    } else if (n > 0) {
        memcpy(S.dest, d, (size_t)n * sizeof *d);          /* mêmes destinations : distances de vue peut-être changées */
        free(d);
    } else free(d);
    if (S.r.qualite >= 1) { regul_depart(&S.g, (int)floor(S.r.qualite + 0.5) - 1, 1e30, 0); S.niveauQualite = S.g.niveau < 0 ? 0 : S.g.niveau; }
    S.cleBandeau[0] = 0;
}

/* r23 : plafond d'images par seconde : celui du jeu de données (TEST : aucun, MINIMAL : 60, MEDIUM et ENORME : 30),
   sauf si reglages.txt en donne un (images_par_seconde > 0) */
static double cadence(void) {
    return S.r.imagesParSeconde > 0 ? S.r.imagesParSeconde : cadence_ecran(cadence_classe(S.g.niveau), S.hz);
}

/* ================================================================ création */
static void charger_textures(void) {
    int w, h;
    size_t td;
    /* Voie lactée (PNG : le WebP du Mac n'est pas lu ici), voile H-alpha (canal rouge), centre galactique */
    uint8_t *d = jeu_lire(&S.jeu, "voie_lactee_png", "png", &td);
    uint8_t *px = d ? image_decoder(d, td, &w, &h) : 0;
    free(d);
    if (px) {
        int nm; size_t t;
        uint8_t *m = image_mips_rgba8(px, w, h, 0, &nm, &t);
        if (m) { S.img[X_VL] = image_gpu(w, h, 1, SG_PIXELFORMAT_RGBA8, nm, m, t, 0, "voie lactee"); S.vlL = w; }
        free(m); free(px);
    }
    for (int k = 0; k < 2; k++) {
        d = k == 0 ? jeu_lire(&S.jeu, "halpha", "png", &td) : jeu_lire(&S.jeu, "centre_galactique", "jpeg", &td);
        px = d ? image_decoder(d, td, &w, &h) : 0;
        free(d);
        if (!px) continue;
        for (int i = 0; i < w * h; i++) px[i] = px[4 * i];
        int nm; size_t t;
        uint8_t *m = image_mips_r8(px, w, h, &nm, &t);
        if (m) {
            S.img[k == 0 ? X_HA : X_CG] = image_gpu(w, h, 1, SG_PIXELFORMAT_R8, nm, m, t, 0, k == 0 ? "halpha" : "centre");
            if (k == 0) S.haL = w;
        }
        free(m); free(px);
    }
    /* projection du centre galactique (entrée centre_galactique_txt : h1, h2, c, texel) */
    d = S.img[X_CG].id ? jeu_lire(&S.jeu, "centre_galactique_txt", "texte", &td) : 0;
    int lus = 0;
    for (size_t i = 0; d && i < td; ) {
        char l[512];
        size_t n = 0;
        while (i < td && d[i] != '\n') { if (n < sizeof l - 1) l[n++] = (char)d[i]; i++; }
        i++;
        l[n] = 0;
        if (l[0] == '#') continue;
        float a, b, e;
        double t;
        if (sscanf(l, " h1 = %f %f %f", &a, &b, &e) == 3) { S.cgH1[0] = a; S.cgH1[1] = b; S.cgH1[2] = e; lus |= 1; }
        else if (sscanf(l, " h2 = %f %f %f", &a, &b, &e) == 3) { S.cgH2[0] = a; S.cgH2[1] = b; S.cgH2[2] = e; lus |= 2; }
        else if (sscanf(l, " c = %f %f %f", &a, &b, &e) == 3) { S.cgC[0] = a; S.cgC[1] = b; S.cgC[2] = e; lus |= 4; }
        else if (sscanf(l, " texel = %lf", &t) == 1 && t > 0) { S.cgTexel = t; lus |= 8; }
    }
    free(d);
    S.avecCentre = lus == 15;
    for (int i = X_VL; i <= X_CG; i++) if (S.img[i].id) S.vx[i] = vue_texture(S.img[i]);
}

int rendu_creer(const sg_environment *env, const char *gpu, int app, int journal_suivi, int jeu) {
    memset(&S, 0, sizeof S);
    snprintf(S.dossier, sizeof S.dossier, "%s", pf_dossier());
    snprintf(S.gpu, sizeof S.gpu, "%s", gpu ? gpu : "?");
    S.app = app; S.journalSuivi = journal_suivi;
    S.texteVisible = 1; S.dernierTrou = -1;
    alea_graine((uint64_t)time(0) * 2654435761u ^ (uint64_t)(pf_secondes() * 1e6));
    char c[1200];
    chemin(c, sizeof c, "reglages.txt"); reglages_defaut(&S.r); reglages_lire(&S.r, c);
    chemin(c, sizeof c, "langues.txt"); langue_charger(c);
    langue_choisir(S.r.langue);
    S.niveau = (int)borne(floor(S.r.luminosite + 0.5), 0, NIVEAU_MAX);
    dates(S.datesFichiers);

    /* sokol_gfx */
    sg_desc d;
    memset(&d, 0, sizeof d);
    d.environment = *env;
    d.logger.func = journal_sokol;
    d.uniform_buffer_size = 1 << 20;
    sg_setup(&d);
    if (!sg_isvalid()) { journal("sokol_gfx n'a pas demarre"); return SORTIE_GRAPHIQUE; }
    if (!sg_query_features().compute) { journal("calcul sur le GPU indisponible (OpenGL 4.3 ou Direct3D 11 requis)"); return SORTIE_GRAPHIQUE; }

    /* jeu de données (r23) : celui choisi dans la fenêtre de choix, sinon selon le niveau de qualité de départ */
    S.puissance = puissance_estimee(S.gpu);
    double plafondAppris, halosAppris;
    int appris = pf_lire_niveau(S.gpu, &plafondAppris, &halosAppris);
    if (S.r.qualite >= 1) regul_depart(&S.g, (int)floor(S.r.qualite + 0.5) - 1, 1e30, 0);    /* niveau fixe : tout son plafond d'étoiles, tous ses halos */
    else if (appris >= -1) regul_depart(&S.g, appris, plafondAppris, halosAppris);
    else regul_depart(&S.g, niveau_depart(S.puissance), 0, 1);
    S.niveauQualite = S.g.niveau < 0 ? 0 : S.g.niveau;
    JeuVu vus[JEUX_N];
    jeux_chercher(S.dossier, vus);
    for (int i = 0; i < JEUX_N; i++)
        if (vus[i].etat > 1) journal("%s.dataset refuse (etat %d : 2 abime ou incomplet, 3 trop ancien, 4 sans catalogue)", JEUX_NOMS[i], vus[i].etat);
    if (jeu < 0 || jeu >= JEUX_N || vus[jeu].etat != 0) jeu = jeu_automatique(vus, S.niveauQualite);
    if (jeu < 0) {
        journal("aucun jeu de donnees lisible a cote du programme (%s) : telecharger MINIMAL.dataset ou MEDIUM.dataset "
                "(github.com/alollini/espacelollini-gaia-voyage-dev, Releases) et le poser dans ce dossier", S.dossier);
        return SORTIE_DONNEES;
    }
    snprintf(c, sizeof c, "%s/%s.dataset", S.dossier, JEUX_NOMS[jeu]);
    if (jeu_ouvrir(&S.jeu, c) != 0) { journal("%s : illisible", c); return SORTIE_DONNEES; }
    /* catalogue */
    size_t td;
    uint8_t *dj = jeu_lire(&S.jeu, "ciel", "ciel-5", &td);
    int e = ciel_ouvrir(&S.ciel, dj, td);
    if (e) {
        journal("%s : catalogue illisible (erreur %d ; 1 = entree abimee, a telecharger de nouveau)", c, e);
        return SORTIE_DONNEES;
    }
    dj = jeu_lire(&S.jeu, "nebuleuses", "neb-3", &td);
    S.avecNebs = dj && nebuleuses_lire(&S.nebs, dj, td) == 0;
    char cg[1100];
    chemin(cg, sizeof cg, "Donnees/nebules.bin");
    S.gazCPU = malloc(GAZ_MAX * GAZ_F * 4);
    int eg = gaz_lire(&S.gaz, cg);
    S.avecGaz = eg == 0 && S.gazCPU; S.gazCalques = jeu > 1 ? jeu : 1;
    if (eg) journal("Donnees/nebules.bin illisible (%d) : nebuleuses en volume, comme avant la r34", eg);
    char pl[64] = "pas de plafond d'images";
    if (cadence() > 0) snprintf(pl, sizeof pl, "%s%.0f images/s au plus", S.r.imagesParSeconde > 0 ? "reglage : " : "", cadence());
    journal("# GaiaVoyage %s - %s, puissance estimee %.2f, niveau de depart %d, jeu %s (revision %d, %.0f Mo) : %d etoiles, "
            "%d nebuleuses ; %s ; halos %s", GV_VERSION_PC, S.gpu, S.puissance, S.g.niveau + 1, S.jeu.nom,
            S.jeu.revision, S.jeu.mo, S.ciel.ne, S.avecNebs ? S.nebs.n : 0, pl,
            S.r.halosJeu > 0 ? "selon le jeu" : "pour toutes les etoiles (halos_jeu = 0)");

    /* programmes */
    if (sg_query_backend() == SG_BACKEND_D3D11) cache_lire();
    for (int k = 0; k < N_PROG; k++) {
        S.shd[k] = faire_programme(k);
        if (!S.shd[k].id) { cache_ecrire(); return SORTIE_SHADERS; }
    }
    cache_ecrire();
    sg_pixel_format ecran = env->defaults.color_format ? env->defaults.color_format : SG_PIXELFORMAT_RGBA8;
    for (int k = 0; k < N_PROG; k++) {
        int melange = (k >= P_GAL && k <= P_REFL) || k == P_NEB ? 1 : k == P_DISQUE || k == P_GAZ ? 2 : 0;
        sg_pixel_format f = k == P_FINAL ? SG_PIXELFORMAT_RGBA8 : k == P_AFF ? ecran : SG_PIXELFORMAT_RGBA16F;
        sg_primitive_type prim = (k >= P_GAL && k <= P_GAZ) ? SG_PRIMITIVETYPE_TRIANGLE_STRIP : SG_PRIMITIVETYPE_TRIANGLES;
        S.pip[k] = faire_pipeline(k, f, melange, prim);
        if (sg_query_pipeline_state(S.pip[k]) != SG_RESOURCESTATE_VALID) {
            journal("pipeline %s refuse", PROGS[k].nom);
            return SORTIE_SHADERS;
        }
    }

    /* destinations (sur le catalogue tant qu'il est en mémoire), puis tampons du GPU */
    Destination *dd = 0;
    S.ndest = lire_destinations(&dd);
    S.dest = dd;
    voyage_creer(&S.v, S.dest, S.ndest, &S.r);
    Ciel *ci = &S.ciel;
    double tm = S.r.tachesMax;
    S.capaciteTaches = (int)borne(isfinite(tm) ? tm : 4e5, 1e4, 4e6);
    S.tampon[R_ARGS] = tampon_gpu(0, 80, 1, 0, "compteurs");
    S.tampon[R_CAT] = tampon_gpu(ci->etoiles, (size_t)ci->ne * 8, 0, 0, "etoiles");
    S.tampon[R_LUT] = tampon_gpu(ci->lut, 4096, 0, 0, "couleurs");
    S.tampon[R_FDL] = tampon_gpu(ci->fdl, 1024, 0, 0, "fonction de luminosite");
    S.tampon[R_FEUILLES] = tampon_gpu(ci->feuillesGPU, (size_t)ci->nf * 32, 0, 0, "feuilles");
    S.tampon[R_SEL] = tampon_gpu(0, (size_t)ci->nf * 8, 0, 1, "selection");
    S.tampon[R_COMP] = tampon_gpu(0, (size_t)MAX_COMPLEMENT * 16, 0, 0, "complement");
    S.tampon[R_RAYONS] = tampon_gpu(ci->rayons, 32768, 0, 0, "rayons");
    S.tampon[R_TABLES] = tampon_gpu(ci->tablesGPU, (size_t)ci->nf * 64, 0, 0, "tables");
    S.tampon[R_BRILL] = tampon_gpu(0, (size_t)S.capaciteTaches * 16, 0, 0, "brillantes");
    S.tampon[R_AIGR] = tampon_gpu(0, 4096 * 16, 0, 0, "aigrettes");
    S.tampon[R_REFL] = tampon_gpu(0, 65 * 16, 0, 0, "reflets");            /* r36 : 64, puis leur seuil */
    S.tampon[R_GAL] = tampon_gpu(ci->galaxies, (size_t)(ci->ng > 0 ? ci->ng : 1) * 48, 0, 0, "galaxies");
    S.tampon[R_LUEURS] = tampon_gpu(0, (size_t)ci->nf * 32, 0, 1, "lueurs");
    S.tampon[R_PARTS] = tampon_gpu(0, 65 * 16, 0, 0, "point chaud");
    S.tampon[R_GAZ] = tampon_gpu(0, GAZ_MAX * GAZ_F * 4, 0, 1, "gaz");
    for (int k = 0; k < N_TAMPONS; k++) {
        if (k == R_ACC) continue;
        if (sg_query_buffer_state(S.tampon[k]) != SG_RESOURCESTATE_VALID) {
            journal("memoire du GPU insuffisante (tampon %d)", k);
            return SORTIE_GPU;
        }
        S.vt[k] = vue_tampon(S.tampon[k]);
    }
    ciel_liberer_fichier(ci);                     /* 129 Mo rendus au système : le GPU a sa copie */
    S.idx = malloc((size_t)ci->nf * sizeof *S.idx);
    S.mLim0 = malloc((size_t)ci->nf * sizeof *S.mLim0);
    S.selCPU = malloc((size_t)ci->nf * 8);
    S.lueursCPU = malloc((size_t)ci->nf * 32);
    if (!S.idx || !S.mLim0 || !S.selCPU || !S.lueursCPU) { journal("memoire insuffisante"); return SORTIE_GPU; }

    /* textures noires d'un pixel : « pas de nébuleuse », « pas de voile », « pas de texte » */
    static const uint8_t zeros[16] = { 0 };
    S.noir = image_gpu(1, 1, 1, SG_PIXELFORMAT_RGBA16F, 1, zeros, 8, 0, "noir");
    S.vide = image_gpu(1, 1, 1, SG_PIXELFORMAT_R8, 1, zeros, 1, 0, "vide");
    S.videRG = image_gpu(1, 1, 1, SG_PIXELFORMAT_RG8, 1, zeros, 2, 0, "vide rg");
    S.vNoir = vue_texture(S.noir); S.vVide = vue_texture(S.vide); S.vVideRG = vue_texture(S.videRG);
    charger_textures();
    if (S.avecGaz) {
        S.img[X_GAZ] = image_gpu(S.gaz.cote, S.gaz.cote, 1, SG_PIXELFORMAT_R8, S.gaz.nmips, S.gaz.pixels, S.gaz.taille, 0, "gaz");
        S.vx[X_GAZ] = vue_texture(S.img[X_GAZ]);
        free(S.gaz.pixels); S.gaz.pixels = 0;
    }
    if (S.avecNebs) {
        S.img[X_BRUIT] = image_gpu(S.nebs.nb, S.nebs.nb, S.nebs.nb, SG_PIXELFORMAT_R8, S.nebs.nmipsBruit, S.nebs.bruit,
                                   S.nebs.tailleBruit, 0, "bruit");
        S.vx[X_BRUIT] = vue_texture(S.img[X_BRUIT]);
        S.imNebs = calloc((size_t)S.nebs.n, sizeof(sg_image));
        S.vxNebs = calloc((size_t)S.nebs.n, sizeof(sg_view));
        for (int i = 0; i < S.nebs.n; i++) {
            Nebuleuse *nb = &S.nebs.l[i];
            S.imNebs[i] = image_gpu(nb->w, nb->h, 1, SG_PIXELFORMAT_SRGB8A8, nb->nmips, nb->pixels, nb->taille, 0, nb->nom);
            S.vxNebs[i] = vue_texture(S.imNebs[i]);
            free(nb->pixels); nb->pixels = 0;
        }
        free(S.nebs.bruit); S.nebs.bruit = 0;
    }
    S.ech[E_PROCHE] = echantillonneur(SG_FILTER_NEAREST, SG_FILTER_NEAREST, SG_WRAP_CLAMP_TO_EDGE, SG_WRAP_CLAMP_TO_EDGE, SG_WRAP_CLAMP_TO_EDGE);
    S.ech[E_LIN] = echantillonneur(SG_FILTER_LINEAR, SG_FILTER_NEAREST, SG_WRAP_CLAMP_TO_EDGE, SG_WRAP_CLAMP_TO_EDGE, SG_WRAP_CLAMP_TO_EDGE);
    S.ech[E_VL] = echantillonneur(SG_FILTER_LINEAR, SG_FILTER_LINEAR, SG_WRAP_REPEAT, SG_WRAP_CLAMP_TO_EDGE, SG_WRAP_CLAMP_TO_EDGE);
    S.ech[E_CG] = echantillonneur(SG_FILTER_LINEAR, SG_FILTER_LINEAR, SG_WRAP_CLAMP_TO_EDGE, SG_WRAP_CLAMP_TO_EDGE, SG_WRAP_CLAMP_TO_EDGE);
    S.ech[E_IMG] = echantillonneur(SG_FILTER_LINEAR, SG_FILTER_LINEAR, SG_WRAP_CLAMP_TO_BORDER, SG_WRAP_CLAMP_TO_BORDER, SG_WRAP_CLAMP_TO_BORDER);
    S.ech[E_BRUIT] = echantillonneur(SG_FILTER_LINEAR, SG_FILTER_LINEAR, SG_WRAP_REPEAT, SG_WRAP_REPEAT, SG_WRAP_REPEAT);
    if (texte_polices(S.dossier) != 0) journal("police polices/Inter-Regular.otf illisible : pas de texte");
    S.debut = pf_secondes();
    /* r28 : rendu par le processeur (llvmpipe sous Linux, Basic Render sous Windows) : le dire, au lieu d'être lent en
       silence (Mac mini 2012 sous Linux : 5 à 7 images/s, sans explication à l'écran) */
    if (S.app && S.puissance <= 0.02) {
        annoncer(L("Carte graphique non utilis\xc3\xa9" "e : calcul par le processeur, lent (voir journal.txt)"));
        S.finMessage += 12;
    }
    return SORTIE_OK;
}

void rendu_detruire(void) {
    if (sg_isvalid()) sg_shutdown();
    voyage_liberer(&S.v);
    free(S.dest); free(S.idx); free(S.mLim0); free(S.selCPU); free(S.lueursCPU);
    free(S.imNebs); free(S.vxNebs); free(S.gaz.l); free(S.gaz.d); free(S.gazCPU); S.gaz.l = 0; S.gaz.d = 0; S.gazCPU = 0;
    calque_liberer(&S.cAnn); calque_liberer(&S.cBan);
    S.dest = 0; S.idx = 0; S.mLim0 = 0; S.selCPU = 0; S.lueursCPU = 0; S.imNebs = 0; S.vxNebs = 0;
}

double rendu_intervalle(void) { return cadence() > 0 ? 1.0 / cadence() : 0; }
void rendu_ecran(double hz) { S.hz = hz >= 20 && hz <= 500 ? hz : 0; }

/* ================================================================ touches (app d'essai ; voir VueGaia.keyDown) */
static void luminosite(int delta) {
    int n = (int)borne(S.niveau + delta, 0, NIVEAU_MAX);
    char a[16], b[16], m[120], t[160];
    snprintf(a, sizeof a, "%d", n); snprintf(b, sizeof b, "%d", NIVEAU_MAX);
    Lf(m, sizeof m, "Luminosit\xc3\xa9 : %1 / %2", a, b, 0);
    snprintf(t, sizeof t, "%s%s%s", m, n == 6 ? " " : "", n == 6 ? L("(par d\xc3\xa9" "faut)") : "");
    annoncer(t);
    if (n == S.niveau) return;
    S.niveau = n;
    S.r.luminosite = n;
    char c[1200];
    chemin(c, sizeof c, "reglages.txt");
    reglages_enregistrer(c, "luminosite", a, "fl\xc3\xa8" "ches haut et bas de l'app d'essai (0 \xc3\xa0 15 ; 6 par d\xc3\xa9" "faut depuis la 0.10)");
    dates(S.datesFichiers);
}

int rendu_touche(int t) {
    switch (t) {
    case T_DROITE: voyage_passer(&S.v); return 0;
    case T_HAUT: luminosite(+1); return 0;
    case T_BAS: luminosite(-1); return 0;
    case 's': case 'n': case 't':
        if (!voyage_aller_suivant(&S.v, (char)t)) annoncer(L("Aucune destination de ce genre dans destinations.txt"));
        return 0;
    case 'v': {
        int avant = S.v.traverseeActive, actif = voyage_basculer_traversee(&S.v);
        annoncer(L(actif ? "Travers\xc3\xa9" "e du catalogue, d'un bord \xc3\xa0 l'autre (V pour arr\xc3\xaa" "ter)"
                   : avant ? "Fin de la travers\xc3\xa9" "e" : "Travers\xc3\xa9" "e impossible : bords du catalogue absents de destinations.txt"));
        if (actif) { S.aideVisible = 1; S.cleBandeau[0] = 0; }
        return 0;
    }
    case 'r': relire(); voyage_recommencer(&S.v); return 0;
    case 'h': case '?': S.aideVisible = !S.aideVisible; S.cleBandeau[0] = 0; return 0;
    case 'q': case T_ECHAP: return 1;
    case ' ': case T_ESPACE: S.enPause = !S.enPause; if (S.enPause) annoncer(L("Pause")); return 0;
    case 'i': S.texteVisible = !S.texteVisible; return 0;
    case 'l': {
        langue_suivante();
        snprintf(S.r.langue, sizeof S.r.langue, "%s", langue_code());
        char c[1200];
        chemin(c, sizeof c, "reglages.txt");
        reglages_enregistrer(c, "langue", langue_code(), "touche L : en, fr, es, de, it (ordre du site) ; auto = langue du syst\xc3\xa8me");
        dates(S.datesFichiers);
        annoncer(langue_nom());
        S.cleBandeau[0] = 0;
        return 0;
    }
    default: return 0;
    }
}

/* ================================================================ choix des feuilles (voir Rendu.choisirFeuilles) */
typedef struct { double focale, expo, seuilLin, var0, hauteur; } VueC;

static int dans_le_champ(V3 v, const Camera *c, double R, double tanX, double tanY, double nx, double ny) {
    double z = v3_dot(v, c->avant);
    if (z < -R) return 0;
    double x = v3_dot(v, c->droite), y = v3_dot(v, c->haut);
    if ((fabs(x) - z * tanX) / nx > R) return 0;
    return (fabs(y) - z * tanY) / ny <= R;
}

static int compte(int k, float m) {
    const Ciel *c = &S.ciel;
    float x = m + 10;
    if (!(x < 31)) return (int)c->nombres[k];
    if (x <= 0) return (int)c->tables[32 * k];
    int j = (int)x;
    float f = x - (float)j;
    float a = (float)c->tables[32 * k + j], b = (float)c->tables[32 * k + j + 1];
    int n = (int)ceilf(a + (b - a) * f);
    return n < (int)c->nombres[k] ? n : (int)c->nombres[k];
}

static long total(int nIdx, float s) {
    long n = 0;
    for (int q = 0; q < nIdx; q++) n += compte(S.idx[q], S.mLim0[q] - s);
    return n;
}

static void choisir_feuilles(const Camera *cam, const Camera *av, double tanX, double tanY, double mBase, double gainDiffus,
                             long budget, const VueC *vue, int *nSel, int *lues, double *kOut, int *nLueurs) {
    const Ciel *ci = &S.ciel;
    int nf = ci->nf, nIdx = 0;
    double nx = sqrt(1 + tanX * tanX), ny = sqrt(1 + tanY * tanY);
    float bonusDiffus = (float)(2.5 * log10(fmax(gainDiffus, 1e-6)));
    for (int i = 0; i < nf; i++) {
        V3 c = ci->centres[i];
        double R = ci->rayonsFeuilles[i];
        V3 v = v3_sub(c, cam->pos);
        if (!dans_le_champ(v, cam, R, tanX, tanY, nx, ny) && !dans_le_champ(v3_sub(c, av->pos), av, R, tanX, tanY, nx, ny)) continue;
        double h = R * 0.57735027;
        V3 e = v3(fmax(fabs(v.x) - h, 0), fmax(fabs(v.y) - h, 0), fmax(fabs(v.z) - h, 0));
        double d = fmax(v3_len(e), 1e-3);
        float m = (float)(mBase - 5 * log10(d / 10));
        if (ci->diffuses[i]) m += bonusDiffus;
        S.idx[nIdx] = i; S.mLim0[nIdx] = m; nIdx++;
    }
    float s = 0;
    if (total(nIdx, 0) > budget) {
        float bas = 0, haut = 4;
        while (total(nIdx, haut) > budget && haut < 64) { bas = haut; haut *= 2; }
        for (int i = 0; i < 12; i++) { float m = 0.5f * (bas + haut); if (total(nIdx, m) > budget) bas = m; else haut = m; }
        s = haut;
    }
    if (s < S.coupure - 0.05f) s = S.coupure - 0.05f;          /* monte tout de suite, redescend en douceur */
    S.coupure = s;
    double seuilLueur = 0.001 * vue->seuilLin;
    int n = 0, debut = 0, nl = 0;
    for (int q = 0; q < nIdx; q++) {
        int k = S.idx[q];
        float m = S.mLim0[q] - s;
        int c = compte(k, m);
        if (c > 0) { S.selCPU[2 * n] = (uint32_t)k; S.selCPU[2 * n + 1] = (uint32_t)debut; n++; debut += c; }
        float x = m + 10;
        if (!(x < 31) || c >= (int)ci->nombres[k]) continue;
        float lum;
        int j;
        if (x <= 0) { lum = ci->lumieres[32 * k]; j = 0; }
        else {
            j = (int)x;
            float f = x - (float)j;
            lum = ci->lumieres[32 * k + j] + (ci->lumieres[32 * k + j + 1] - ci->lumieres[32 * k + j]) * f;
            if (f > 0.5f) j++;
        }
        if (!(lum > 0)) continue;
        V3 g = ci->centresEtoiles[k];
        double sig = ci->dispersions[k];
        V3 dv = v3_sub(g, cam->pos);
        double z = v3_dot(dv, cam->avant);
        if (z <= 1e-3) continue;
        double sp = vue->focale * sig / z;
        double lumiere = lum * (ci->diffuses[k] ? gainDiffus : 1);
        double pic = lumiere * 100 / fmax(v3_dot(dv, dv), 1e-6) * vue->expo / (2 * M_PI * (vue->var0 + sp * sp));
        if (!(pic > seuilLueur) || !(sp < 0.25 * vue->hauteur)) continue;
        float *o = &S.lueursCPU[8 * nl];
        o[0] = (float)g.x; o[1] = (float)g.y; o[2] = (float)g.z; o[3] = (float)sig;
        o[4] = (float)lumiere; o[5] = (float)ci->couleursLueur[32 * k + (j < 31 ? j : 31)]; o[6] = 0; o[7] = 0;
        nl++;
    }
    *nSel = n; *lues = debut; *kOut = K0 * pow(10, 0.4 * s); *nLueurs = nl;
}

/* ================================================================ étoiles principales et trou noir (voir Rendu.cibles) */
typedef struct { float x, y, z; } F3;
static F3 f3(double x, double y, double z) { F3 r = { (float)x, (float)y, (float)z }; return r; }
static float dot3(F3 a, F3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static F3 mul3(F3 a, float k) { return f3(a.x * k, a.y * k, a.z * k); }
static const F3 LUM = { 0.2126f, 0.7152f, 0.0722f };

static int indice_couleur(double bv) { return (int)borne(floor((bv + 0.4) / 2.4 * 255 + 0.5), 0, 255); }

static F3 couleur_saturee(F3 c, float Sx) {
    float l = dot3(c, LUM);
    F3 d = f3(fmaxf(l + Sx * (c.x - l), 0), fmaxf(l + Sx * (c.y - l), 0), fmaxf(l + Sx * (c.z - l), 0));
    return mul3(d, 1 / fmaxf(dot3(d, LUM), 1e-4f));
}

static F3 teinte_vive(double bv, double force) {
    static const double b[7] = { -0.30, 0.00, 0.36, 0.65, 1.00, 1.40, 1.90 };
    static const float c[7][3] = { { 0.05f, 0.17f, 1.0f }, { 0.18f, 0.40f, 1.0f }, { 1, 1, 1 }, { 1.0f, 0.64f, 0.16f },
                                   { 1.0f, 0.52f, 0.10f }, { 1.0f, 0.30f, 0.05f }, { 1.0f, 0.10f, 0.02f } };
    F3 t = f3(c[0][0], c[0][1], c[0][2]);
    for (int k = 0; k < 6; k++) {
        if (!(bv > b[k])) continue;
        float f = (float)borne((bv - b[k]) / (b[k + 1] - b[k]), 0, 1);
        t = f3(c[k][0] * (1 - f) + c[k + 1][0] * f, c[k][1] * (1 - f) + c[k + 1][1] * f, c[k][2] * (1 - f) + c[k + 1][2] * f);
    }
    t = mul3(t, 1 / dot3(t, LUM));
    double chroma = fmax(lisse01((0.32 - bv) / 0.57), lisse01((bv - 0.40) / 0.30));
    return couleur_saturee(t, (float)((1 + (bv < 0.36 ? 0.5 : 0.35) * chroma) * fmax(force, 1)));
}

static F3 couleur_surface(double bv) {
    int i = indice_couleur(bv);
    F3 c = f3(S.ciel.couleurs[i][0], S.ciel.couleurs[i][1], S.ciel.couleurs[i][2]);
    float x = (float)borne((i - 170) / 85.0, 0, 1);
    x = x * x * (3 - 2 * x);
    float s = (float)S.r.saturation * (1 + (float)S.r.rougeur * x) * 1.2f;
    float l = dot3(c, LUM);
    F3 d = f3(fmaxf(l + s * (c.x - l), 0), fmaxf(l + s * (c.y - l), 0), fmaxf(l + s * (c.z - l), 0));
    float r = (float)borne(S.r.rougeur * 2, 0, 1) * x;
    d.y *= 1 - 0.55f * r; d.z *= 1 - 0.7f * r;
    return mul3(d, 1 / fmaxf(dot3(d, LUM), 1e-6f));
}

static uint32_t mot_etoile(double m, double bv, double rayon) {
    uint32_t qm = (uint32_t)borne(floor((m + 20) * 1000 + 0.5), 0, 65535);
    uint32_t qr = (uint32_t)borne(floor((log2(fmax(rayon, 1e-3)) + 4) * 8 + 0.5), 0, 127);
    return qm | ((uint32_t)indice_couleur(bv) << 16) | (qr << 24);
}

static double fract1(double v) { return v - floor(v); }
static double neon(double t, double graine, double force) {
    double k = floor(t * 14);
    double h1 = fract1(sin(k * 12.9898 + graine * 78.233) * 43758.5453), h2 = fract1(sin(k * 39.3468 + graine * 11.135) * 43758.5453);
    double v = 0.86 + 0.14 * h1;
    if (h2 < 0.07) v *= 0.15 + 0.3 * h1;
    double b = floor(t / 7);
    if (fract1(sin(b * 91.7 + graine) * 43758.5453) < 0.4 && (t / 7 - b) < 0.09) v *= h1 < 0.5 ? 0.25 : 1.15;
    return 1 + (v - 1) * force;
}

static int trou_noir_proche(const Camera *cam, double *Dout) {
    int cand[2] = { S.v.ici, S.v.suivante }, best = -1;
    double bD = 0;
    for (int q = 0; q < 2; q++) {
        int i = cand[q];
        if (i < 0 || i >= S.v.ndest || strcmp(S.v.dest[i].type, "trou_noir") != 0) continue;
        double D = v3_len(v3_sub(S.v.dest[i].centre, cam->pos)) / rayon_trou_noir(S.v.dest[i].masse);
        if (D < 1e5 && (best < 0 || D < bD)) { best = i; bD = D; }
    }
    if (Dout) *Dout = bD;
    return best;
}

static Camera secouer(Camera c, double temps) {
    double D;
    int t = trou_noir_proche(&c, &D);
    if (!(S.r.trousNoirs > 0) || t < 0 || style_trou_noir(S.v.dest[t].masse, S.r.trousNoirsStyle) != 1) return c;
    double proche = lisse01((300 - D) / 200);
    if (proche <= 0) return c;
    double a = 0.0007 * proche;
    double ax = a * (sin(temps * 23.1) * 0.6 + sin(temps * 37.7 + 1.3) * 0.4);
    double ay = a * (sin(temps * 29.3 + 0.7) * 0.6 + sin(temps * 41.9 + 2.1) * 0.4);
    Camera s = c;
    s.avant = v3_norm(v3_add(c.avant, v3_add(v3_mul(c.droite, ax), v3_mul(c.haut, ay))));
    s.droite = v3_norm(v3_sub(c.droite, v3_mul(s.avant, v3_dot(c.droite, s.avant))));
    s.haut = v3_cross(s.droite, s.avant);
    return s;
}

typedef struct {
    double expo, seuilLin, var0, ech, h1p, h1v, h2p, h2v, hl, hlRef, hlMax, contraste, tailleRef, dMax;
} Pinceau;

static double flux_tache(double M, double dist, const Pinceau *p) {
    double f = pow(10, -0.4 * M) * 100 / fmax(dist * dist, 1e-24) * p->expo;
    double fs = p->seuilLin * 2 * M_PI * p->var0;
    if (f > fs) f *= pow(f / fs, p->contraste - 1);
    return f;
}

static double part_coeur(double x) {
    double c = lisse01(log10(20 / fmax(x, 1e-9)) / log10(5));
    return 1 - (1 - c) * pow(10, -3.2 * c);
}
static double part_halos(double x) {
    double h = lisse01(log10(2.5 / fmax(x, 1e-9)) / log10(2));
    return 1 - (1 - h) * pow(10, -0.8 * h);
}
static F3 trainee_bleue(void) { return couleur_saturee(f3(0.10, 0.30, 1.0), 1.6f); }
static F3 trainee_cuivre(void) { return couleur_saturee(f3(1.0, 0.47, 0.10), 1.5f); }
static double morph_roman(double d) { return lisse01(log10(0.15330 / fmax(d, 1e-12)) / 1.80103); }
static double rot_roman(double d) { return 0.22 * log10(1 + d * 206264.8 / 500); }
static double interpole(double x, const double *xs, const double *ys, int n) {
    if (x <= xs[0]) return ys[0];
    for (int k = 1; k < n; k++)
        if (x <= xs[k]) return ys[k - 1] + (ys[k] - ys[k - 1]) * (x - xs[k - 1]) / (xs[k] - xs[k - 1]);
    return ys[n - 1];
}

typedef struct { F3 col; float eclat; F4 p, r, m; double bleu; } Surface;
static Surface surface(double bv, double rayon, double graine, double temps) {
    Surface s;
    s.col = couleur_surface(bv);
    double bleu = lisse01((0.55 - bv) / 0.55);
    double taches = (bv > 0.45 && bv < 1.05 && rayon < 2.5) ? 1.0 : 0.0;
    double rouge = lisse01((bv - 1.25) / 0.45);
    double teinte = taches > 0 ? 0.85 : rouge;
    s.eclat = bv < 0.3 ? 2.0f : (bv > 1.6 ? 0.9f : (bv > 1.3 ? 1.0f : (taches > 0 ? 1.15f : 1.6f)));
    int supergeante = rayon > 300;
    static const double xs1[5] = { -0.1, 0.3, 0.65, 1.0, 1.5 }, ys1[5] = { 22, 18, 12, 11, 10 };
    static const double xs2[5] = { 0.0, 0.3, 0.65, 1.0, 1.5 }, ys2[5] = { 3.0, 2.2, 1.0, 0.6, 0.4 };
    static const double ys3[5] = { 0.05, 0.04, 0.025, 0.015, 0.008 };
    double kBV = interpole(bv, xs1, ys1, 5);
    double cellules = supergeante ? 1.8 : (rayon > 15 ? 4 + 5 * bleu : kBV);
    double irreg = supergeante ? 0.07 : (rayon > 15 ? 0.02 : 0);
    double vivacite = interpole(bv, xs2, ys2, 5) * (supergeante ? 1.5 : 1);
    double horloge = fmod(temps, 7200) * vivacite;
    double spin = interpole(bv, xs2, ys3, 5) * (supergeante ? 0.3 : (rayon > 15 ? 0.5 : 1));
    double couronne = taches > 0 ? 1.0 : (rouge > 0 ? 0.8 : (bleu > 0.5 ? 0.4 : 0.7));
    s.p = f4(cellules, horloge, bv > 1.0 ? 0.62 : 0.45, irreg);
    s.r = f4(fmod(temps * spin, 2 * M_PI), taches, teinte, couronne);
    s.m = f4(graine, qualite()->detailEtoile, 1 + 0.6 * bleu, taches > 0 ? 1 : 0);
    s.bleu = bleu;
    return s;
}

static void reflet(F4 f[8], double px, double py, double rpx, double bv, double bleu, F3 col, double F, double T,
                   double sat, double wA, double wC, double halo, double croix, double rot, int W, int H, double ech) {
    const Reglages *r = &S.r;
    memset(f, 0, 8 * sizeof(F4));
    double I = (0.25 + 0.6 * bleu) * F;
    f[0] = f4(px, py, I, 0.012 * W);
    F3 cf = f3(0.7 * col.x + 0.3 * 0.8, 0.7 * col.y + 0.3 * 0.9, 0.7 * col.z + 0.3 * 1.0);
    f[1] = f4(cf.x, cf.y, cf.z, r->aigrettesAngle * M_PI / 180);
    f[2] = f4(0.8 + 0.3 * bleu, halo, 1, rot);
    double forceS = fmax(r->saturationHalos, 0);
    float kS = (float)fmin(sat * forceS, 1);
    F3 tv = teinte_vive(bv, forceS);
    F3 cs = f3((0.9f * col.x + 0.1f) * (1 - kS) + tv.x * kS, (0.9f * col.y + 0.1f) * (1 - kS) + tv.y * kS,
               (0.9f * col.z + 0.1f) * (1 - kS) + tv.z * kS);
    double versCouronne = lisse01((bv - 0.2) / 1.0);
    double w0 = fmin(fmax(1.3, 0.22 * rpx), 18) * ech;
    double Lg = fmin((170 + 1.7 * rpx) * ech, 0.95 * H);
    F3 ctr = bv >= 0.80 ? trainee_cuivre() : trainee_bleue();
    double It = (0.10 + 0.25 * sat) * F * fmax(r->trainee, 0);
    double Rd = rpx * ech;
    f[4] = f4(wA, wC, T * (1 - versCouronne), T * versCouronne);
    f[5] = f4(cs.x, cs.y, cs.z, w0);
    f[6] = f4(ctr.x, ctr.y, ctr.z, Rd);
    f[7] = f4(Lg, It, croix, 1);                      /* 0.20 : z = longueur de la croix (part de Lg) */
}

typedef struct {
    F4 p9, p10, p11; uint32_t motVise;
    F4 p14, p15, p16; U4 n2; F4 p17, p18;
    DisqueU disques[3]; int nd;
    F4 tn[5], fl[8], fm[8], fn[8], cs[7], p13;
    int trou;
} Cible;

static V3 cadre(const Camera *c, V3 w) { return v3(v3_dot(w, c->droite), v3_dot(w, c->haut), v3_dot(w, c->avant)); }
static int ecran(V3 p, int W, int H, double focale, double *x, double *y) {
    if (!(p.z > 1e-9)) return 0;
    *x = W / 2.0 + focale * p.x / p.z; *y = H / 2.0 - focale * p.y / p.z;
    return 1;
}

/* r28 : place apparente du compagnon d'un trou noir. Son globe est dessiné dans la lentille (rayons déviés), mais ses
   aigrettes et son halo étaient posés à sa place géométrique : décalés de plusieurs fois sa largeur quand il passe
   derrière le trou. On cherche donc, dans le plan (caméra, trou, compagnon), l'angle du rayon qui l'atteint, avec le
   même calcul que le shader (lentille). Unités : r_s ; trou à l'origine, caméra en (-D, 0), compagnon en (Cu, Cw). */
static int passe_dehors(double D, double th, double Cu, double Cw, int pas) {   /* le rayon passe-t-il au large ? */
    double c = cos(th), s = sin(th), b = D * s;
    if (!(c > -0.3 && b < 30 && D < 5e4 && pas > 0)) {     /* champ faible : déviation au premier ordre */
        double bm = fmax(b, 1), z = Cu * c + Cw * s, rz = sqrt(z * z + bm * bm);
        double dev = (z + rz - 0.5 * bm * bm / rz - D * (1 - c) + 0.5 * bm * bm / D
                      - 0.5 * (1 - c) * (1 - c) * (2 + c) * (z + D * c)) / bm;
        return b - dev > Cw * c - Cu * s;
    }
    double av = D * c > 400 ? D * c - 300 : 0, x = -D + av * c, y = av * s, vx = c, vy = s;
    double h2 = b * b, rC = hypot(Cu, Cw), rfin = borne(1.2 * D, 40, 300), k0 = Cu * y - Cw * x;
    for (int i = 0; i < pas; i++) {
        double r = sqrt(x * x + y * y), dl = fmin(0.11 * r, 40), k = 0.75 * dl * h2 / (r * r * r * r * r);
        vx -= k * x; vy -= k * y;
        double xn = x + dl * vx, yn = y + dl * vy, rn = sqrt(xn * xn + yn * yn);
        k = 0.75 * dl * h2 / (rn * rn * rn * rn * rn);
        vx -= k * xn; vy -= k * yn;
        double k1 = Cu * yn - Cw * xn;                     /* change de signe dans la direction du compagnon */
        if (k1 <= 0) { double t = k0 / (k0 - k1); return hypot(x + t * (xn - x), y + t * (yn - y)) > rC; }
        k0 = k1; x = xn; y = yn;
        if (rn < 1) return 0;                              /* avalé */
        if (rn > rfin && x * vx + y * vy > 0) {            /* sorti : fin en ligne droite, comme le shader */
            double lv = sqrt(vx * vx + vy * vy), ux = vx / lv, uy = vy / lv, c0 = (x * ux + y * uy) / rn;
            double a = (1 - c0) * lv / fmax(b, 1e-3), px = c0 * ux - x / rn, py = c0 * uy - y / rn, lp = hypot(px, py);
            if (lp > 1e-9) { ux += a * px / lp; uy += a * py / lp; }
            double kd = Cu * uy - Cw * ux;
            if (kd >= 0) return 1;
            double t = -k0 / kd;
            return hypot(x + t * ux, y + t * uy) > rC;
        }
    }
    return 0;
}

/* P : trou, C : compagnon par rapport au trou (repère caméra, r_s). Rend sa place apparente (même distance) ; *net : 1,
   ou moins quand il est presque aligné derrière le trou (son image devient un anneau : ni croix ni halo) */
static V3 compagnon_apparent(V3 P, V3 C, int pas, double *net) {
    double D = v3_len(P);
    V3 ub = v3_mul(P, 1 / D);
    double Cu = v3_dot(C, ub);
    V3 w = v3_sub(C, v3_mul(ub, Cu));
    double Cw = v3_len(w), t0 = atan2(Cw, D + Cu), dt = 1e-3;
    *net = 1;
    if (Cw < 1e-6 || t0 > 2.8) return v3_add(P, C);
    if (Cu > 0) {
        double tE = sqrt(2 * Cu / (D * (D + Cu)));         /* rayon de l'anneau d'Einstein */
        *net = lisse01((t0 / tE - 0.1) / 0.6);
        dt = fmax(dt, tE);
    }
    double lo = t0, hi = t0 + dt;
    for (int i = 0; i < 12 && hi < 3 && !passe_dehors(D, hi, Cu, Cw, pas); i++) { lo = hi; dt *= 2; hi = t0 + dt; }
    for (int i = 0; i < 16; i++) {
        double m = 0.5 * (lo + hi);
        if (passe_dehors(D, m, Cu, Cw, pas)) hi = m; else lo = m;
    }
    double t = 0.5 * (lo + hi);
    return v3_mul(v3_add(v3_mul(ub, cos(t)), v3_mul(w, sin(t) / Cw)), v3_len(v3_add(P, C)));
}

static void cibles(Cible *c, const Camera *cam, int W, int H, double focale, double temps, const Pinceau *ph) {
    memset(c, 0, sizeof *c);
    c->p11 = f4(0, 100, 0, 0); c->p13 = f4(-1, 1, 0, 0); c->trou = -1;
    const Reglages *r = &S.r;
    Voyage *v = &S.v;
    const Niveau *q = qualite();
    double ech = H / 1080.0;
    int cand[2], nc = 0;
    if (v->ici >= 0 && v->ici < v->ndest) cand[nc++] = v->ici;
    if (v->suivante >= 0 && v->suivante < v->ndest) cand[nc++] = v->suivante;
    double tanDemiChamp = W / 2.0 / focale;
#define VUE_SEULE(Rpc, masse) ((Rpc) / sin(atan(fraction_etoile((masse), r->tailleEtoiles) * tanDemiChamp)))
    double px, py;
    /* ---- trou noir */
    double D;
    int ti = trou_noir_proche(cam, &D);
    if (ti >= 0 && r->trousNoirs > 0) {
        const Destination *d = &v->dest[ti];
        c->trou = ti;
        double rs = rayon_trou_noir(d->masse);
        V3 P = v3_mul(cadre(cam, v3_sub(d->centre, cam->pos)), 1 / rs);
        V3 n = voyage_normale_disque(v, ti), ncm = cadre(cam, n);
        int style = style_trou_noir(d->masse, r->trousNoirsStyle);
        int actif = style == 1;
        c->tn[0] = f4(P.x, P.y, P.z, style);
        c->tn[1] = f4(ncm.x, ncm.y, ncm.z, (actif ? 2.2 : 0.9) * r->trousNoirsEclat);
        c->tn[2] = f4(3, actif ? 16 : 11, actif ? 0.85 : 0.35, actif ? 1.0 : 0.75);
        V3 e1 = v3_norm(v3_cross(n, fabs(n.z) < 0.9 ? v3(0, 0, 1) : v3(1, 0, 0)));
        V3 e2 = v3_cross(n, e1), e2i = v3_add(v3_mul(e2, cos(0.26)), v3_mul(n, sin(0.26)));
        int geante = strstr(d->compagnon, "g\xc3\xa9" "ante") != 0, naineB = strstr(d->compagnon, "naine blanche") != 0;
        int sousNaine = strstr(d->compagnon, "sous-naine") != 0;
        double rc = naineB ? 0.35 : (sousNaine ? 0.6 : (geante ? 3.0 : 1.3));
        double phO = 2 * M_PI * (temps / 150 + ti * 0.37);
        V3 Cc = cadre(cam, v3_mul(v3_add(v3_mul(e1, cos(phO)), v3_mul(e2i, sin(phO))), geante ? 75.0 : 55.0));
        c->tn[3] = f4(Cc.x, Cc.y, Cc.z, rc);
        float eclat = naineB ? 2.2f : (sousNaine ? 2.0f : (geante ? 1.0f : 1.2f));
        F3 col = mul3(couleur_surface(d->bv), eclat);
        c->tn[4] = f4(col.x, col.y, col.z, q->lentillePas);
        double rayonType = geante ? 20.0 : (naineB ? 0.01 : (sousNaine ? 0.8 : 1.0));
        double MC = geante ? 0.5 : (naineB ? 11.5 : (sousNaine ? 6.0 : 4.8));
        V3 posC = v3_add(P, Cc);
        double distC = fmax(v3_len(posC) * rs, 1e-30);
        double xC = distC / VUE_SEULE(rc * rs, 1.0);
        double TC = lisse01(log10(30 / xC) / log10(12));
        double coeurC = part_coeur(xC), halosC = part_halos(xC);
        double fRC = fmax(1, rayonType / 18);
        double morphC = morph_roman(distC / fRC);
        double mAppC = MC + 5 * log10(distC / 10);
        double satC = fmax(lisse01((r->aigrettesMagnitude - mAppC - 4) / 6), morphC);
        Surface sf = surface(d->bv, rayonType, fmod(ti * 0.37, 1), temps);
        double forceS = fmax(r->saturationHalos, 0);
        double fP = flux_tache(MC, distC, ph);
        if (fP > 400) fP = 400 * (1 + 0.25 * log(fP / 400));
        fP = fmin(fP, 3e4);
        double gP = borne(exp2(1.3287712 * (ph->hlRef - MC) * ph->hl), 1, ph->hlMax);
        double vaT = ph->var0 + ph->h1v * sqrt(gP);
        double eH = fP * ph->h1p * gP, eC = fP * fmax(1 - ph->h1p * gP, 0);
        double paC = eH / (2 * M_PI * vaT);
        double saC = sqrt(vaT) * (paC > 0.5 ? sqrt(2 * log(paC / 0.35)) : 0.845);
        double rdC = focale * rc / fmax(v3_len(posC), 1e-9);
        double k1C = posC.z > 0 ? 1 + pow(1.05 * rdC / saC, 2) : 1;
        c->cs[0] = f4(0, 0, 0, 0);
        c->cs[1] = f4(sf.col.x, sf.col.y, sf.col.z, eclat);
        c->cs[2] = sf.p;
        c->cs[3] = f4(eC * (1 - coeurC), ph->var0, eH * k1C * (1 - halosC), vaT * k1C);
        c->cs[4] = sf.r; c->cs[5] = sf.m;
        c->cs[6] = f4(fmin(satC * forceS, 1), d->bv, forceS, TC);
        double net;
        V3 vuC = compagnon_apparent(P, Cc, q->lentillePas, &net);
        if (q->effets && ecran(vuC, W, H, focale, &px, &py)) {
            double rpxC = focale * rc / fmax(v3_len(posC), 1e-9) / ech;
            double bC = lisse01((7.5 - mAppC) / 3.5);
            /* 0.20 (demande d'Alex : comportement unifié) : sa croix grandit de 50 AL au début de Roman comme celle
               des autres étoiles (plus pâle, donc plus courte, de loin) ; halo sursaturé avec Roman */
            double p50 = 50 * PC_PAR_AL;
            double gC = lisse01(log10(p50 / distC) / fmax(log10(p50 / (0.15330 * fRC)), 0.3));
            double dC = lisse01((p50 - distC) / (0.12 * p50));
            bC *= net;
            reflet(c->fm, px, py, rpxC, d->bv, sf.bleu, sf.col, net * fmax(morphC, TC), net * TC, satC,
                   (1 - morphC) * (1 - halosC) * bC * dC * (0.25 + 0.75 * gC), morphC * (1 - halosC) * bC,
                   net * fmin(satC * forceS, 1) * morphC * (1 - halosC), 0.15 + 0.85 * gC, rot_roman(distC / fRC), W, H, ech);
        }
        c->p10 = f4(d->centre.x, d->centre.y, d->centre.z, 0.3);
        c->p11 = f4(0, 100, 0, 0);
        if (style <= 2 && q->effets) {
            V3 a1 = v3_norm(v3_cross(n, fabs(n.z) < 0.9 ? v3(0, 0, 1) : v3(1, 0, 0)));
            V3 a2 = v3_cross(n, a1);
            double gm = 0, vv = sqrt(0.5 / 3.1);
            V3 Xm = v3(0, 0, 0);
            for (int k = 0; k < 64; k++) {
                double phi = 2 * M_PI * k / 64;
                V3 rr = v3_mul(v3_add(v3_mul(a1, cos(phi)), v3_mul(a2, sin(phi))), 4.1);
                V3 crr = cadre(cam, rr);
                V3 X = v3_add(P, crr);
                V3 tt = v3_norm(v3_cross(ncm, crr)), cv = v3_norm(v3_mul(X, -1));
                double g = sqrt(1 - vv * vv) / (1 - vv * v3_dot(tt, cv)) * sqrt(1 - 1 / 4.1);
                if (g > gm) { gm = g; Xm = X; }
            }
            if (ecran(Xm, W, H, focale, &px, &py)) {
                /* r28 (demande d'Alex) : ce reflet clignotait de trop loin : il ne vient qu'à l'approche (rien au-delà
                   de 5 distances d'arrivée, tout à 1,5) et grandit avec le disque */
                double pres = lisse01(log(5 * d->vue / (D * rs)) / log(5 / 1.5));
                double I = (actif ? 0.4 : 0.08) * pow(gm, 4) * neon(temps, ti * 0.37, actif ? 1 : 0.5) * pres;
                double tf = (actif ? 12.0 : 7.0) * ech * (0.4 + 0.6 * pres);
                c->fl[0] = f4(px, py, I * r->trousNoirsEclat, tf);
                c->fl[1] = actif ? f4(1.0, 0.85, 0.6, 0.4) : f4(1.0, 0.8, 0.75, 0.4);
                c->fl[2] = actif ? f4(0.7, 0.8, 1, 2.5) : f4(0.25, 0.3, 0.8, 1.5);
                F3 ct = actif ? trainee_cuivre() : trainee_bleue();
                c->fl[6] = f4(ct.x, ct.y, ct.z, 0);
            }
            if (ecran(P, W, H, focale, &px, &py)) {
                double ang = asin(fmin(9 / fmax(D, 1), 0.95));
                double demi = fmin(fmax(focale * tan(ang) * 1.15, 40 * ech), 0.5 * (W > H ? W : H));
                c->fl[3] = f4(ti == S.dernierTrou ? 1 : 2, px, py, demi);
            }
        }
        return;
    }
    /* ---- étoiles principales : l'étoile visée et ses compagnons */
    if (!(r->etoilesResolues > 0)) return;
    int ei = -1;
    double edist = 0;
    for (int qq = 0; qq < nc; qq++) {
        int i = cand[qq];
        const Destination *di = &v->dest[i];
        if (strcmp(di->type, "etoile") != 0 || !(di->rayon > 0) || !(di->mv < 50)) continue;
        double dd = v3_len(v3_sub(di->centre, cam->pos));
        double seuilRelais = di->motCatalogue != 0 ? 100 : 0.01;
        int proche = dd < 0.5 * PC_PAR_AL || flux_tache(di->motCatalogue != 0 ? di->mCatalogue : mv_ensemble(di), dd, ph) > seuilRelais;
        if (proche && (ei < 0 || dd < edist)) { ei = i; edist = dd; }
    }
    if (ei < 0) return;
    const Destination *d = &v->dest[ei];
    if (est_systeme(d)) { c->p10 = f4(d->centre.x, d->centre.y, d->centre.z, 0.05); c->p11 = f4(0, 100, 0, 0); }
    else if (d->motCatalogue != 0) { c->p10 = f4(d->centre.x, d->centre.y, d->centre.z, 0.003); c->p11 = f4(d->mCatalogue, 0.05, 0, 0); }
    else { c->p10 = f4(d->centre.x, d->centre.y, d->centre.z, 0.05); c->p11 = f4(d->mv, 1.3, 0, 0); }
    typedef struct { double R, bv, mv, masse, vue; V3 pos; uint32_t mot; } Principale;
    V3 pos[3];
    int np = voyage_positions_etoiles(v, ei, temps, pos);
    uint32_t mot0 = (!est_systeme(d) && d->motCatalogue != 0) ? d->motCatalogue : mot_etoile(d->mv, d->bv, d->rayon);
    Principale ps[3];
    int nps = 0;
    ps[nps++] = (Principale){ d->rayon, d->bv, d->mv, d->masse, d->vuePropre, pos[0], mot0 };
    for (int k = 0; k < d->ncomp && k + 1 < np && nps < 3; k++) {
        const Composante *cp = &d->comp[k];
        ps[nps++] = (Principale){ cp->rayon, cp->bv, cp->mv, cp->masse, cp->vuePropre, pos[k + 1], mot_etoile(cp->mv, cp->bv, cp->rayon) };
    }
    for (int j = 0; j < nps; j++) {                 /* marque (couleur & 3 = 3) ; mots tous différents */
        uint32_t m = (ps[j].mot & ~(3u << 16)) | (3u << 16);
        for (;;) {
            int pris = 0;
            for (int i = 0; i < j; i++) pris |= ps[i].mot == m;
            if (!pris) break;
            m = (m & ~0xFFFFu) | ((m + 1) & 0xFFFFu);
        }
        ps[j].mot = m;
    }
    double forceS = fmax(r->saturationHalos, 0);
    for (int j = 0; j < nps; j++) {
        const Principale *s = &ps[j];
        double Rpc = s->R * RSOL_PC;
        V3 rel = v3_sub(s->pos, cam->pos);
        double dist = fmax(v3_len(rel), 1e-30);
        double x = dist / fmax(s->vue, 1e-30);
        double fR = fmax(1, s->R / 18);
        double morph = morph_roman(dist / fR);
        double T = lisse01(log10(30 / x) / log10(12));
        double mApp = s->mv + 5 * log10(dist / 10);
        double sat = fmax(lisse01((r->aigrettesMagnitude - mApp - 4) / 6), morph);
        double coeur = part_coeur(x), halos = part_halos(x);
        V3 cc = v3_mul(cadre(cam, rel), 1 / Rpc);
        double dn = v3_len(cc);
        double rpx = focale * Rpc / dist / ech;
        if (halos < 0.999) {
            F4 pv = f4(rel.x, rel.y, rel.z, 2 + halos);
            float rd = cc.z > 0 ? (float)(rpx * ech) : 0;
            if (j == 0) { c->p9 = pv; c->motVise = s->mot; c->p11.w = (float)coeur; c->p13.z = (float)sat; c->p17.x = rd; c->p18.x = (float)T; }
            else if (j == 1) { c->p14 = pv; c->n2.x = s->mot; c->p16.x = (float)coeur; c->p16.z = (float)sat; c->p17.y = rd; c->p18.y = (float)T; }
            else { c->p15 = pv; c->n2.y = s->mot; c->p16.y = (float)coeur; c->p16.w = (float)sat; c->p17.z = rd; c->p18.z = (float)T; }
        }
        double graine = fmod(ei * 0.618 + j * 0.29, 1);
        Surface sf = surface(s->bv, s->R, graine, temps);
        if (q->effets && cc.z > 0 && ecran(cc, W, H, focale, &px, &py)) {
            F4 *f = j == 0 ? c->fl : (j == 1 ? c->fm : c->fn);
            /* 0.20 (demande d'Alex) : comme le compagnon d'un trou noir : Roman effilé et halo sursaturé dans la
               passe finale (la croix reste dans la passe des taches) */
            double b = lisse01((7.5 - mApp) / 3.5);
            reflet(f, px, py, rpx, s->bv, sf.bleu, sf.col, morph, T, sat, 0, morph * (1 - halos) * b,
                   fmin(sat * forceS, 1) * morph * (1 - halos), 1, rot_roman(dist / fR), W, H, ech);
        }
        if (!(T > 0.001) || !(cc.z > -4.5) || c->nd >= 3) continue;
        F4 carre = f4(W / 2.0, H / 2.0, W > H ? W : H, T);
        if (cc.z > 0.3 * dn && ecran(cc, W, H, focale, &px, &py)) {
            double th = asin(fmin(4.4 / dn, 1.0));
            double demi = focale * tan(fmin(th, 1.3)) * 1.25 + 450 * ech;
            carre = f4(px, py, demi, T);
        }
        double kS = fmin(sat * forceS, 1);
        double rougeSG = lisse01((s->bv - 1.0) / 0.4) * lisse01((s->R - 150) / 250);
        double opa = borne(r->opaciteGlobe, 0, 1) * (1 - rougeSG);
        DisqueU *dq = &c->disques[c->nd++];
        memset(dq, 0, sizeof *dq);
        dq->c = f4(cc.x, cc.y, cc.z, borne(r->globeBrule, 0, 2));          /* r40 : globe un peu brûlé (bruler, commun.inc) */
        dq->col = f4(sf.col.x, sf.col.y, sf.col.z, sf.eclat * (2 - T));
        dq->p = sf.p; dq->e = carre; dq->r = sf.r; dq->m = sf.m;
        dq->s = f4(kS, s->bv, forceS, opa);
        int na = 0;
        for (int k = 0; k < nps; k++) {
            if (k == j) continue;
            V3 oc = v3_mul(cadre(cam, v3_sub(ps[k].pos, cam->pos)), 1 / Rpc);
            F4 o = f4(oc.x, oc.y, oc.z, ps[k].R / s->R);
            if (na == 0) dq->o1 = o; else dq->o2 = o;
            na++;
        }
    }
#undef VUE_SEULE
}

/* ================================================================ qualité automatique (voir Rendu.surveiller) */
/* r40 : le filet de sécurité est le régulateur de commun.c (niveau et plafond d'étoiles d'après les images par seconde) ; ici, ce qui
   l'entoure : le journal, et le niveau et le plafond gardés d'un lancement à l'autre */
static void surveiller(double t) {
    if (S.r.qualite >= 1) return;
    int avant = S.g.niveau;
    double plafond = S.g.plafond, halos = S.g.halos;
    int garder = regul_seconde(&S.g, t, S.ips, cadence(), S.nLues);
    S.niveauQualite = S.g.niveau < 0 ? 0 : S.g.niveau;
    if (S.g.niveau != avant)
        journal("niveau %d : %.4g images/s voulues, %.2f M d'etoiles au plus", S.g.niveau + 1, cadence(), S.g.plafond / 1e6);
    else if (S.g.plafond != plafond)
        journal("etoiles au plus : %.2f M%s", S.g.plafond / 1e6, S.g.essai ? " (essai)" : "");
    if (S.g.halos != halos) journal("halos : cran %.1f (0 : tous ; 3 : les moins nombreux)%s", S.g.halos, S.g.essai == 2 ? " (essai)" : "");
    if (garder) pf_ecrire_niveau(S.gpu, S.g.niveau, S.g.plafond, S.g.halos);
}

static void ecrire_journal(double t) {
    if (!S.journalSuivi || t - S.tJournal < 10) return;
    if (S.tJournal == 0) journal("# date heure ; niveau ; images/s ; etoiles lues ; lignes ; etape");
    S.tJournal = t;
    char e[256], h[32];
    voyage_etape(&S.v, e, sizeof e);
    time_t now = time(0);
    strftime(h, sizeof h, "%Y-%m-%d %H:%M:%S", localtime(&now));
    journal("%s ; %d ; %.1f ; %d ; %d ; %s", h, S.g.niveau + 1, S.ips, S.nLues, S.lignesCalculees, e);
}

/* ================================================================ textes */
static void maj_calque(Calque *c, sg_image *im, sg_view *vx, int *w, int *h) {
    detruire_image(im, vx, 0);
    *w = *h = 0;
    if (!c->px) return;
    *im = image_gpu(c->w, c->h, 1, SG_PIXELFORMAT_RG8, 1, c->px, (size_t)c->w * (size_t)c->h * 2, 0, "texte");
    *vx = vue_texture(*im);
    *w = c->w; *h = c->h;
}

static void maj_bandeau(int We, int He) {
    if (!(S.r.bandeau > 0)) { if (S.img[X_T1].id) detruire_image(&S.img[X_T1], &S.vx[X_T1], 0); S.t1w = S.t1h = 0; return; }
    char etoiles[200] = "", mesures[200] = "", a[64], b[64], m1[64], m2[64];
    if (S.app && S.nLues > 0) {
        Lf(m1, sizeof m1, "%1 M", nombre1(a, sizeof a, S.nLues / 1e6), 0, 0);
        Lf(m2, sizeof m2, "%1 M", nombre1(b, sizeof b, S.ciel.ne / 1e6), 0, 0);
        Lf(etoiles, sizeof etoiles, "%1 d'\xc3\xa9toiles affich\xc3\xa9" "es sur %2", m1, m2, 0);
    }
    if (S.app && (S.aideVisible || S.r.bandeauMesures > 0)) {
        char i[16], l[16], n[16];
        snprintf(i, sizeof i, "%d", (int)floor(S.ips + 0.5)); snprintf(l, sizeof l, "%d", S.lignesCalculees);
        snprintf(n, sizeof n, "%d", S.g.niveau + 1);
        Lf(mesures, sizeof mesures, "%1 i/s \xc2\xb7 %2 lignes \xc2\xb7 niveau %3", i, l, n);
    }
    Bandeau bd;
    memset(&bd, 0, sizeof bd);
    bd.version = S.r.bandeau >= 2 ? 2 : 1;
    bd.etoiles = etoiles; bd.mesures = mesures;
    char langue[96], quitter[64];
    if (S.app && S.aideVisible) {
        snprintf(langue, sizeof langue, "%s (%s)", L("langue suivante"), langue_nom());
        snprintf(quitter, sizeof quitter, "Q  %s", L("\xc3\x89" "chap"));
        const char *t[13] = { "\xe2\x86\x91", "\xe2\x86\x93", "L", "I", L("Espace"), "\xe2\x86\x92", "S", "N", "T", "V", "H  ?", "R", quitter };
        const char *qq[13] = { L("plus lumineux"), L("moins lumineux"), langue, L("afficher ou masquer les textes"), L("pause"),
                               L("\xc3\xa9tape suivante"), L("\xc3\xa9toile suivante"), L("n\xc3\xa9" "buleuse ou amas suivant"),
                               L("trou noir suivant"), L("travers\xc3\xa9" "e du catalogue"), L("aide"),
                               L("nouveau parcours au hasard"), L("quitter") };
        bd.naide = 13;
        for (int k = 0; k < 13; k++) { bd.touches[k] = t[k]; bd.quoi[k] = qq[k]; }
    }
    /* redessiné seulement si quelque chose a changé */
    char cle[2048];
    int o = snprintf(cle, sizeof cle, "%dx%d|%d|%s|%s|%d", We, He, bd.version, etoiles, mesures, bd.naide);
    for (int k = 0; k < bd.naide && o < (int)sizeof cle - 64; k++) o += snprintf(cle + o, sizeof cle - (size_t)o, "|%s", bd.quoi[k]);
    if (strcmp(cle, S.cleBandeau) == 0) return;
    snprintf(S.cleBandeau, sizeof S.cleBandeau, "%s", cle);
    texte_bandeau(&S.cBan, We, He, &bd);
    maj_calque(&S.cBan, &S.img[X_T1], &S.vx[X_T1], &S.t1w, &S.t1h);
}

/* ================================================================ une image (voir Rendu.draw) */
static void grille(long fils, int groupe, int *gx, int *gy, uint32_t *parRangee) {
    long groupes = (fils + groupe - 1) / groupe;
    if (groupes < 1) groupes = 1;
    long x = groupes < 32768 ? groupes : 32768;
    *gx = (int)x; *gy = (int)((groupes + x - 1) / x);
    *parRangee = (uint32_t)(x * groupe);
}

static void tailles(int We, int He) {
    int m = S.r.definitionMax > 0 ? (int)S.r.definitionMax : 1 << 30;
    int l = qualite()->lignes;
    if (l >= 1080 && He <= 1200 && He > l) l = He;    /* r28 : écran de 1 200 lignes : les siennes, sans agrandissement */
    if (l > m) l = m;
    if (l < 120) l = 120;
    int W = We, H = He;
    if (H > l) { W = (int)floor((double)We * l / He + 0.5); H = l; }
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    if (W != S.W || H != S.H || !S.tampon[R_ACC].id) {
        detruire_image(&S.img[X_HDR], &S.vx[X_HDR], &S.caHdr);
        detruire_image(&S.img[X_FIN], &S.vx[X_FIN], &S.caFin);
        if (S.vt[R_ACC].id) { sg_destroy_view(S.vt[R_ACC]); S.vt[R_ACC].id = 0; }
        if (S.tampon[R_ACC].id) { sg_destroy_buffer(S.tampon[R_ACC]); S.tampon[R_ACC].id = 0; }
        S.img[X_HDR] = image_gpu(W, H, 1, SG_PIXELFORMAT_RGBA16F, 1, 0, 0, 1, "lumiere");
        S.img[X_FIN] = image_gpu(W, H, 1, SG_PIXELFORMAT_RGBA8, 1, 0, 0, 1, "image");
        S.vx[X_HDR] = vue_texture(S.img[X_HDR]); S.caHdr = vue_cible(S.img[X_HDR]);
        S.vx[X_FIN] = vue_texture(S.img[X_FIN]); S.caFin = vue_cible(S.img[X_FIN]);
        S.tampon[R_ACC] = tampon_gpu(0, (size_t)W * (size_t)H * 12, 0, 0, "etoiles faibles");
        S.vt[R_ACC] = vue_tampon(S.tampon[R_ACC]);
        S.W = W; S.H = H; S.lignesCalculees = H;
    }
    /* r34 : le gaz coûte bien moins qu'un calcul en volume : deux fois plus de lignes, jusqu'à la définition de l'image */
    int g = S.avecGaz && S.r.nebuleusesGaz > 0, hn = g ? H : (H + 1) / 2, nl = qualite()->nebLignes > 120 ? qualite()->nebLignes : 120;
    if (g) nl *= 2;
    if (hn > nl) hn = nl;
    if (hn < 1) hn = 1;
    if (hn != S.hn || !S.img[X_NEB].id || S.wn != (int)fmax(floor((double)W * hn / H + 0.5), 1)) {
        detruire_image(&S.img[X_NEB], &S.vx[X_NEB], &S.caNeb);
        S.hn = hn; S.wn = (int)fmax(floor((double)W * hn / H + 0.5), 1);
        S.img[X_NEB] = image_gpu(S.wn, S.hn, 1, SG_PIXELFORMAT_RGBA16F, 1, 0, 0, 1, "nebuleuses");
        S.vx[X_NEB] = vue_texture(S.img[X_NEB]); S.caNeb = vue_cible(S.img[X_NEB]);
    }
}

static void appliquer(int slot, const void *p, size_t n) { sg_range r = { p, n }; sg_apply_uniforms(slot, &r); }

int rendu_image(int We, int He, const sg_swapchain *sw) {
    double maintenant = pf_secondes();
    if (S.g.finEchauffement == 0) S.g.finEchauffement = maintenant + 6;
    if (S.tPrec > 0 && maintenant - S.tPrec > 3) {     /* r39 : reprise après une pause (écran éteint) : on recompte */
        S.compteur = 0; S.tCompteur = maintenant; S.g.finEchauffement = fmax(S.g.finEchauffement, maintenant + 3);
    }
    double dt = S.tPrec == 0 ? 1.0 / 30 : borne(maintenant - S.tPrec, 1.0 / 240, 0.1);
    S.tPrec = maintenant;
    S.compteur++;
    if (S.tCompteur == 0) S.tCompteur = maintenant;
    if (maintenant - S.tCompteur >= 1) {
        S.ips = S.compteur / (maintenant - S.tCompteur); S.compteur = 0; S.tCompteur = maintenant;
        surveiller(maintenant);
        ecrire_journal(maintenant);
        long d[3];
        if (S.app) {                                  /* réglages relus dès qu'un fichier est enregistré (0.9) */
            dates(d);
            if (memcmp(d, S.datesFichiers, sizeof d) != 0) { relire(); annoncer(L("R\xc3\xa9glages relus")); }
        }
    }
    if (!S.enPause) voyage_avance(&S.v, dt);
    double temps = maintenant - S.debut;
    Camera cam = secouer(S.v.cam, temps);
    Camera av = (S.v.saut || S.enPause || !S.aCamPrec) ? cam : S.camPrec;
    S.v.saut = 0;
    S.camPrec = cam; S.aCamPrec = 1;
    double o = borne(S.r.obturateur, 0, 1);
    av.pos = v3_add(cam.pos, v3_mul(v3_sub(av.pos, cam.pos), o));
    av.avant = v3_norm(v3_add(cam.avant, v3_mul(v3_sub(av.avant, cam.avant), o)));
    av.droite = v3_norm(v3_add(cam.droite, v3_mul(v3_sub(av.droite, cam.droite), o)));
    av.haut = v3_cross(av.droite, av.avant);

    if (We < 1 || He < 1) return SORTIE_OK;
    tailles(We, He);
    int W = S.W, H = S.H;
    const Niveau *q = qualite();
    const Reglages *r = &S.r;
    double ech = H / 1080.0;
    double gamma = pow(0.97, S.niveau);
    double seuilLin = pow(r->seuil, 1 / gamma);
    double sigma = r->sigmaCoeur * ech;
    double var0 = sigma * sigma + 1.0 / 12;
    double var0Ref = r->sigmaCoeur * r->sigmaCoeur + 1.0 / 12;
    double expoRef = r->seuil * 2 * M_PI * var0Ref / pow(10, -0.4 * r->magnitudeLimite) * pow(1.25, S.niveau);
    double expo = expoRef * ech * ech;
    double focale = W * 0.5 / tan(r->champ * M_PI / 360);
    double cellule = fmax(r->complementCelluleAL, 5) * PC_PAR_AL;
    double rayonC = fmax(r->complementRayonAL, 1) * PC_PAR_AL;
    int demiGrille = r->complement > 0 && q->complement > 0 ? (int)fmin(ceil(rayonC / cellule) + 1, 40) : 0;
    /* r24 : tache complète seulement pour une étoile qui se voit (avant : 0,15). r26 : aux niveaux 0 à 3 ce sont
       les taches qui coûtent (Mac mini 2012) : seuil relevé (le Mac le règle sur le compte des taches, qu'on n'a pas ici) */
    double partBrillante = q->n <= 1 ? 8.0 : (q->n <= 3 ? 3.0 : 1.0);
    double margeHalo = 400.0 * ech;
    double tanX = (W * 0.5 + margeHalo) / focale, tanY = (H * 0.5 + margeHalo) / focale;
    double mBase = -2.5 * log10(K0 * seuilLin / expoRef);
    /* r40 (Alex : des chutes d'images par seconde « au moment de tourner la caméra ») : pendant un virage chaque étoile s'étale en une
       traînée, et sa lumière avec : les plus faibles passent sous le seuil visible mais coûtaient autant, et plus (une traînée, c'est
       plus de pixels). On ne les lit plus : la magnitude limite recule de ce que la traînée leur fait perdre (aux 4/5, par prudence).
       En vol droit, la traînée est nulle : rien ne change. Même calcul : Rendu.swift. */
    double trainee = focale * acos(borne(v3_dot(cam.avant, av.avant), -1, 1));
    mBase -= 2.0 * log10(fmax(trainee / sqrt(2 * M_PI * var0), 1));
    double voulu = r->etoilesMax > 0 ? fmin(r->etoilesMax, S.g.plafond) : S.g.plafond;       /* r40 : le plafond se règle seul (regul_seconde) */
    long budget = (long)borne(isfinite(voulu) ? voulu : 4e6, 1e5, 2e9);
    if (budget > S.ciel.ne) budget = S.ciel.ne;
    VueC vue = { focale, expo, seuilLin, var0, (double)H };
    int nSel, lues, nLueurs;
    double k;
    choisir_feuilles(&cam, &av, tanX, tanY, mBase, r->gainDiffus, budget, &vue, &nSel, &lues, &k, &nLueurs);
    S.nLues = lues;
    Pinceau ph = { expo, seuilLin, var0, ech, r->halo1Poids, pow(r->halo1Sigma * ech, 2), r->halo2Poids,
                   pow(r->halo2Sigma * ech, 2), r->haloLum, r->haloLumRef, r->haloLumMax, r->contraste,
                   r->tailleRefAL * PC_PAR_AL * ech, r->diametreMax * ech };
    Cible objet;
    cibles(&objet, &cam, W, H, focale, temps, &ph);

    Uniformes u;
    memset(&u, 0, sizeof u);
    u.pos = f4(cam.pos.x, cam.pos.y, cam.pos.z, 0); u.droite = f4(cam.droite.x, cam.droite.y, cam.droite.z, 0);
    u.haut = f4(cam.haut.x, cam.haut.y, cam.haut.z, 0); u.avant = f4(cam.avant.x, cam.avant.y, cam.avant.z, 0);
    u.posAv = f4(av.pos.x, av.pos.y, av.pos.z, 0); u.droiteAv = f4(av.droite.x, av.droite.y, av.droite.z, 0);
    u.hautAv = f4(av.haut.x, av.haut.y, av.haut.z, 0); u.avantAv = f4(av.avant.x, av.avant.y, av.avant.z, 0);
    u.p0 = f4(W, H, focale, expo);
    u.p1 = f4(seuilLin, var0, r->halo1Poids, pow(r->halo1Sigma * ech, 2));
    u.p2 = f4(r->halo2Poids, pow(r->halo2Sigma * ech, 2), r->gainDiffus, r->saturation);
    u.p3 = f4(r->tailleRefAL * PC_PAR_AL * ech, r->diametreMax * ech, 400 * ech, partBrillante);
    u.p4 = f4(r->haloLum, r->haloLumRef, r->haloLumMax, r->contraste);
    u.p5 = f4(q->effets ? r->aigrettes : 0, r->aigrettesLongueur * ech, r->aigrettesMagnitude, r->aigrettesAngle * M_PI / 180);
    u.p6 = f4(q->effets ? r->reflets : 0, r->refletsMagnitude, k * ech * ech, r->rougeur);
    u.p7 = f4(cellule, rayonC, S.ciel.densiteLocale * r->complement * q->complement * S.jeu.complement, S.ciel.catalogueLimite);
    u.p8 = f4(r->extinctionKpc / 1000, S.ciel.partNainesBlanches, S.ciel.precisionFaibles, S.ciel.precisionBrillantes);
    u.p9 = objet.p9; u.p10 = objet.p10;
    u.p11 = f4(objet.p11.x, objet.p11.y, ech, objet.p11.w);
    u.p12 = f4(cam.pos.x - av.pos.x, cam.pos.y - av.pos.y, cam.pos.z - av.pos.z, S.hn);
    u.n0 = (U4){ (uint32_t)lues, (uint32_t)S.capaciteTaches, MAX_COMPLEMENT, (uint32_t)demiGrille };
    u.n1 = (U4){ (uint32_t)nSel, (uint32_t)W, (uint32_t)H, objet.motVise };
    /* r23 : halos selon les règles du jeu (p13.x : plus bleue que ; p13.w : plus lumineuse que ; p18.w : plus
       brillante à l'écran que), sauf halos_jeu = 0 (toutes les étoiles, comme avant) */
    int hj = r->halosJeu > 0;
    int hb = q->n <= 1;              /* r26 : niveaux 0 et 1 : halo pour les seules étoiles brillantes à l'œil (magnitude < 3) */
    /* r40 : moins de halos quand la performance manque (crans du régulateur) : à chaque cran, il faut une étoile plus bleue d'une
       demi-unité de B-V, ou plus brillante de 0,8 magnitude. Même calcul : Rendu.swift. */
    double cr = S.g.halos, hbv = hj ? S.jeu.haloBV : 9, hmag = hb ? 3 : (hj ? S.jeu.haloMag : -99);
    if (cr > 0) { hbv = fmin(hbv, 1.8) - 0.5 * cr; if (hmag > -50) hmag -= 0.8 * cr; }
    u.p13 = f4(hb ? -9 : hbv, fmax(r->saturationHalos, 0), objet.p13.z, hb ? -99 : (hj ? S.jeu.haloAbsolue : -99));
    u.p14 = objet.p14; u.p15 = objet.p15; u.p16 = objet.p16; u.n2 = objet.n2; u.n2.w = (uint32_t)(dt * 1e6); u.p17 = objet.p17; u.p18 = objet.p18;
    u.p18.w = (float)hmag;
    /* r23 : ce que le catalogue du jeu a gardé de Gaia DR4 (le complément comble le reste) ; les 4 bulles les
       plus proches de la caméra (w = 1 : bulle présente) */
    u.p19 = f4(S.jeu.compMag, S.jeu.compSoleil, S.jeu.compAbsolue, S.jeu.compBulle);
    {
        F4 *b4 = u.bulles;
        double d4[4] = { 1e300, 1e300, 1e300, 1e300 };
        for (int i = 0; i < 4; i++) b4[i] = f4(0, 0, 0, 0);
        for (int i = 0; i < S.jeu.nbulles && S.jeu.compBulle > 0; i++) {
            const float *q3 = S.jeu.bulles[i];
            double dx = q3[0] - cam.pos.x, dy = q3[1] - cam.pos.y, dz = q3[2] - cam.pos.z, d2 = dx * dx + dy * dy + dz * dz;
            int k = 3;
            if (d2 >= d4[3]) continue;
            while (k > 0 && d4[k - 1] > d2) { d4[k] = d4[k - 1]; b4[k] = b4[k - 1]; k--; }
            d4[k] = d2; b4[k] = f4(q3[0], q3[1], q3[2], 1);
        }
    }

    /* ---------- le gaz des nébuleuses (r34), du fond vers l'avant ; r36 : avant les étoiles, que sa poussière éteint (passe, commun.inc) */
    int gaz = S.avecGaz && r->nebuleusesGaz > 0 && r->nebuleuses > 0 && q->nebLignes > 0, avecNebuleuses = 0;
    if (gaz) {
        double devant[2];
        int n = gaz_image(&S.gaz, &cam, W, H, focale, r->nebuleuses / 12 * pow(1.25, S.niveau - 6), fmin(1, q->nebPas / 128), S.gazCalques, S.gazCPU, GAZ_MAX, devant);
        if (n > 0) {
            u.haut.w = (float)devant[0]; u.avant.w = (float)devant[1];
            sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { S.gazCPU, (size_t)n * GAZ_F * 4 }, .dst.buffer = S.tampon[R_GAZ] });
            sg_pass pn;
            memset(&pn, 0, sizeof pn);
            pn.action.colors[0].load_action = SG_LOADACTION_CLEAR;
            pn.attachments.colors[0] = S.caNeb;
            pn.label = "gaz";
            sg_begin_pass(&pn);
            sg_apply_pipeline(S.pip[P_GAZ]);
            lier_appliquer(P_GAZ);
            appliquer(0, &u, sizeof u);
            sg_draw(0, 4, n);
            sg_end_pass();
            avecNebuleuses = 1;
        }
    }

    /* ---------- calcul : étoiles faibles à zéro, compteurs à zéro, complément procédural, tri des étoiles */
    if (nSel > 0) sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { S.selCPU, (size_t)nSel * 8 }, .dst.buffer = S.tampon[R_SEL] });
    else sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { S.selCPU, 8 }, .dst.buffer = S.tampon[R_SEL] });
    sg_begin_pass(&(sg_pass){ .compute = true, .label = "calcul" });
    {
        int gx, gy;
        uint32_t rangee;
        long n = (long)W * H * 3;
        grille(n, 256, &gx, &gy, &rangee);
        float ef[4];
        uint32_t nn = (uint32_t)n;
        memcpy(&ef[0], &nn, 4); memcpy(&ef[1], &rangee, 4); ef[2] = ef[3] = 0;
        sg_apply_pipeline(S.pip[P_EFFACER]);
        lier_appliquer(P_EFFACER);
        appliquer(0, ef, 16);
        sg_dispatch(gx, gy, 1);
    }
    sg_apply_pipeline(S.pip[P_RAZ]);
    lier_appliquer(P_RAZ);
    sg_dispatch(1, 1, 1);
    if (demiGrille > 0) {
        long cote = 2 * demiGrille + 1;
        sg_apply_pipeline(S.pip[P_COMPLEMENT]);
        lier_appliquer(P_COMPLEMENT);
        appliquer(0, &u, sizeof u);
        sg_dispatch((int)((cote * cote * cote + 63) / 64), 1, 1);
    }
    {
        long fils = (long)lues + MAX_COMPLEMENT + 3;
        int gx, gy;
        uint32_t rangee;
        grille(fils, 256, &gx, &gy, &rangee);
        Uniformes ut = u;
        ut.n2.z = rangee;
        sg_apply_pipeline(S.pip[P_TRIER]);
        lier_appliquer(P_TRIER);
        appliquer(0, &ut, sizeof ut);
        sg_dispatch(gx, gy, 1);
    }
    sg_apply_pipeline(S.pip[P_BORNER]);
    lier_appliquer(P_BORNER);
    appliquer(0, &u, sizeof u);
    sg_dispatch(1, 1, 1);
    sg_end_pass();

    /* ---------- passe 1 : accumulation de la lumière */
    if (nLueurs > 0)
        sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { S.lueursCPU, (size_t)nLueurs * 32 }, .dst.buffer = S.tampon[R_LUEURS] });
    sg_pass pass;
    memset(&pass, 0, sizeof pass);
    pass.action.colors[0].load_action = SG_LOADACTION_CLEAR;
    pass.action.colors[0].clear_value = (sg_color){ 0, 0, 0, 0 };
    pass.attachments.colors[0] = S.caHdr;
    pass.label = "lumiere";
    sg_begin_pass(&pass);
    if (S.ciel.ng > 0) {
        sg_apply_pipeline(S.pip[P_GAL]);
        lier_appliquer(P_GAL);
        appliquer(0, &u, sizeof u);
        sg_draw(0, 4, S.ciel.ng);
    }
    if (nLueurs > 0) {
        sg_apply_pipeline(S.pip[P_LUEUR]);
        lier_appliquer(P_LUEUR);
        appliquer(0, &u, sizeof u);
        sg_draw(0, 4, nLueurs);
    }
    static const int indirects[3][2] = { { P_ETOILE, 16 }, { P_AIGR, 32 }, { P_REFL, 48 } };
    for (int i = 0; i < 3; i++) {
        sg_apply_pipeline(S.pip[indirects[i][0]]);
        lier_appliquer(indirects[i][0]);
        appliquer(0, &u, sizeof u);
        sg_draw_indirect(S.tampon[R_ARGS], indirects[i][1]);
    }
    if (objet.nd > 0) {
        sg_apply_pipeline(S.pip[P_DISQUE]);
        lier_appliquer(P_DISQUE);
        for (int i = 0; i < objet.nd; i++) {
            appliquer(0, &u, sizeof u); appliquer(1, &objet.disques[i], sizeof(DisqueU));
            appliquer(2, &u, sizeof u); appliquer(3, &objet.disques[i], sizeof(DisqueU));
            sg_draw(0, 4, 1);
        }
    }
    sg_end_pass();

    /* ---------- passe 1 bis : nébuleuses calculées en volume (nebuleuses_gaz = 0), à demi-résolution */
    if (!gaz && S.avecNebs && r->nebuleuses > 0 && q->nebLignes > 0) {
        double tx = W * 0.5 / focale, ty = H * 0.5 / focale;
        for (int i = 0; i < S.nebs.n; i++) {
            Nebuleuse *nb = &S.nebs.l[i];
            if (!nebuleuse_visible(nb->sphereCentre, nb->sphereRayon, &cam, tx, ty)) continue;
            if (!avecNebuleuses) {
                sg_pass pn = pass;
                pn.attachments.colors[0] = S.caNeb;
                pn.label = "nebuleuses";
                sg_begin_pass(&pn);
                sg_apply_pipeline(S.pip[P_NEB]);
                avecNebuleuses = 1;
            }
            ParamNebuleuse p = nb->p;
            p.v[11].x = (float)(r->nebuleuses * expo / (focale * focale));
            p.v[11].y = (float)borne(fmin(r->nebuleusesPas, q->nebPas), 16, 512);
            S.vx[X_IMG] = S.vxNebs[i];
            lier_appliquer(P_NEB);
            appliquer(0, &u, sizeof u); appliquer(1, &p, sizeof p);
            sg_draw(0, 3, 1);
        }
        if (avecNebuleuses) sg_end_pass();
    }

    /* ---------- passe 2 : lumière -> valeurs d'écran (image calculée, W × H) */
    double gainVL = 0, lod = 0, fondu = 0;
    V3 oVL = v3(0, 0, 0);
    double gammaVL = pow(0.97, S.niveau + r->voieLacteeDecalage);
    if (S.img[X_VL].id && r->voieLactee > 0) {
        double degParPixel = 180 / (M_PI * focale);
        gainVL = ECHELLE_VL * degParPixel * degParPixel * expo * pow(1.25, r->voieLacteeDecalage) * r->voieLactee;
        lod = fmax(0, log2((1 / focale) / (2 * M_PI / S.vlL)));
        oVL = v3_mul(cam.pos, 1 / (fmax(r->voieLacteeRayonAL, 1000) * PC_PAR_AL));
        fondu = borne((0.98 - v3_len(oVL)) / 0.08, 0, 1);
    }
    double lodCentre = fmax(0, log2((1 / focale) / (S.avecCentre ? S.cgTexel : 1)));
    UniformesFinal uf;
    memset(&uf, 0, sizeof uf);
    uf.p0 = f4(S.image % 65536, 0, W, H);
    uf.p1 = f4(gamma, focale, gainVL, lod);
    uf.droite = f4(cam.droite.x, cam.droite.y, cam.droite.z, r->voieLacteeCouleur);
    uf.haut = f4(cam.haut.x, cam.haut.y, cam.haut.z, gammaVL);
    uf.avant = f4(cam.avant.x, cam.avant.y, cam.avant.z, fmod(temps, 3600));
    uf.pos = f4(oVL.x, oVL.y, oVL.z, fondu);
    uf.ha = f4(!S.img[X_HA].id || !q->halpha ? 0 : fmax(r->halpha, 0),
               !S.img[X_HA].id ? 0 : lod - log2((double)(S.vlL ? S.vlL : 1) / S.haL), W, H);
    uf.tn0 = objet.tn[0]; uf.tn1 = objet.tn[1]; uf.tn2 = objet.tn[2]; uf.tn3 = objet.tn[3]; uf.tn4 = objet.tn[4];
    F4 zero = f4(0, 0, 0, 0);
    uf.fl0 = q->effets ? objet.fl[0] : zero; uf.fl1 = objet.fl[1]; uf.fl2 = objet.fl[2];
    uf.fl3 = q->effets && objet.fl[0].z > 0 ? objet.fl[3] : zero;
    uf.cg0 = f4(S.cgH1[0], S.cgH1[1], S.cgH1[2], lodCentre);
    uf.cg1 = f4(S.cgH2[0], S.cgH2[1], S.cgH2[2], r->centreGalactique);
    uf.cg2 = f4(S.cgC[0], S.cgC[1], S.cgC[2], S.avecCentre && r->centreGalactique > 0 ? 1 : 0);
    uf.fl4 = q->effets ? objet.fl[4] : zero; uf.fl5 = objet.fl[5]; uf.fl6 = objet.fl[6]; uf.fl7 = q->effets ? objet.fl[7] : zero;
    uf.fm0 = q->effets ? objet.fm[0] : zero; uf.fm1 = objet.fm[1]; uf.fm2 = objet.fm[2];
    uf.fm4 = objet.fm[4]; uf.fm5 = objet.fm[5]; uf.fm6 = objet.fm[6]; uf.fm7 = objet.fm[7];
    uf.fn0 = q->effets ? objet.fn[0] : zero; uf.fn1 = objet.fn[1]; uf.fn2 = objet.fn[2];
    uf.fn4 = objet.fn[4]; uf.fn5 = objet.fn[5]; uf.fn6 = objet.fn[6]; uf.fn7 = objet.fn[7];
    uf.cs0 = objet.cs[0]; uf.cs1 = objet.cs[1]; uf.cs2 = objet.cs[2]; uf.cs3 = objet.cs[3]; uf.cs4 = objet.cs[4];
    uf.cs5 = objet.cs[5]; uf.cs6 = objet.cs[6];
    S.image++;
    S.dernierTrou = objet.trou;
    if (uf.fl3.x > 0.5f) {                           /* point le plus brillant du disque d'un trou noir (0.9) */
        sg_begin_pass(&(sg_pass){ .compute = true, .label = "point chaud" });
        sg_apply_pipeline(S.pip[P_CHAUD]);
        lier_appliquer(P_CHAUD);
        appliquer(0, &uf, sizeof uf);
        sg_dispatch(8, 8, 1);
        sg_apply_pipeline(S.pip[P_CHAUD_TOTAL]);
        lier_appliquer(P_CHAUD_TOTAL);
        appliquer(0, &uf, sizeof uf);
        sg_dispatch(1, 1, 1);
        sg_end_pass();
    }
    sg_view gardeNeb = S.vx[X_NEB], gardeVL = S.vx[X_VL], gardeHA = S.vx[X_HA], gardeCG = S.vx[X_CG];
    if (!avecNebuleuses) S.vx[X_NEB] = S.vNoir;
    if (!S.vx[X_VL].id) S.vx[X_VL] = S.vNoir;
    if (!S.vx[X_HA].id) S.vx[X_HA] = S.vVide;
    if (!S.vx[X_CG].id) S.vx[X_CG] = S.vVide;
    sg_pass pf = pass;
    pf.attachments.colors[0] = S.caFin;
    pf.label = "final";
    sg_begin_pass(&pf);
    sg_apply_pipeline(S.pip[P_FINAL]);
    lier_appliquer(P_FINAL);
    appliquer(0, &uf, sizeof uf);
    sg_draw(0, 3, 1);
    sg_end_pass();
    S.vx[X_NEB] = gardeNeb; S.vx[X_VL] = gardeVL; S.vx[X_HA] = gardeHA; S.vx[X_CG] = gardeCG;

    /* ---------- textes (4 fois par seconde au plus) ; bandeau (une fois par seconde, ou dès qu'il change) */
    double echelle = He / 1080.0;
    int avecTexte = S.texteVisible && r->texte > 0;
    int avecMessage = maintenant < S.finMessage;
    if ((avecTexte || avecMessage) && maintenant - S.tTexte > 0.25) {
        S.tTexte = maintenant;
        char lignes[12][160];
        int n = avecTexte ? voyage_lignes(&S.v, S.app, lignes, 11) : 0;
        if (avecMessage) memcpy(lignes[n++], S.message, sizeof S.message);
        char cle[2048];
        int oc = snprintf(cle, sizeof cle, "%d|%d", He, n);
        for (int i = 0; i < n && oc < (int)sizeof cle - 170; i++) oc += snprintf(cle + oc, sizeof cle - (size_t)oc, "|%s", lignes[i]);
        if (strcmp(cle, S.cleAnnonces) != 0) {
            snprintf(S.cleAnnonces, sizeof S.cleAnnonces, "%s", cle);
            texte_annonces(&S.cAnn, lignes, n, r->tailleTexte * echelle);
            maj_calque(&S.cAnn, &S.img[X_T0], &S.vx[X_T0], &S.t0w, &S.t0h);
        }
    }
    if (maintenant - S.tBandeau >= 1 || !S.cleBandeau[0]) { S.tBandeau = maintenant; maj_bandeau(We, He); }
    float opacite = 0;
    if ((avecTexte || avecMessage) && S.img[X_T0].id) opacite = (float)(0.85 * (avecMessage ? 1 : voyage_opacite_texte(&S.v)));
    double marge = 28 * echelle;
    double bas = r->bandeau > 0 ? 0.055 * He : 0;
    float af[12] = { (float)We, (float)He, opacite, S.img[X_T1].id ? 1.0f : 0.0f,
                     (float)marge, (float)(He - marge - bas - S.t0h), (float)S.t0w, (float)S.t0h,
                     0, (float)(He - S.t1h), (float)S.t1w, (float)S.t1h };
    sg_view gT0 = S.vx[X_T0], gT1 = S.vx[X_T1];
    if (!S.vx[X_T0].id) S.vx[X_T0] = S.vVideRG;
    if (!S.vx[X_T1].id) S.vx[X_T1] = S.vVideRG;
    sg_pass pe;
    memset(&pe, 0, sizeof pe);
    pe.action.colors[0].load_action = SG_LOADACTION_DONTCARE;
    pe.swapchain = *sw;
    pe.label = "affichage";
    sg_begin_pass(&pe);
    sg_apply_pipeline(S.pip[P_AFF]);
    lier_appliquer(P_AFF);
    appliquer(0, af, sizeof af);
    sg_draw(0, 3, 1);
    sg_end_pass();
    S.vx[X_T0] = gT0; S.vx[X_T1] = gT1;
    sg_commit();
    return SORTIE_OK;
}
