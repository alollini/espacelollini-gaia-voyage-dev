/* Gaia r27 — l'essai THEIERE : la partie sans touche de la Théière (mac9/theiere.c), pour le journal unique.
   Pour chaque mode (fenêtre : RAVE dessine dans un GWorld 32 bits, puis CopyBits ; direct : RAVE dessine à l'écran,
   avec une région de découpe), chaque moteur RAVE que Mac OS propose pour cet appareil, sans puis avec texture :
   une seconde de mesure, images par seconde. La même théière de 960 triangles (../theiere_forme.h).
   Appels de RAVE : exactement ceux de la Théière 4 (FILS.txt, réponses O004-b et 13). L'image est au milieu de la
   fenêtre plein écran de Gaia : rien n'est devant elle. */
#include <Quickdraw.h>
#include <Windows.h>
#include <Memory.h>
#include <OSUtils.h>
#include "commun_mac9.h"
#include "../noyau.h"
#include "../plateforme.h"
#include "../theiere_forme.h"

#define LARGEUR 512
#define HAUTEUR 384
#define MOTEURS_MAX 8
#define DUREE 1.0                      /* secondes par mesure */

typedef struct { long left, right, top, bottom; } QARect;
typedef struct { long type; long m[5]; } QADevice;   /* 1, kQADeviceGDevice : m[0] = GDHandle ; 0, kQADeviceMemory :
                                                        rowBytes, pixelType, width, height, baseAddr */
typedef struct { long type; RgnHandle rgn; } QAClip; /* 0 : kQAClipRgn */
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

Ptr mac9_rave(const char *nom) {
    Str255 n, err;
    Ptr adresse = 0, principal;
    SymClass classe;
    ConnectionID c = 0;
    int k = 0;
    while (nom[k] && k < 255) { n[k + 1] = (unsigned char)nom[k]; k++; }
    n[0] = (unsigned char)k;
    if (GetSharedLibrary("\pQuickDraw\252 3D Accelerator", 'pwpc', 1 /* kReferenceCFrag */, &c, &principal, err) != noErr) return 0;
    if (FindSymbol(c, n, &adresse, &classe) != noErr) return 0;
    return adresse;
}

/* r36 : OpenGL pour Mac OS 9 est-il là ? Dans Classic, le moteur RAVEOGL dessine par lui ; absent (-2804 : bibliothèque introuvable),
   RAVEOGL appelle quand même, à l'adresse 0 : « exception 1, PC ffc10000 » (journaux d'Alex, PP p4 et p8). */
int mac9_opengl(long *erreur) {
    Str255 err;
    Ptr principal = 0;
    ConnectionID c = 0;
    OSErr e = GetSharedLibrary("\pOpenGLLibrary", 'pwpc', 1 /* kReferenceCFrag */, &c, &principal, err);
    if (erreur) *erreur = e;
    return e == noErr;
}

static void t_hex(Texte *t, unsigned long v) {     /* 8 chiffres hexadécimaux, comme RaveCheck */
    char c[9];
    int i;
    for (i = 7; i >= 0; i--) { c[i] = "0123456789abcdef"[v & 15]; v >>= 4; }
    c[8] = 0;
    t_ajout(t, c);
}

static ThVu vu[TH_MAX_S];
static QAVGouraud sg[TH_MAX_S];
static QAVTexture st[TH_MAX_S];
static unsigned long damier[64 * 64];

/* r29, essai NIVEAU : le mode direct avec texture seulement, une seconde par moteur ; les deux nombres gardés */
static int rapide = 0;
static double ipsLogiciel = 0.0, ipsAutre = 0.0;
static char nomAutre[64];

/* r30 : RAVEOGL à part (commun_mac9.h) */
int mac9_raveogl = 0;
int mac9_est_raveogl(const char *nom) {
    const char *q = "RAVEOGL";
    while (*q && *nom == *q) { nom++; q++; }
    return !*q;
}
static void vider(Texte *t) {                       /* r30 : au journal moteur par moteur : un plantage ne perd que le dernier */
    if (rapide) return;
    mac9_journal_ajouter(t->b, t->n);
    t->n = 0;
}

/* L'essai. Écrit ses lignes dans t ; rend le nombre de mesures faites, et dans « verdict » (au moins 100 caractères)
   une ligne pour le résumé. */
static int rave_tout(WindowPtr fen, Texte *t, char *verdict) {
    void *(*premier)(const QADevice *) = (void *(*)(const QADevice *))mac9_rave("QADeviceGetFirstEngine");
    void *(*suivant)(const QADevice *, const void *) = (void *(*)(const QADevice *, const void *))mac9_rave("QADeviceGetNextEngine");
    long (*gestalt)(const void *, long, void *) = (long (*)(const void *, long, void *))mac9_rave("QAEngineGestalt");
    long (*ctxNeuf)(const QADevice *, const QARect *, const QAClip *, const void *, unsigned long, QAContexte **) =
        (long (*)(const QADevice *, const QARect *, const QAClip *, const void *, unsigned long, QAContexte **))mac9_rave("QADrawContextNew");
    void (*ctxFin)(QAContexte *) = (void (*)(QAContexte *))mac9_rave("QADrawContextDelete");
    long (*texNeuve)(const void *, unsigned long, long, const QAImage *, void **) =
        (long (*)(const void *, unsigned long, long, const QAImage *, void **))mac9_rave("QATextureNew");
    long (*texDetacher)(const void *, void *) = (long (*)(const void *, void *))mac9_rave("QATextureDetach");
    void (*texFin)(const void *, void *) = (void (*)(const void *, void *))mac9_rave("QATextureDelete");
    GDHandle gd = GetMainDevice();
    GWorldPtr gw = 0;
    RgnHandle decoupe = NewRgn();
    Rect z, zone;
    int mode, i, k, mesures = 0, echecs = 0;
    double meilleur = 0.0;
    char meilleurNom[64];
    Texte v;
    meilleurNom[0] = 0;
    verdict[0] = 0;
    t_ligne(t, "Theiere : 960 triangles, image de 512 x 384, 1 s par mesure ; modes fenetre (GWorld puis CopyBits) et direct (ecran, decoupe).");
    if (!premier || !suivant || !gestalt || !ctxNeuf || !ctxFin || !decoupe) {
        t_ligne(t, "RAVE absent (bibliotheque QuickDraw 3D Accelerator introuvable) : essai saute.");
        { const char *m = "RAVE absent : rien mesure"; for (i = 0; m[i]; i++) verdict[i] = m[i]; verdict[i] = 0; }
        if (decoupe) DisposeRgn(decoupe);
        return 0;
    }
    SetRect(&z, 0, 0, LARGEUR, HAUTEUR);
    zone = z;
    OffsetRect(&zone, (short)(((**gd).gdRect.right - (**gd).gdRect.left - LARGEUR) / 2),
               (short)(((**gd).gdRect.bottom - (**gd).gdRect.top - HAUTEUR) / 2));     /* dans l'écran, et dans la fenêtre plein écran */
    if (!rapide && (NewGWorld(&gw, 32, &z, 0, 0, 0) != noErr || !gw || !LockPixels(GetGWorldPixMap(gw)))) {
        if (gw) DisposeGWorld(gw);
        gw = 0;
        t_ligne(t, "Mode fenetre : pas de memoire pour l'image (saute).");
    }
    for (i = 0; i < 64; i++) for (k = 0; k < 64; k++) damier[i * 64 + k] = (((i >> 3) + (k >> 3)) & 1) ? 0x00FFFFFFUL : 0x00808CB8UL;
    th_construire();
    for (mode = rapide; mode < 2 && !pf_interrompu(); mode++) {
        QADevice app;
        void *moteurs[MOTEURS_MAX];
        char noms[MOTEURS_MAX][64];
        long options[MOTEURS_MAX];
        int apple[MOTEURS_MAX];                      /* le moteur logiciel d'Apple : vendeur 0, moteur 0 */
        int n = 0;
        void *m;
        const char *nomMode = mode ? "direct" : "fenetre";
        for (k = 0; k < 5; k++) app.m[k] = 0;
        if (mode == 0) {
            PixMapHandle pm;
            if (!gw) continue;
            pm = GetGWorldPixMap(gw);
            app.type = 0;
            app.m[0] = (**pm).rowBytes & 0x3FFF; app.m[1] = 3 /* kQAPixel_RGB32 */;
            app.m[2] = LARGEUR; app.m[3] = HAUTEUR; app.m[4] = (long)GetPixBaseAddr(pm);
        } else { app.type = 1; app.m[0] = (long)gd; }
        m = premier(&app);
        while (m && n < MOTEURS_MAX) {
            static unsigned char nom[260];
            long l = 0, vendeur = -1, ident = -1, revision = -1, rapides = 0, memoire = 0;
            moteurs[n] = m; options[n] = 0;
            gestalt(m, 0, &options[n]); gestalt(m, 1, &rapides); gestalt(m, 2, &vendeur); gestalt(m, 3, &ident);
            gestalt(m, 4, &revision);
            apple[n] = vendeur == 0 && ident == 0;
            nom[0] = 0;
            if (gestalt(m, 5, &l) == 0 && l > 0 && l < 250) gestalt(m, 6, nom);
            nom[259] = 0;
            for (i = 0; i < 63 && nom[i]; i++) noms[n][i] = (nom[i] >= 32 && nom[i] < 127) ? (char)nom[i] : '?';
            noms[n][i] = 0;
            if (!i) { noms[n][0] = '?'; noms[n][1] = 0; }
            if (mac9_est_raveogl(noms[n]) != mac9_raveogl) {                      /* r30 : pas cette fois ; sans OpenGLLibrary, le sélecteur 7 le fait déjà planter */
                if (!mac9_raveogl) { t_ajout(t, "MOTEUR mode "); t_ajout(t, nomMode); t_ajout(t, " : "); t_ajout(t, noms[n]); t_ligne(t, " : a son essai a part, RAVEOGL, a la fin"); }
                m = suivant(&app, m);
                continue;
            }
            if (mac9_raveogl) { vider(t); gaia_etape("QAEngineGestalt, memoire de textures"); }
            gestalt(m, 7, &memoire);
            t_ajout(t, "MOTEUR mode "); t_ajout(t, nomMode); t_ajout(t, " "); t_entier(t, n + 1); t_ajout(t, " : "); t_ajout(t, noms[n]);
            t_ajout(t, " ; vendeur "); t_entier(t, vendeur); t_ajout(t, ", moteur "); t_entier(t, ident);
            t_ajout(t, ", revision "); t_entier(t, revision); t_ajout(t, " ; options "); t_hex(t, (unsigned long)options[n]);
            t_ajout(t, ", rapides "); t_hex(t, (unsigned long)rapides); t_ajout(t, " ; memoire de textures "); t_entier(t, memoire / 1024);
            t_ligne(t, " ko");
            n++;
            m = suivant(&app, m);
        }
        if (!n) { t_ajout(t, "Mode "); t_ajout(t, nomMode); t_ligne(t, " : aucun moteur RAVE."); }
        for (k = 0; k < n && !pf_interrompu(); k++) {
            QARect r;
            QAClip c;
            QAContexte *ctx = 0;
            void *texture = 0;
            long err, errTex = 0;
            int tex;
            vider(t);
            {
                Texte q;
                t_init(&q, 128);
                t_ajout(&q, "RAVE, mode "); t_ajout(&q, nomMode); t_ajout(&q, ", "); t_ajout(&q, noms[k]);
                gaia_etape(q.b);
                pf_free(q.b);
            }
            if (mode == 0) {
                r.left = 0; r.top = 0; r.right = LARGEUR; r.bottom = HAUTEUR;
                err = ctxNeuf(&app, &r, 0, moteurs[k], 0, &ctx);
            } else {
                r.left = zone.left; r.top = zone.top; r.right = zone.right; r.bottom = zone.bottom;
                RectRgn(decoupe, &zone);
                c.type = 0; c.rgn = decoupe;
                err = ctxNeuf(&app, &r, &c, moteurs[k], 4 /* kQAContext_DoubleBuffer */, &ctx);
            }
            if (err || !ctx || !ctx->renderStart || !ctx->renderEnd || !ctx->drawTriGouraud) {
                t_ajout(t, "TEST rave."); t_ajout(t, nomMode); t_ajout(t, ".moteur"); t_entier(t, k + 1);
                t_ajout(t, " ECHEC QADrawContextNew, erreur "); t_entier(t, err); t_ajout(t, " ; "); t_ligne(t, noms[k]);
                if (ctx) ctxFin(ctx);
                echecs++;
                continue;
            }
            if (ctx->setFloat) {
                ctx->setFloat(ctx, 1, 1.0f); ctx->setFloat(ctx, 2, 0.08f); ctx->setFloat(ctx, 3, 0.09f); ctx->setFloat(ctx, 4, 0.18f);
            }
            if (ctx->setInt) ctx->setInt(ctx, 0, 1);         /* kQATag_ZFunction = kQAZFunction_LT */
            if ((options[k] & 2) && texNeuve && ctx->drawTriTexture) {       /* kQAOptional_Texture */
                QAImage im;
                void *tx = 0;
                im.width = 64; im.height = 64; im.rowBytes = 256; im.pixmap = damier;
                errTex = texNeuve(moteurs[k], 0, 3 /* kQAPixel_RGB32 */, &im, &tx);
                if (!errTex && tx) { if (texDetacher) texDetacher(moteurs[k], tx); texture = tx; }
            }
            for (tex = rapide; tex < 2 && !pf_interrompu(); tex++) {
                double t0 = pf_secondes(), d;
                long images = 0;
                t_ajout(t, "TEST rave."); t_ajout(t, nomMode); t_ajout(t, ".moteur"); t_entier(t, k + 1);
                t_ajout(t, tex ? ".texture " : ".gouraud ");
                if (tex && !texture) {
                    t_ajout(t, "pas de texture (erreur QATextureNew "); t_entier(t, errTex); t_ajout(t, ") ; "); t_ligne(t, noms[k]);
                    continue;
                }
                do {
                    th_voir((float)(images * 0.02), LARGEUR, HAUTEUR, vu);      /* la même suite d'images partout */
                    if (tex) {
                        for (i = 0; i < th_ns; i++) {
                            st[i].x = vu[i].x; st[i].y = vu[i].y; st[i].z = vu[i].z; st[i].invW = vu[i].invW;
                            st[i].r = st[i].g = st[i].b = 1.0f; st[i].a = 1.0f;
                            st[i].uOverW = vu[i].u * vu[i].invW; st[i].vOverW = vu[i].v * vu[i].invW;
                            st[i].kd_r = vu[i].r; st[i].kd_g = vu[i].g; st[i].kd_b = vu[i].b;
                            st[i].ks_r = st[i].ks_g = st[i].ks_b = 0.0f;
                        }
                        if (ctx->setPtr) ctx->setPtr(ctx, 13, texture);              /* kQATag_Texture */
                        if (ctx->setInt) { ctx->setInt(ctx, 11, 1); ctx->setInt(ctx, 12, 1); }   /* filtre moyen ; Modulate */
                    } else {
                        for (i = 0; i < th_ns; i++) {
                            sg[i].x = vu[i].x; sg[i].y = vu[i].y; sg[i].z = vu[i].z; sg[i].invW = vu[i].invW;
                            sg[i].r = vu[i].r; sg[i].g = vu[i].g; sg[i].b = vu[i].b; sg[i].a = 1.0f;
                        }
                    }
                    ctx->renderStart(ctx, 0, 0);
                    if (tex) for (i = 0; i < th_nt; i++) ctx->drawTriTexture(ctx, &st[th_t[i][0]], &st[th_t[i][1]], &st[th_t[i][2]], 0);
                    else for (i = 0; i < th_nt; i++) ctx->drawTriGouraud(ctx, &sg[th_t[i][0]], &sg[th_t[i][1]], &sg[th_t[i][2]], 0);
                    ctx->renderEnd(ctx, 0);
                    if (mode == 0) {
                        GrafPtr avant;
                        GetPort(&avant); SetPort((GrafPtr)fen);
                        ForeColor(blackColor); BackColor(whiteColor);
                        CopyBits((BitMap *)*GetGWorldPixMap(gw), &((GrafPtr)fen)->portBits, &z, &zone, srcCopy, 0);
                        SetPort(avant);
                    }
                    images++;
                    d = pf_secondes() - t0;
                } while (d < DUREE);
                {
                    double ips = (double)images / d;
                    t_reel(t, ips, 1); t_ajout(t, " images/s CRC=00000000 NS="); t_reel(t, d * 1.0e9 / (double)images, 1);
                    t_ajout(t, " ; "); t_ligne(t, noms[k]);
                    mesures++;
                    if (apple[k]) { if (ips > ipsLogiciel) ipsLogiciel = ips; }
                    else if (ips > ipsAutre) { ipsAutre = ips; for (i = 0; i < 63 && noms[k][i]; i++) nomAutre[i] = noms[k][i]; nomAutre[i] = 0; }
                    if (ips > meilleur) { meilleur = ips; for (i = 0; i < 63 && noms[k][i]; i++) meilleurNom[i] = noms[k][i]; meilleurNom[i] = 0; }
                }
            }
            if (texture && texFin) texFin(moteurs[k], texture);
            ctxFin(ctx);
        }
    }
    if (gw) DisposeGWorld(gw);
    DisposeRgn(decoupe);
    {                                                        /* l'image s'efface */
        GrafPtr avant;
        GetPort(&avant); SetPort((GrafPtr)fen);
        ForeColor(blackColor); PaintRect(&zone);
        SetPort(avant);
    }
    t_init(&v, 128);
    t_entier(&v, mesures); t_ajout(&v, " mesures");
    if (echecs) { t_ajout(&v, ", "); t_entier(&v, echecs); t_ajout(&v, " ECHEC(S)"); }
    if (mesures) { t_ajout(&v, " ; au mieux "); t_reel(&v, meilleur, 0); t_ajout(&v, " images/s ("); t_ajout(&v, meilleurNom); t_ajout(&v, ")"); }
    for (i = 0; i < 99 && i < v.n; i++) verdict[i] = v.b[i];
    verdict[i] = 0;
    pf_free(v.b);
    return mesures;
}

int rave_essai(WindowPtr fen, Texte *t, char *verdict) { rapide = 0; return rave_tout(fen, t, verdict); }

/* r29, essai NIVEAU : images par seconde de la théière texturée, à l'écran : le moteur logiciel d'Apple, et le meilleur
   des autres (celui de l'émulateur, ou de la carte) ; 0 : pas de tel moteur. « nom » (64 caractères) : cet autre. */
void rave_niveau(WindowPtr fen, double *logiciel, double *autre, char *nom) {
    char verdict[100];
    Texte t;
    int i;
    rapide = 1; ipsLogiciel = 0.0; ipsAutre = 0.0; nomAutre[0] = 0;
    t_init(&t, 4000);
    rave_tout(fen, &t, verdict);
    pf_free(t.b);
    *logiciel = ipsLogiciel; *autre = ipsAutre;
    for (i = 0; i < 63 && nomAutre[i]; i++) nom[i] = nomAutre[i];
    nom[i] = 0;
}
