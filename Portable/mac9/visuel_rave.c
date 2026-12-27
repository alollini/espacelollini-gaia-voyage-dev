/* Gaia r32 — le dessin par RAVE quand Mac OS en propose un moteur (demande d'Alex, 26 déc. 2026) ; le processeur sinon.
   r36 (Alex) : le même choix pour les trois affichages du monde : l'orbite, l'animation avec ses essais, le visuel de la fin. On voit
   lequel sert : par RAVE, plus d'étoiles, un ciel lisse dans les virages et des nébulosités transparentes ; rien de tout cela par le processeur.
   Choix : le premier moteur qui n'est pas le logiciel d'Apple (notre dessin par le processeur est plus rapide que lui, et il ne sait pas
   la transparence), qui sait les textures et le mélange OpenGL. Dessin direct à l'écran, tampon double, sans tampon de profondeur.
   Tout refus (contexte, texture, mémoire, exception rattrapée par essayer.c) ramène au processeur, jusqu'à la fin du programme.
   Classic : RAVEOGL dessine par OpenGL ; sans OpenGL pour Mac OS 9 dans le Dossier Système, il appelle une fonction absente (adresse 0) et
   plante (PP l'a vu aussi : avec elle, il dessine 80 à 155 images/s). On regarde donc d'abord si OpenGLLibrary est là. */
#include <Quickdraw.h>
#include <Windows.h>
#include <Memory.h>
#include <OSUtils.h>
#include "commun_mac9.h"
#include "../noyau.h"
#include "../maths.h"
#include "../plateforme.h"
#include "visuel3d.inc"

typedef struct { long left, right, top, bottom; } QARect;
typedef struct { long type; long m[5]; } QADevice;
typedef struct { long type; RgnHandle rgn; } QAClip;
typedef struct { long width, height, rowBytes; void *pixmap; } QAImage;

static V3 v;
static void *moteur = 0;
static char nom_moteur[64];
static RgnHandle decoupe = 0;
static char note[200];                               /* r36 : au journal : comment ce moteur dessine le plus vite */
static const char *refus = "";
static struct {
    void *(*premier)(const QADevice *);
    void *(*suivant)(const QADevice *, const void *);
    long (*gestalt)(const void *, long, void *);
    long (*ctxNeuf)(const QADevice *, const QARect *, const QAClip *, const void *, unsigned long, QAContexte **);
    void (*ctxFin)(QAContexte *);
    long (*texNeuve)(const void *, unsigned long, long, const QAImage *, void **);
    long (*texDetacher)(const void *, void *);
    void (*texFin)(const void *, void *);
} qa;

static void fermer(void) {
    int i;
    for (i = 0; i < V3_TUILES; i++) if (v.ciel[i]) { qa.texFin(moteur, v.ciel[i]); v.ciel[i] = 0; }
    if (v.gaz) { qa.texFin(moteur, v.gaz); v.gaz = 0; }
    for (i = 0; i < V3_HALOS; i++) if (v.halo[i]) { qa.texFin(moteur, v.halo[i]); v.halo[i] = 0; }
    if (v.ctx) { qa.ctxFin(v.ctx); v.ctx = 0; }
    if (v.envoi && v.envoi != v.ton) pf_free(v.envoi);
    v.envoi = 0;
    if (v.ton) { pf_free(v.ton); v.ton = 0; }
    if (v.vues) { pf_free(v.vues); v.vues = 0; }
    if (v.points) { pf_free(v.points); v.points = 0; }
    if (decoupe) { DisposeRgn(decoupe); decoupe = 0; }
}
static int non(const char *pourquoi) { refus = pourquoi; fermer(); return 0; }
static void *texture(u32 *pixels, int cote, int genre) {
    QAImage im;
    void *t = 0;
    im.width = cote; im.height = cote; im.rowBytes = cote * 4; im.pixmap = pixels;
    if (qa.texNeuve(moteur, 0, genre /* kQAPixel_RGB32 = 3, _ARGB32 = 4 */, &im, &t) != 0 || !t) return 0;
    if (qa.texDetacher && qa.texDetacher(moteur, t) != 0) { qa.texFin(moteur, t); return 0; }       /* le moteur garde sa copie */
    return t;
}
static void appareil(QADevice *a) { int i; for (i = 0; i < 5; i++) a->m[i] = 0; a->type = 1; a->m[0] = (long)GetMainDevice(); }      /* kQADeviceGDevice */
static int eclat = 0;
static int chercher(void) {                          /* un moteur qui convient ? sinon « refus » dit pourquoi */
    QADevice app;
    void *m;
    int i;
    moteur = 0; eclat = 0;
    gaia_etape("RAVE, recherche d'un moteur");
    qa.premier = (void *(*)(const QADevice *))mac9_rave("QADeviceGetFirstEngine");
    qa.suivant = (void *(*)(const QADevice *, const void *))mac9_rave("QADeviceGetNextEngine");
    qa.gestalt = (long (*)(const void *, long, void *))mac9_rave("QAEngineGestalt");
    qa.ctxNeuf = (long (*)(const QADevice *, const QARect *, const QAClip *, const void *, unsigned long, QAContexte **))mac9_rave("QADrawContextNew");
    qa.ctxFin = (void (*)(QAContexte *))mac9_rave("QADrawContextDelete");
    qa.texNeuve = (long (*)(const void *, unsigned long, long, const QAImage *, void **))mac9_rave("QATextureNew");
    qa.texDetacher = (long (*)(const void *, void *))mac9_rave("QATextureDetach");
    qa.texFin = (void (*)(const void *, void *))mac9_rave("QATextureDelete");
    if (!qa.premier || !qa.suivant || !qa.gestalt || !qa.ctxNeuf || !qa.ctxFin || !qa.texNeuve || !qa.texFin) { refus = "RAVE absent de ce Mac OS"; return 0; }
    appareil(&app);
    refus = "aucun moteur RAVE autre que le logiciel d'Apple";
    for (m = qa.premier(&app); m; m = qa.suivant(&app, m)) {
        static unsigned char nom[260];
        long options = 0, vendeur = -1, ident = -1, l = 0;
        qa.gestalt(m, 0, &options); qa.gestalt(m, 2, &vendeur); qa.gestalt(m, 3, &ident);
        if (vendeur == 0 && ident == 0) continue;
        if ((options & 0x202) != 0x202) { refus = "le moteur RAVE n'a pas les textures et le melange OpenGL"; continue; }      /* kQAOptional_Texture, _OpenGL */
        nom[0] = 0;
        if (qa.gestalt(m, 5, &l) == 0 && l > 0 && l < 250) qa.gestalt(m, 6, nom);
        for (i = 0; i < 63 && nom[i]; i++) nom_moteur[i] = nom[i] >= 32 && nom[i] < 127 ? (char)nom[i] : '?';
        nom_moteur[i] = 0;
        if (mac9_est_raveogl(nom_moteur) && !mac9_opengl(0)) { refus = "OpenGLLibrary manque pour RAVE"; continue; }
        if (nom_moteur[0] == 'S' && nom_moteur[1] == 'h' && (options & 8)) eclat = mac9_eclat3d();       /* le moteur de SSS ; 8 : kQAOptional_TextureColor */
        moteur = m;
        return 1;
    }
    return 0;
}
static int ouvrir(Rendu *r, const Ciel *c, int *W, int *H) {
    QADevice app;
    QARect z;
    QAClip k;
    Rect rz;
    GDHandle gd = GetMainDevice();
    u32 *pixels;
    u16 *u;
    int i;
    v.ctx = 0;
    if (!moteur && !chercher()) return 0;
    refus = "";
    appareil(&app);
    v.W = *W & ~1; v.H = *H & ~1;
    if (v.W > 3000 || v.H > 2000) return non("ecran trop grand");
    v.ton = (u16 *)pf_alloc(65536UL * sizeof(u16)); v.vues = (EtoileVue *)pf_alloc(sizeof(EtoileVue) * V3_ETOILES);
    v.points = (QAVGouraud *)pf_alloc(sizeof(QAVGouraud) * V3_PAQUET);
    decoupe = NewRgn();
    if (!v.ton || !v.vues || !v.points || !decoupe) return non("memoire insuffisante");
    gaia_etape("RAVE, QADrawContextNew du visuel");
    z.left = ((**gd).gdRect.right - (**gd).gdRect.left - v.W) / 2; z.top = ((**gd).gdRect.bottom - (**gd).gdRect.top - v.H) / 2;
    z.right = z.left + v.W; z.bottom = z.top + v.H;
    SetRect(&rz, (short)z.left, (short)z.top, (short)z.right, (short)z.bottom);
    RectRgn(decoupe, &rz);
    k.type = 0; k.rgn = decoupe;
    if (qa.ctxNeuf(&app, &z, &k, moteur, 1 | 4 /* kQAContext_NoZBuffer, _DoubleBuffer */, &v.ctx) != 0) v.ctx = 0;
    if (!v.ctx || !v.ctx->setInt || !v.ctx->setPtr || !v.ctx->drawTriTexture || !v.ctx->drawVGouraud || !v.ctx->renderStart || !v.ctx->renderEnd)
        return non("contexte RAVE refuse");
    if (v.ctx->setFloat) { v.ctx->setFloat(v.ctx, 1, 1.0f); v.ctx->setFloat(v.ctx, 2, 0.0f); v.ctx->setFloat(v.ctx, 3, 0.0f); v.ctx->setFloat(v.ctx, 4, 0.0f); }
    v.ctx->setInt(v.ctx, 0, 0);                      /* kQATag_ZFunction : aucune */
    anim_tons(v.ton);
    v.envoi = v.ton;
    if (eclat > 100 && (u = (u16 *)pf_alloc(65536UL * sizeof(u16))) != 0) { v.envoi = u; v3_eclat(&v, eclat); }
    v3_preparer(&v, r);
    v.t_gaz = 0.0;
    gaia_etape("RAVE, textures du visuel");
    pixels = (u32 *)pf_alloc((unsigned long)V3_TUILE * V3_TUILE * 4);
    if (!pixels) return non("memoire insuffisante");
    for (i = 0; i < V3_TUILES; i++) { v3_pixels_ciel(&v, c, i, pixels); if (!(v.ciel[i] = texture(pixels, V3_TUILE, 3))) break; }
    if (i == V3_TUILES) for (i = 0; i < V3_HALOS; i++) { v3_pixels_halo(&v, i, pixels); if (!(v.halo[i] = texture(pixels, V3_COTE, 3))) { i = -1; break; } }
    else i = -1;
    if (i >= 0 && c->nneb) { v3_preparer_gaz(&v, c, v.envoi != v.ton ? eclat : 100); v3_pixels_gaz(pixels); v.gaz = texture(pixels, V3_GAZ, 4); }      /* refusée : sans nébuleuses */
    pf_free(pixels);
    if (i < 0) return non("textures RAVE refusees");
    {
        double ms[4];
        Texte t;
        gaia_etape("RAVE, la facon la plus rapide");
        if (!v3_mesurer(&v, ms)) return non("contexte RAVE perdu a l'essai");
        t_init(&t, 260);
        t_ajout(&t, "etoiles par "); t_ajout(&t, v.carres ? "carres" : "points"); t_ajout(&t, " (ms les 9000 : points "); t_reel(&t, ms[0], 1); t_ajout(&t, ", carres "); t_reel(&t, ms[1], 1);
        t_ajout(&t, ") ; textures "); t_ajout(&t, v.lots ? "par lots" : "une a une"); t_ajout(&t, " (ms les 1800 : une a une "); t_reel(&t, ms[2], 1); t_ajout(&t, ", par lots "); t_reel(&t, ms[3], 1); t_ajout(&t, ")");
        for (i = 0; i < 199 && i < t.n; i++) note[i] = t.b[i];
        note[i] = 0;
        pf_free(t.b);
    }
    *W = v.W; *H = v.H;
    gaia_etape("RAVE, le visuel");
    return 1;
}
static int image(Rendu *r, const Ciel *c, const Camera *cam, Temps *t) { v.part_gaz = sonde_gaz; return v3_image(&v, r, c, cam, t); }
static const Dessin dessin = {ouvrir, image, fermer, nom_moteur, note};

/* r36 : pour l'orbite, l'animation et le visuel : par RAVE si possible, sinon par le processeur. « par » (120 caractères) : ce qui a dessiné */
static const char *interdit = 0;                     /* RAVE a échoué une fois : plus dans ce lancement */
static char pourquoi[100];
static int (*travail)(void);
static int code;
static void essai(void *p) { (void)p; code = travail(); }
static void ecrire_par(char *par, int rave, const char *raison) {
    Texte t;
    int i;
    t_init(&t, 200);
    t_ajout(&t, rave ? "RAVE, " : "processeur"); if (rave) t_ajout(&t, nom_moteur); else if (raison[0]) { t_ajout(&t, " ("); t_ajout(&t, raison); t_ajout(&t, ")"); }
    for (i = 0; i < 119 && i < t.n; i++) par[i] = t.b[i];
    par[i] = 0;
    pf_free(t.b);
}
static void interdire(const char *mots) { int i; for (i = 0; i < 99 && mots[i]; i++) pourquoi[i] = mots[i]; pourquoi[i] = 0; interdit = pourquoi; }
static int trouve;
static void recherche(void *p) { (void)p; trouve = chercher(); }
int rave_prevoir(char *par) {                        /* 1 : un moteur convient ; avant de dessiner, pour le dire à l'écran */
    char mots[100];
    if (interdit) { ecrire_par(par, 0, interdit); return 0; }
    trouve = 0;
    if (mac9_essayer(recherche, 0, mots, 0)) { trouve = 0; interdire(mots); refus = interdit; }
    ecrire_par(par, trouve, refus);
    return trouve;
}
int rave_dessiner(int (*f)(void), char *par) {
    Texte t;
    int exception;
    char mots[100];
    if (rave_prevoir(par)) {
        t_init(&t, 1400);
        travail = f; code = 0; sonde_rave = 0; refus = "";
        sonde_dessin = &dessin;
        exception = mac9_essayer(essai, 0, mots, &t);
        sonde_dessin = 0;
        if (exception) mac9_journal_ajouter(t.b, t.n);            /* le contexte est perdu : rien n'est rendu au moteur */
        pf_free(t.b);
        if (!exception && code != 2) {                            /* 2 : contexte perdu en route */
            if (!sonde_rave) { interdire(refus[0] ? refus : "refus de RAVE"); ecrire_par(par, 0, interdit); }      /* fait quand même, par le processeur */
            return code;
        }
        interdire(exception ? mots : "contexte RAVE perdu");
        ecrire_par(par, 0, interdit);
        t_init(&t, 200);
        t_ajout(&t, "RAVE abandonne : "); t_ajout(&t, interdit); t_ligne(&t, " ; refait par le processeur.");
        mac9_journal_ajouter(t.b, t.n);
        pf_free(t.b);
        if (pf_interrompu()) return 0;
    }
    sonde_rave = 0;
    return f();
}
