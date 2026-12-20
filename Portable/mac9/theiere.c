/* La Théière (ORCHESTRE 004 § 6) — petite application Mac OS 9 (PowerPC, Retro68) qui liste les moteurs de dessin
   RAVE présents, fait tourner la même théière sur chacun (rendu logiciel d'Apple, carte du Mac, ou carte de l'hôte
   sous ShapeShiftShaver) et affiche les images par seconde. Elle sert d'essai au tuyau RAVE de SSS.

   Elle n'appelle que RAVE 1.0, et rien d'autre que la liste écrite dans FILS.txt (REPONSE O004-b) :
     bibliothèque : QADeviceGetFirstEngine, QADeviceGetNextEngine, QAEngineGestalt (sélecteurs 0 à 7),
                    QADrawContextNew, QADrawContextDelete, QATextureNew, QATextureDetach, QATextureDelete ;
     contexte     : setFloat (fond), setInt (profondeur, filtre et mode de texture), setPtr (texture),
                    renderStart, drawTriGouraud ou drawTriTexture, renderEnd.
   Les en-têtes de RAVE ne sont pas dans Retro68 : les quelques structures utiles sont décrites ici (mêmes champs,
   même ordre que RAVE.h d'Apple), et les fonctions sont cherchées dans la bibliothèque partagée au lancement.

   Usage : une fenêtre ordinaire (déplaçable, case de fermeture), menus Fichier et Moteur. Sans rien toucher, chaque
   moteur tourne 8 s sans texture puis 8 s avec, et le journal est écrit ; ensuite : Tab = moteur suivant,
   (2 : elle ne dessine que si son image est visible en entier ; repliée ou cachée, elle rend la main au système)
   T = texture, Cmd-Q = quitter. Journal : « Theiere-AAMMJJHHMMSS.txt », ASCII pur, à côté de l'application.
   Interface : « doc/UX guidelines.txt » (classic-mac-tools) : fenêtre normale, jamais plein écran ; Cmd-W, Cmd-Q. */
#include <Quickdraw.h>
#include <Windows.h>
#include <Menus.h>
#include <Fonts.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Events.h>
#include <Files.h>
#include <Timer.h>
#include <Processes.h>
#include <Memory.h>
#include <ToolUtils.h>
#include <OSUtils.h>
#include "../theiere_forme.h"

#define VERSION "2"
#define LARGEUR 512
#define HAUTEUR 384
#define BANDE 34                       /* sous l'image : deux lignes de texte dessinées par QuickDraw */
#define MOTEURS_MAX 8
#define TOUR_S 8.0                     /* tour sans rien toucher : secondes par moteur et par mode */

/* ---- ce qu'il faut de RAVE.h (valeurs d'Apple) */
typedef struct { long left, right, top, bottom; } QARect;
typedef struct { long type; GDHandle gd; long reste[4]; } QADevice;      /* type 1 : kQADeviceGDevice */
typedef struct { float x, y, z, invW, r, g, b, a; } QAVGouraud;
typedef struct { float x, y, z, invW, r, g, b, a, uOverW, vOverW, kd_r, kd_g, kd_b, ks_r, ks_g, ks_b; } QAVTexture;
typedef struct { long width, height, rowBytes; void *pixmap; } QAImage;
typedef struct QAContexte QAContexte;
struct QAContexte {                    /* TQADrawContext : le début, jusqu'aux méthodes de RAVE 1.0 */
    void *prive;
    long version;
    void (*setFloat)(QAContexte *, long, float);
    void (*setInt)(QAContexte *, long, unsigned long);
    void (*setPtr)(QAContexte *, long, const void *);
    void *getFloat, *getInt, *getPtr, *drawPoint, *drawLine;
    void (*drawTriGouraud)(const QAContexte *, const QAVGouraud *, const QAVGouraud *, const QAVGouraud *, unsigned long);
    void (*drawTriTexture)(const QAContexte *, const QAVTexture *, const QAVTexture *, const QAVTexture *, unsigned long);
    void *drawVGouraud, *drawVTexture, *drawBitmap;
    void (*renderStart)(const QAContexte *, const QARect *, const QAContexte *);
    long (*renderEnd)(const QAContexte *, const QARect *);
};
static void *(*QAPremier)(const QADevice *);
static void *(*QASuivant)(const QADevice *, const void *);
static long (*QAGestalt)(const void *, long, void *);
static long (*QAContexteNeuf)(const QADevice *, const QARect *, const void *, const void *, unsigned long, QAContexte **);
static void (*QAContexteFin)(QAContexte *);
static long (*QATextureNeuve)(const void *, unsigned long, long, const QAImage *, void **);
static long (*QATextureDetacher)(const void *, void *);
static void (*QATextureFin)(const void *, void *);

/* ---- l'état */
static WindowPtr fen;
static QADevice ecran;
static struct { void *m; char nom[64]; long options, rapides, vendeur, ident, revision, memoire; } moteurs[MOTEURS_MAX];
static int nMoteurs = 0, courant = -1, avecTexture = 0, actif = 1, tourAuto = 1, fini = 0;
static QAContexte *ctx = 0;
static void *texture = 0;
static int vue = 2;                    /* l'image dans la fenêtre : 0 cachée (ou fenêtre repliée), 1 en partie, 2 entière */
static Point place;                    /* le coin de l'image à l'écran, quand le contexte a été ouvert */
static int proprio = -1;                /* le moteur du contexte et de la texture ouverts */
static long erreurCtx = 0, erreurTex = 0;
static ThVu vu[TH_MAX_S];
static unsigned long damier[64 * 64];
static double debutPeriode, debutSeconde;
static long imagesSeconde, imagesPeriode;
static double ipsMin, ipsMax, ipsDerniere;
static char journal[16384];
static long nJournal = 0;
static char nomJournal[32];
static short volApp;
static long dirApp;
static const char *raveAbsent = 0;

/* ---- texte : ASCII pur, sans la bibliothèque C */
static void j_txt(const char *s) { while (*s && nJournal < (long)sizeof journal - 2) journal[nJournal++] = *s++; }
static void j_nb(long v) {
    char c[14]; int n = 0; unsigned long u = v < 0 ? (unsigned long)(-v) : (unsigned long)v;
    if (v < 0) j_txt("-");
    do { c[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n && nJournal < (long)sizeof journal - 2) journal[nJournal++] = c[--n];
}
static void j_hex(unsigned long v) {
    int i;
    for (i = 28; i >= 0 && nJournal < (long)sizeof journal - 2; i -= 4) journal[nJournal++] = "0123456789abcdef"[(v >> i) & 15];
}
static void j_dixieme(double v) { long d = (long)(v * 10.0 + 0.5); j_nb(d / 10); j_txt(","); j_nb(d % 10); }
static void j_fin(void) { if (nJournal < (long)sizeof journal - 1) journal[nJournal++] = '\r'; }
static void en_pascal(const char *s, Str255 p) { int n = 0; while (s[n] && n < 255) { p[n + 1] = (unsigned char)s[n]; n++; } p[0] = (unsigned char)n; }

static void journal_ecrire(void) {     /* le fichier entier, récrit à chaque fois (il est petit) */
    FSSpec f; Str255 pn; short ref; long n = nJournal;
    en_pascal(nomJournal, pn);
    if (FSMakeFSSpec(volApp, dirApp, pn, &f) == fnfErr) FSpCreate(&f, 'ttxt', 'TEXT', 0);
    if (FSpOpenDF(&f, fsWrPerm, &ref) != noErr) return;
    SetEOF(ref, 0); FSWrite(ref, &n, journal); FSClose(ref);
    FlushVol(0, volApp);
}

typedef struct { unsigned long hi, lo; } Micro64;      /* (les en-têtes libres de Retro68 n'ont pas Microseconds) */
extern pascal void Microseconds(Micro64 *t);
static double secondes(void) {
    Micro64 t;
    Microseconds(&t);
    return ((double)t.hi * 4294967296.0 + (double)t.lo) * 1.0e-6;
}

/* ---- RAVE : la bibliothèque, les moteurs */
static Ptr symbole(const char *nom) {
    Str255 n, err; Ptr adresse = 0, principal; SymClass classe; ConnectionID c = 0;
    en_pascal(nom, n);
    if (GetSharedLibrary("\pQuickDraw\252 3D Accelerator", 'pwpc', 1 /* kReferenceCFrag */, &c, &principal, err) != noErr) return 0;
    if (FindSymbol(c, n, &adresse, &classe) != noErr) return 0;
    return adresse;
}

static void lister_moteurs(void) {
    void *m;
    QAPremier = (void *(*)(const QADevice *))symbole("QADeviceGetFirstEngine");
    QASuivant = (void *(*)(const QADevice *, const void *))symbole("QADeviceGetNextEngine");
    QAGestalt = (long (*)(const void *, long, void *))symbole("QAEngineGestalt");
    QAContexteNeuf = (long (*)(const QADevice *, const QARect *, const void *, const void *, unsigned long, QAContexte **))symbole("QADrawContextNew");
    QAContexteFin = (void (*)(QAContexte *))symbole("QADrawContextDelete");
    QATextureNeuve = (long (*)(const void *, unsigned long, long, const QAImage *, void **))symbole("QATextureNew");
    QATextureDetacher = (long (*)(const void *, void *))symbole("QATextureDetach");
    QATextureFin = (void (*)(const void *, void *))symbole("QATextureDelete");
    if (!QAPremier || !QASuivant || !QAGestalt || !QAContexteNeuf || !QAContexteFin) {
        raveAbsent = "RAVE absent (bibliotheque QuickDraw 3D Accelerator introuvable)";
        j_txt(raveAbsent); j_fin();
        return;
    }
    ecran.type = 1; ecran.gd = GetMainDevice();
    ecran.reste[0] = ecran.reste[1] = ecran.reste[2] = ecran.reste[3] = 0;
    m = QAPremier(&ecran);
    while (m && nMoteurs < MOTEURS_MAX) {
        static unsigned char nom[260];
        long l = 0, i;
        moteurs[nMoteurs].m = m;
        moteurs[nMoteurs].options = moteurs[nMoteurs].rapides = moteurs[nMoteurs].memoire = 0;
        moteurs[nMoteurs].vendeur = moteurs[nMoteurs].ident = moteurs[nMoteurs].revision = -1;
        QAGestalt(m, 0, &moteurs[nMoteurs].options); QAGestalt(m, 1, &moteurs[nMoteurs].rapides);
        QAGestalt(m, 2, &moteurs[nMoteurs].vendeur); QAGestalt(m, 3, &moteurs[nMoteurs].ident);
        QAGestalt(m, 4, &moteurs[nMoteurs].revision); QAGestalt(m, 7, &moteurs[nMoteurs].memoire);
        nom[0] = 0;
        if (QAGestalt(m, 5, &l) == 0 && l > 0 && l < 250) QAGestalt(m, 6, nom);
        nom[259] = 0;
        for (i = 0; i < 63 && nom[i]; i++) moteurs[nMoteurs].nom[i] = (nom[i] >= 32 && nom[i] < 127) ? (char)nom[i] : '?';
        moteurs[nMoteurs].nom[i] = 0;
        if (!i) { moteurs[nMoteurs].nom[0] = '?'; moteurs[nMoteurs].nom[1] = 0; }
        j_txt("MOTEUR "); j_nb(nMoteurs + 1); j_txt(" : "); j_txt(moteurs[nMoteurs].nom);
        j_txt(" ; vendeur "); j_nb(moteurs[nMoteurs].vendeur); j_txt(", moteur "); j_nb(moteurs[nMoteurs].ident);
        j_txt(", revision "); j_nb(moteurs[nMoteurs].revision); j_txt(" ; options "); j_hex((unsigned long)moteurs[nMoteurs].options);
        j_txt(", rapides "); j_hex((unsigned long)moteurs[nMoteurs].rapides); j_txt(" ; memoire de textures ");
        j_nb(moteurs[nMoteurs].memoire / 1024); j_txt(" ko"); j_fin();
        nMoteurs++;
        m = QASuivant(&ecran, m);
    }
    if (!nMoteurs) { raveAbsent = "RAVE present, mais aucun moteur pour cet ecran"; j_txt(raveAbsent); j_fin(); }
}

/* ---- le contexte de dessin : l'intérieur de la fenêtre (sans la bande de texte), sur le moteur courant */
static void contexte_fermer(void) {
    if (texture && QATextureFin && proprio >= 0) QATextureFin(moteurs[proprio].m, texture);
    texture = 0;
    if (ctx) QAContexteFin(ctx);
    ctx = 0; proprio = -1;
}

static void contexte_ouvrir(void) {
    QARect r; Point p; GDHandle gd = ecran.gd; QAContexte *c = 0; GrafPtr avant;
    if (courant < 0) return;
    contexte_fermer();
    GetPort(&avant); SetPort((GrafPtr)fen);
    p.h = 0; p.v = 0; LocalToGlobal(&p);
    SetPort(avant);
    place = p;
    r.left = p.h - (**gd).gdRect.left; r.top = p.v - (**gd).gdRect.top;      /* depuis le coin de l'écran */
    r.right = r.left + LARGEUR; r.bottom = r.top + HAUTEUR;
    erreurCtx = QAContexteNeuf(&ecran, &r, 0, moteurs[courant].m, 4 /* kQAContext_DoubleBuffer */, &c);
    if (erreurCtx || !c) { ctx = 0; if (!erreurCtx) erreurCtx = -1; return; }
    ctx = c; proprio = courant;
    if (ctx->setFloat) {                                     /* fond bleu nuit, opaque */
        ctx->setFloat(ctx, 1, 1.0f); ctx->setFloat(ctx, 2, 0.08f); ctx->setFloat(ctx, 3, 0.09f); ctx->setFloat(ctx, 4, 0.18f);
    }
    if (ctx->setInt) ctx->setInt(ctx, 0, 1);                 /* kQATag_ZFunction = kQAZFunction_LT */
    erreurTex = 0;
    if ((moteurs[courant].options & 2) && QATextureNeuve && ctx->drawTriTexture) {       /* kQAOptional_Texture */
        QAImage im; void *t = 0;
        im.width = 64; im.height = 64; im.rowBytes = 256; im.pixmap = damier;
        erreurTex = QATextureNeuve(moteurs[courant].m, 0, 3 /* kQAPixel_RGB32 */, &im, &t);
        if (!erreurTex && t) { if (QATextureDetacher) QATextureDetacher(moteurs[courant].m, t); texture = t; }
    }
}

/* ---- ce qui se voit de l'image (2.) : on ne dessine que si elle est visible en entier. RAVE dessine droit à
   l'écran, sans connaître les fenêtres : en partie cachée, il peindrait par-dessus celle qui la couvre. */
static int voir(void) {
    static RgnHandle rg = 0;
    Rect z;
    if (!rg) rg = NewRgn();
    if (!rg) return 2;
    SetRect(&z, 0, 0, LARGEUR, HAUTEUR);
    RectRgn(rg, &z);
    SectRgn(rg, ((GrafPtr)fen)->visRgn, rg);
    if (EmptyRgn(rg)) return 0;
    return ((**rg).rgnSize == 10 && EqualRect(&(**rg).rgnBBox, &z)) ? 2 : 1;
}
static int deplacee(void) {            /* la fenêtre a bougé sans passer par nous (déplacement en direct) */
    Point p; GrafPtr avant;
    GetPort(&avant); SetPort((GrafPtr)fen);
    p.h = 0; p.v = 0; LocalToGlobal(&p);
    SetPort(avant);
    return p.h != place.h || p.v != place.v;
}

/* ---- la bande de texte sous l'image */
static void bande(void) {
    Rect r; Str255 s; char l[200]; int n = 0; const char *t; GrafPtr avant; long d;
    GetPort(&avant); SetPort((GrafPtr)fen);
    SetRect(&r, 0, HAUTEUR, LARGEUR, HAUTEUR + BANDE);
    EraseRect(&r);
    TextFont(3 /* Geneva */); TextSize(9); TextFace(0);
#define AJ(x) do { t = (x); while (*t && n < 190) l[n++] = *t++; } while (0)
#define NB(x) do { char c[12]; int k = 0; long u = (x); if (u < 0) u = 0; do { c[k++] = (char)('0' + u % 10); u /= 10; } while (u); while (k && n < 190) l[n++] = c[--k]; } while (0)
    if (raveAbsent) AJ(raveAbsent);
    else if (courant >= 0) {
        AJ("Moteur "); NB(courant + 1); AJ(" sur "); NB(nMoteurs); AJ(" : "); AJ(moteurs[courant].nom);
        if (!ctx) { AJ("  -  ECHEC, erreur "); if (erreurCtx < 0) AJ("-"); NB(erreurCtx < 0 ? -erreurCtx : erreurCtx); }
        else if (vue < 2) AJ("  -  en pause : image en partie cachee");
        else { d = (long)(ipsDerniere * 10.0 + 0.5); AJ("  -  "); NB(d / 10); AJ(","); NB(d % 10); AJ(" images/s"); }
    }
    l[n] = 0; en_pascal(l, s); MoveTo(8, HAUTEUR + 13); DrawString(s);
    n = 0;
    if (!raveAbsent) {
        AJ(avecTexture ? (texture ? "Texture : oui" : "Texture : ce moteur n'en a pas") : "Texture : non");
        AJ(tourAuto ? "   -   tour automatique (une touche : a la main)" : "   -   Tab : moteur suivant   T : texture");
    }
    l[n] = 0; en_pascal(l, s); MoveTo(8, HAUTEUR + 27); DrawString(s);
    SetPort(avant);
}

/* ---- une période = un moteur et un mode ; sa ligne au journal */
static void periode_fin(void) {
    double duree = secondes() - debutPeriode;
    if (courant < 0 || raveAbsent) return;
    if (ctx && !imagesPeriode) return;                       /* rien de dessiné (fenêtre cachée) : pas de ligne */
    j_txt("ESSAI moteur "); j_nb(courant + 1); j_txt(" ; "); j_txt(moteurs[courant].nom);
    j_txt(avecTexture && texture ? " ; texture" : " ; sans texture");
    if (!ctx) { j_txt(" ; ECHEC QADrawContextNew, erreur "); j_nb(erreurCtx); }
    else {
        j_txt(" ; "); j_nb(imagesPeriode); j_txt(" images en "); j_dixieme(duree); j_txt(" s ; images/s : moyenne ");
        j_dixieme(duree > 0.0 ? (double)imagesPeriode / duree : 0.0);
        if (ipsMax > 0.0) { j_txt(", mini "); j_dixieme(ipsMin); j_txt(", maxi "); j_dixieme(ipsMax); }
        j_txt(" ; "); j_nb(th_nt); j_txt(" triangles par image");
        if (avecTexture && !texture) { j_txt(" ; pas de texture (erreur QATextureNew "); j_nb(erreurTex); j_txt(")"); }
    }
    j_fin();
    journal_ecrire();
}
static void periode_debut(void) {
    debutPeriode = debutSeconde = secondes();
    imagesSeconde = imagesPeriode = 0; ipsMin = 1.0e9; ipsMax = 0.0; ipsDerniere = 0.0;
    bande();
}
static void choisir_moteur(int k) {
    periode_fin();
    courant = k;
    contexte_ouvrir();
    periode_debut();
}
static void basculer_texture(void) { periode_fin(); avecTexture = !avecTexture; periode_debut(); }

/* ---- une image */
static void image(void) {
    static QAVGouraud g[TH_MAX_S];
    static QAVTexture t[TH_MAX_S];
    double maintenant = secondes();
    int i, tex = avecTexture && texture != 0;
    if (!ctx || !ctx->renderStart || !ctx->renderEnd || !ctx->drawTriGouraud) return;
    th_voir((float)(maintenant * 0.9), LARGEUR, HAUTEUR, vu);
    if (tex) {
        for (i = 0; i < th_ns; i++) {
            t[i].x = vu[i].x; t[i].y = vu[i].y; t[i].z = vu[i].z; t[i].invW = vu[i].invW;
            t[i].r = t[i].g = t[i].b = 1.0f; t[i].a = 1.0f;
            t[i].uOverW = vu[i].u * vu[i].invW; t[i].vOverW = vu[i].v * vu[i].invW;
            t[i].kd_r = vu[i].r; t[i].kd_g = vu[i].g; t[i].kd_b = vu[i].b;
            t[i].ks_r = t[i].ks_g = t[i].ks_b = 0.0f;
        }
        if (ctx->setPtr) ctx->setPtr(ctx, 13, texture);              /* kQATag_Texture */
        if (ctx->setInt) { ctx->setInt(ctx, 11, 1); ctx->setInt(ctx, 12, 1); }   /* filtre moyen ; kQATextureOp_Modulate */
    } else {
        for (i = 0; i < th_ns; i++) {
            g[i].x = vu[i].x; g[i].y = vu[i].y; g[i].z = vu[i].z; g[i].invW = vu[i].invW;
            g[i].r = vu[i].r; g[i].g = vu[i].g; g[i].b = vu[i].b; g[i].a = 1.0f;
        }
    }
    ctx->renderStart(ctx, 0, 0);
    if (tex) for (i = 0; i < th_nt; i++) ctx->drawTriTexture(ctx, &t[th_t[i][0]], &t[th_t[i][1]], &t[th_t[i][2]], 0);
    else for (i = 0; i < th_nt; i++) ctx->drawTriGouraud(ctx, &g[th_t[i][0]], &g[th_t[i][1]], &g[th_t[i][2]], 0);
    ctx->renderEnd(ctx, 0);
    imagesSeconde++; imagesPeriode++;
    maintenant = secondes();
    if (maintenant - debutSeconde >= 1.0) {
        ipsDerniere = (double)imagesSeconde / (maintenant - debutSeconde);
        if (ipsDerniere < ipsMin) ipsMin = ipsDerniere;
        if (ipsDerniere > ipsMax) ipsMax = ipsDerniere;
        imagesSeconde = 0; debutSeconde = maintenant;
        bande();
    }
}

/* ---- le tour sans rien toucher : chaque moteur, sans puis avec texture ; ensuite on reste sur le premier */
static void tour(void) {
    if (!tourAuto || raveAbsent || (ctx && vue < 2) || secondes() - debutPeriode < TOUR_S) return;
    if (!avecTexture) { basculer_texture(); return; }
    periode_fin();
    avecTexture = 0;
    if (courant + 1 < nMoteurs) { courant++; contexte_ouvrir(); }
    else { tourAuto = 0; j_txt("Tour automatique fini."); j_fin(); journal_ecrire(); courant = 0; contexte_ouvrir(); }
    periode_debut();
}

/* ---- menus et événements */
enum { mPomme = 128, mFichier, mMoteur };
static void menus(void) {
    MenuHandle m;
    int i;
    m = NewMenu(mPomme, "\p\024"); AppendMenu(m, "\pA propos de Th\216i\217re\311;(-"); AppendResMenu(m, 'DRVR'); InsertMenu(m, 0);
    m = NewMenu(mFichier, "\pFichier"); AppendMenu(m, "\pFermer/W;(-;Quitter/Q"); InsertMenu(m, 0);
    m = NewMenu(mMoteur, "\pMoteur"); AppendMenu(m, "\pMoteur suivant/M;Texture/T;(-");
    for (i = 0; i < nMoteurs; i++) {
        Str255 s; en_pascal(moteurs[i].nom, s);
        AppendMenu(m, "\px"); SetMenuItemText(m, (short)(4 + i), s);
    }
    InsertMenu(m, 0);
    DrawMenuBar();
}
static void a_propos(void) {
    Rect r; WindowPtr w; EventRecord e; GrafPtr avant;
    SetRect(&r, 0, 0, 380, 96);
    OffsetRect(&r, (qd.screenBits.bounds.right - 380) / 2, 120);
    w = NewCWindow(0, &r, "\p", true, dBoxProc, (WindowPtr)-1, false, 0);
    if (!w) return;
    GetPort(&avant); SetPort((GrafPtr)w);
    TextFont(0); TextSize(12); MoveTo(16, 28); DrawString("\pTh\216i\217re 2 - Espace Lollini, 2026");
    TextFont(3); TextSize(9);
    MoveTo(16, 50); DrawString("\pFait tourner la m\220me th\216i\217re sur chaque moteur RAVE,");
    MoveTo(16, 63); DrawString("\pet compte les images par seconde. Journal \210 c\231t\216 de l'application.");
    MoveTo(16, 84); DrawString("\pCliquer pour fermer.");
    do { WaitNextEvent(mDownMask | keyDownMask, &e, 10, 0); } while (e.what != mouseDown && e.what != keyDown);
    SetPort(avant); DisposeWindow(w);
}
static void commande(long choix) {
    short menu = (short)(choix >> 16), article = (short)(choix & 0xFFFF);
    if (menu == mPomme) {
        if (article == 1) { a_propos(); if (ctx) debutSeconde = secondes(), imagesSeconde = 0; }
        else { Str255 s; GetMenuItemText(GetMenuHandle(mPomme), article, s); OpenDeskAcc(s); }
    } else if (menu == mFichier) { if (article == 1 || article == 3) fini = 1; }
    else if (menu == mMoteur && !raveAbsent) {
        tourAuto = 0;
        if (article == 1) choisir_moteur((courant + 1) % nMoteurs);
        else if (article == 2) basculer_texture();
        else if (article >= 4 && article - 4 < nMoteurs) choisir_moteur(article - 4);
    }
    HiliteMenu(0);
}
static void evenement(EventRecord *e) {
    WindowPtr w; short part; char c;
    switch (e->what) {
    case mouseDown:
        part = FindWindow(e->where, &w);
        if (part == inMenuBar) commande(MenuSelect(e->where));
        else if (part == inSysWindow) SystemClick(e, w);
        else if (w == fen) {
            if (part == inGoAway) { if (TrackGoAway(w, e->where)) fini = 1; }
            else if (part == inDrag) {
                DragWindow(w, e->where, &qd.screenBits.bounds);
                if (!raveAbsent && courant >= 0) { contexte_ouvrir(); bande(); }      /* l'image suit la fenêtre */
            } else if (part == inContent && w != FrontWindow()) SelectWindow(w);
        }
        break;
    case keyDown: case autoKey:
        c = (char)(e->message & charCodeMask);
        if (e->modifiers & cmdKey) { if (e->what == keyDown) commande(MenuKey(c)); }
        else if (e->what == keyDown && !raveAbsent) {
            tourAuto = 0;
            if (c == 9 || c == ' ') choisir_moteur((courant + 1) % nMoteurs);
            else if (c == 't' || c == 'T') basculer_texture();
            else if (c == 27 || c == 'q' || c == 'Q') fini = 1;
            else bande();
        }
        break;
    case updateEvt:
        if ((WindowPtr)e->message == fen) {                          /* l'image : le fond, RAVE la refait aussitôt s'il dessine */
            RGBColor nuit = {0x1400, 0x1700, 0x2E00}; Rect z; GrafPtr avant;
            GetPort(&avant); SetPort((GrafPtr)fen);
            BeginUpdate(fen);
            SetRect(&z, 0, 0, LARGEUR, HAUTEUR); RGBForeColor(&nuit); PaintRect(&z); ForeColor(blackColor);
            bande();
            EndUpdate(fen);
            SetPort(avant);
        }
        break;
    case osEvt:
        if (((e->message >> 24) & 0xFF) == 1 /* suspendResumeMessage */) {            
            actif = (int)(e->message & 1);               /* resumeFlag ; à l'arrière-plan on dessine encore, si l'image se voit */
        }
        break;
    }
}

int main(void) {
    Rect r; ProcessSerialNumber psn; ProcessInfoRec info; FSSpec app; DateTimeRec d; unsigned long s; int i, k;
    static const int champs[6] = {0, 1, 2, 3, 4, 5};
    MaxApplZone(); MoreMasters(); MoreMasters();
    InitGraf(&qd.thePort); InitFonts(); InitWindows(); InitMenus(); TEInit(); InitDialogs(0); InitCursor();
    FlushEvents(everyEvent, 0);
    /* le dossier de l'application ; le nom du journal d'après l'horloge */
    volApp = 0; dirApp = 0;
    psn.highLongOfPSN = 0; psn.lowLongOfPSN = kCurrentProcess;
    info.processInfoLength = sizeof info; info.processName = 0; info.processAppSpec = &app;
    if (GetProcessInformation(&psn, &info) == noErr) { volApp = app.vRefNum; dirApp = app.parID; }
    GetDateTime(&s); SecondsToDate(s, &d);
    {
        short v[6]; const char *p = "Theiere-"; char *o = nomJournal;
        v[0] = (short)(d.year % 100); v[1] = d.month; v[2] = d.day; v[3] = d.hour; v[4] = d.minute; v[5] = d.second;
        while (*p) *o++ = *p++;
        for (i = 0; i < 6; i++) { *o++ = (char)('0' + v[champs[i]] / 10); *o++ = (char)('0' + v[champs[i]] % 10); }
        p = ".txt"; while (*p) *o++ = *p++;
        *o = 0;
    }
    j_txt("Theiere " VERSION " - moteurs RAVE et images par seconde (ORCHESTRE 004) - "); j_txt(nomJournal); j_fin();
    j_txt("Fenetre de 512 x 384 ; 960 triangles par image, places par le processeur ; rien n'est bride."); j_fin();
    /* le damier de la texture : 64 x 64, 0x00RRGGBB */
    for (i = 0; i < 64; i++) for (k = 0; k < 64; k++) damier[i * 64 + k] = (((i >> 3) + (k >> 3)) & 1) ? 0x00FFFFFFUL : 0x00808CB8UL;
    th_construire();
    lister_moteurs();
    journal_ecrire();
    menus();
    SetRect(&r, 60, 70, 60 + LARGEUR, 70 + HAUTEUR + BANDE);
    fen = NewCWindow(0, &r, "\pTh\216i\217re", true, noGrowDocProc, (WindowPtr)-1, true, 0);
    if (!fen) return 1;
    SetPort((GrafPtr)fen);
    if (!raveAbsent) { courant = 0; contexte_ouvrir(); }
    periode_debut();
    while (!fini) {
        EventRecord e;
        int avant = vue, dessine;
        vue = raveAbsent ? 0 : voir();
        if (vue != avant && ctx) {                                   /* cachée : la mesure s'arrête ; revenue : une neuve */
            if (vue < 2 && avant == 2) periode_fin();
            if (vue == 2) periode_debut(); else bande();
        }
        dessine = ctx && vue == 2;
        if (dessine && deplacee()) contexte_ouvrir();
        dessine = ctx && vue == 2;
        if (WaitNextEvent(everyEvent, &e, dessine ? 0 : 30, 0)) evenement(&e);   /* rien à dessiner : la main au système */
        if (fini) break;
        if (dessine && ctx) image();
        tour();
    }
    periode_fin();
    j_txt("Fin normale."); j_fin();
    journal_ecrire();
    contexte_fermer();
    return 0;
}
