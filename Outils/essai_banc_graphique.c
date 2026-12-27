/* GaiaVoyage — essai sous Linux du banc graphique de la sonde Mac OS 9 (Portable/mac9/banc_graphique.inc), 0.22.
   Fausse boîte à outils, faux DrawSprocket, faux OpenGL : vérifie l'enchaînement des appels, les bornes des
   tableaux (ASan) et le format du journal avant qu'Alex ne lance la sonde sur un vrai Mac. Ne remplace pas le Mac.
     cd Portable && gcc -g -O1 -fsanitize=address,undefined -w -I. -Imac9 ../Outils/essai_banc_graphique.c \
        noyau.c maths.c -o /tmp/essai_gfx -lm
     /tmp/essai_gfx 1920 1200            (largeur, hauteur de l'écran)
     /tmp/essai_gfx 1024 768 d           (d : sans DrawSprocket ; g : sans OpenGL ; o : options refusées à la réservation ; s : taille pas sûre)
     /tmp/essai_gfx 1024 768 x gfx.gl.640x480.poly      (un essai à sauter, comme après un plantage)
     /tmp/essai_gfx 1024 768 x - aglCreateContext       (r30 : cette fonction plante ; rattrapé, la suite se fait)
   Doit finir par « code 0 », sans message d'ASan ; « essais annonces » = « total affiche » quand rien ne manque. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <setjmp.h>
#include "noyau.h"
#include "plateforme.h"
#define GV_PF 1
typedef unsigned int ul32x;
#define ul32 ul32x
typedef char *Ptr; typedef Ptr *Handle; typedef unsigned char Str255[256]; typedef const unsigned char *ConstStr63Param;
typedef short OSErr; typedef unsigned char Boolean; typedef long SymClass; typedef long ConnectionID; typedef long Size;
typedef struct { short top, left, bottom, right; } Rect;
typedef struct { short v, h; } Point;
typedef struct { unsigned short red, green, blue; } RGBColor;
typedef struct { Ptr baseAddr; short rowBytes; Rect bounds; short pixelSize; } PixMap, BitMap, *PixMapPtr, **PixMapHandle;
typedef struct Port { BitMap portBits; PixMapPtr pmp; PixMapHandle pm; } *GrafPtr, *CGrafPtr, *GWorldPtr, *WindowPtr;
typedef struct { PixMapHandle gdPMap; Rect gdRect; } GDevice, *GDPtr, **GDHandle;
typedef struct { short polySize; Rect polyBBox; Point polyPoints[4]; } Polygon, **PolyHandle;
enum { noErr = 0, blackColor = 33, whiteColor = 30, srcCopy = 0, useTempMem = 4, plainDBox = 2 };
static long appels[64]; static const char *noms_appels[64]; static int nappels;
static void compte(const char *n) { int i; for (i = 0; i < nappels; i++) if (!strcmp(noms_appels[i], n)) { appels[i]++; return; } noms_appels[nappels] = n; appels[nappels++] = 1; }
static void SetRect(Rect *r, short l, short t, short ri, short b) { r->left = l; r->top = t; r->right = ri; r->bottom = b; }
static void OffsetRect(Rect *r, short dx, short dy) { r->left += dx; r->right += dx; r->top += dy; r->bottom += dy; }
static struct Port *port_neuf(int w, int h, int prof) {
    struct Port *p = calloc(1, sizeof *p);
    p->pmp = calloc(1, sizeof(PixMap)); p->pm = &p->pmp;
    p->pmp->rowBytes = (short)(((w * prof / 8 + 15) & ~15) | 0x8000); p->pmp->pixelSize = (short)prof;
    p->pmp->baseAddr = malloc((size_t)(p->pmp->rowBytes & 0x3FFF) * h);
    SetRect(&p->pmp->bounds, 0, 0, (short)w, (short)h); p->portBits = *p->pmp;
    return p;
}
static void port_libre(struct Port *p) { free(p->pmp->baseAddr); free(p->pmp); free(p); }
static OSErr NewGWorld(GWorldPtr *g, short prof, const Rect *r, void *a, void *b, long f) { *g = port_neuf(r->right, r->bottom, prof); compte("NewGWorld"); return 0; }
static PixMapHandle GetGWorldPixMap(GWorldPtr g) { return g->pm; }
static Boolean LockPixels(PixMapHandle pm) { return 1; }
static void UnlockPixels(PixMapHandle pm) { }
static void DisposeGWorld(GWorldPtr g) { port_libre(g); compte("DisposeGWorld"); }
static Ptr GetPixBaseAddr(PixMapHandle pm) { return (**pm).baseAddr; }
static CGrafPtr port_courant;
static CGrafPtr dsp_port;                      /* r37 : le tampon de DrawSprocket n'est pas un GWorld : il lui faut un appareil */
static void SetGWorld(CGrafPtr p, GDHandle d) { if (p == dsp_port && p && !d) { printf("FAUX : SetGWorld sans appareil sur le tampon de DrawSprocket\n"); abort(); } port_courant = p; }
static void GetGWorld(CGrafPtr *p, GDHandle *d) { *p = port_courant; *d = 0; }
static void ForeColor(long c) { } static void BackColor(long c) { } static void RGBForeColor(const RGBColor *c) { }
static void CopyBits(const BitMap *s, const BitMap *d, const Rect *rs, const Rect *rd, short m, void *rg) { compte("CopyBits"); }
static void PaintRect(const Rect *r) { compte("PaintRect"); }
static void PaintPoly(PolyHandle p) { if ((**p).polySize != 26) abort(); compte("PaintPoly"); }
static void GetCPixel(short h, short v, RGBColor *c) { c->red = 0; compte("GetCPixel"); }
static Polygon poly1, *poly1p = &poly1;
static PolyHandle OpenPoly(void) { poly1.polySize = 26; return &poly1p; }
static void ClosePoly(void) { } static void MoveTo(short h, short v) { } static void LineTo(short h, short v) { }
static void HLock(Handle h) { } static void HUnlock(Handle h) { } static void KillPoly(PolyHandle p) { }
static GDevice ecran1, *ecran1p = &ecran1;
static GDHandle GetMainDevice(void) { return &ecran1p; }
static OSErr Gestalt(long s, long *v) { *v = 0x0172; return s == 0x64737076 ? 0 : -5551; }
static Ptr NewPtr(long n) { return malloc((size_t)n); }
static void DisposePtr(Ptr p) { free(p); }
static OSErr MemError(void) { return 0; }
static WindowPtr NewCWindow(void *s, const Rect *r, ConstStr63Param t, Boolean v, short proc, WindowPtr d, Boolean g, long ref) { compte("NewCWindow"); return port_neuf(r->right - r->left, r->bottom - r->top, 32); }
static void DisposeWindow(WindowPtr w) { port_libre(w); compte("DisposeWindow"); }
static void FSClose(long r) { } static void FlushVol(void *a, long v) { }

/* ---- faux DrawSprocket */
typedef struct { long frequence; unsigned long largeur, hauteur, r1, r2, couleurs; void *table; unsigned long options, mT, mE, pT, pE, pages; } FAttr;
static struct Port *dsp_tampon; static int dsp_actif, dsp_reserve;
static long fDSpStartup(void) { compte("DSpStartup"); return 0; }
static long fDSpShutdown(void) { if (dsp_actif || dsp_reserve) abort(); compte("DSpShutdown"); return 0; }
static long dsp_refus;                         /* essai « o » : la réservation refuse les options ; « s » : taille pas marquée sûre */
static long fFind(FAttr *a, void **c) { if (a->options) return -30446; /* r37 : comme le vrai */ printf("    [DSp] trouver %lux%lu masques %lu/%lu prof %lu/%lu pages %lu couleurs %lu\n", a->largeur, a->hauteur, a->mT, a->mE, a->pT, a->pE, a->pages, a->couleurs); *c = (void *)0x1234; return 0; }
static long fReserve(void *c, FAttr *a) { if (dsp_reserve) abort(); if (dsp_refus == 'o' && a->options) return -30443; dsp_reserve = 1; dsp_tampon = dsp_port = port_neuf((int)a->largeur, (int)a->hauteur, (int)a->pT); printf("    [DSp] reserver options %lu\n", a->options); return 0; }
static long fRelease(void *c) { if (!dsp_reserve || dsp_actif) abort(); dsp_reserve = 0; port_libre(dsp_tampon); dsp_tampon = dsp_port = 0; return 0; }
static long fSetState(void *c, unsigned long e) { if (!dsp_reserve) abort(); dsp_actif = e == 0; return e == 0 && dsp_refus == 's' ? -30448 : 0; }
static long fBack(void *c, unsigned long s, CGrafPtr *p) { if (!dsp_actif) abort(); *p = dsp_tampon; return 0; }
static long fSwap(void *c, void *o, void *r) { if (!dsp_actif) abort(); compte("DSpContext_SwapBuffers"); return 0; }
static long fFreq(void *c, long *f) { *f = 60 << 16; return 0; }
/* ---- faux OpenGL : lit tout ce qu'on lui donne (ASan voit un débordement) */
static const float *gl_v, *gl_t; static const unsigned char *gl_c; static int gl_ec, gl_et, gl_tex, gl_ok; static double gl_somme;
static void *fChoose(const void *e, long n, const long *a) { int i; printf("    [AGL] format :"); for (i = 0; a[i]; i++) printf(" %ld", a[i]); printf("\n"); return (void *)1; }
static void fDestroyPF(void *f) { }
static void *fCreate(void *f, void *p) { return (void *)2; }
static unsigned char fDestroy(void *c) { gl_ok = 0; return 1; }
static unsigned char fCurrent(void *c) { gl_ok = c != 0; return 1; }
static unsigned char fDrawable(void *c, CGrafPtr p) { return 1; }
static void fSwapGL(void *c) { if (!gl_ok) abort(); compte("aglSwapBuffers"); }
static unsigned char fSetInt(void *c, unsigned long n, const long *v) { printf("    [AGL] entier %lu = %ld\n", n, *v); return 1; }
static void fViewport(long x, long y, long w, long h) { printf("    [GL] viewport %ld %ld %ld %ld\n", x, y, w, h); }
static void fMatrixMode(unsigned long m) { } static void fLoadIdentity(void) { }
static void fOrtho(double g, double d, double b, double h, double p, double l) { printf("    [GL] ortho %g %g %g %g %g %g\n", g, d, b, h, p, l); }
static void fTranslatef(float x, float y, float z) { } static void fRotatef(float a, float x, float y, float z) { if (z != 1.0f) abort(); }
static void fClearColor(float r, float v, float b, float a) { if (a != 1.0f) abort(); } static void fClear(unsigned long m) { if (m != 0x4000) abort(); }
static void fEnable(unsigned long q) { if (q == 0x0DE1) gl_tex = 1; } static void fDisable(unsigned long q) { if (q == 0x0DE1) gl_tex = 0; }
static void fECS(unsigned long t) { if (t == 0x8076) gl_ec = 1; if (t == 0x8078) gl_et = 1; }
static void fDCS(unsigned long t) { if (t == 0x8076) gl_ec = 0; if (t == 0x8078) gl_et = 0; }
static void fVP(long n, unsigned long t, long pas, const void *p) { if (n != 2 || t != 0x1406 || pas) abort(); gl_v = p; }
static void fCP(long n, unsigned long t, long pas, const void *p) { if (n != 4 || t != 0x1401 || pas) abort(); gl_c = p; }
static void fTP(long n, unsigned long t, long pas, const void *p) { if (n != 2 || t != 0x1406 || pas) abort(); gl_t = p; }
static long gl_sommets; static float gl_xmax, gl_ymax;
static void fDrawArrays(unsigned long mode, long premier, long nombre) {
    long i;
    if (mode == 4 && nombre % 3) abort();
    if (mode == 7 && nombre % 4) abort();
    for (i = premier; i < premier + nombre; i++) {
        if (gl_v[2 * i] > gl_xmax) gl_xmax = gl_v[2 * i];
        if (gl_v[2 * i + 1] > gl_ymax) gl_ymax = gl_v[2 * i + 1];
        if (gl_v[2 * i] < 0 || gl_v[2 * i + 1] < 0) abort();
        if (gl_ec) gl_somme += gl_c[4 * i] + gl_c[4 * i + 3];
        if (gl_et) { if (!gl_tex) abort(); gl_somme += gl_t[2 * i] + gl_t[2 * i + 1]; }
    }
    gl_sommets += nombre;
}
static void fTexImage(unsigned long c, long n, long in, long w, long h, long b, unsigned long f, unsigned long t, const void *p) { long i; for (i = 0; i < w * h * 4; i++) gl_somme += ((const unsigned char *)p)[i]; }
static void fTexPar(unsigned long c, unsigned long n, long v) { } static void fTexEnv(unsigned long c, unsigned long n, long v) { }
static void fPixelStore(unsigned long n, long v) { }
static void fReadPixels(long x, long y, long w, long h, unsigned long f, unsigned long t, void *p) { if (y < 0 || h != 1) abort(); memset(p, (int)(y & 255), (size_t)(4 * w)); }
static void fFinish(void) { }
static const unsigned char *fGetString(unsigned long n) { return (const unsigned char *)(n == 0x1F03 ? "GL_ARB_multitexture GL_EXT_texture_env_add GL_EXT_compiled_vertex_array GL_EXT_bgra GL_APPLE_packed_pixel GL_ARB_texture_cube_map GL_EXT_blend_color GL_EXT_blend_minmax" : n == 0x1F01 ? "Faux moteur \xA9 d'essai" : "1.1 essai"); }
static unsigned long fGetError(void) { return 0; }
static void fShadeModel(unsigned long m) { } static void fColor3f(float r, float v, float b) { }
static void fGetIntegerv(unsigned long n, long *v) { *v = 2048; }
static int sans_gl, sans_dsp;
static OSErr GetSharedLibrary(ConstStr63Param b, long a, long f, ConnectionID *c, Ptr *p, Str255 e) {
    const char *n = (const char *)b + 1;
    *c = !strcmp(n, "DrawSprocketLib") ? 1 : !strcmp(n, "OpenGLLibrary") ? 2 : 0;
    if ((*c == 1 && sans_dsp) || (*c == 2 && sans_gl)) *c = 0;
    return *c ? 0 : -2804;
}
static const char *symbole_demande, *fautif = "";
static jmp_buf retour; static int garde;
static long faute(void) { if (!garde) { printf("FAUTE SANS GARDE\n"); exit(8); } printf("    (faute dans %s)\n", fautif); longjmp(retour, 1); }
static OSErr FindSymbol(ConnectionID c, Str255 n, Ptr *adr, SymClass *cl) {
    static const struct { const char *nom; void *f; } table[] = {
        {"DSpStartup", fDSpStartup}, {"DSpShutdown", fDSpShutdown}, {"DSpFindBestContext", fFind}, {"DSpContext_Reserve", fReserve},
        {"DSpContext_Release", fRelease}, {"DSpContext_SetState", fSetState}, {"DSpContext_GetBackBuffer", fBack},
        {"DSpContext_SwapBuffers", fSwap}, {"DSpContext_GetMonitorFrequency", fFreq},
        {"aglChoosePixelFormat", fChoose}, {"aglDestroyPixelFormat", fDestroyPF}, {"aglCreateContext", fCreate}, {"aglDestroyContext", fDestroy},
        {"aglSetCurrentContext", fCurrent}, {"aglSetDrawable", fDrawable}, {"aglSwapBuffers", fSwapGL}, {"aglSetInteger", fSetInt},
        {"glViewport", fViewport}, {"glMatrixMode", fMatrixMode}, {"glLoadIdentity", fLoadIdentity}, {"glOrtho", fOrtho}, {"glTranslatef", fTranslatef},
        {"glRotatef", fRotatef}, {"glClearColor", fClearColor}, {"glClear", fClear}, {"glEnable", fEnable}, {"glDisable", fDisable},
        {"glEnableClientState", fECS}, {"glDisableClientState", fDCS}, {"glVertexPointer", fVP}, {"glColorPointer", fCP}, {"glTexCoordPointer", fTP},
        {"glDrawArrays", fDrawArrays}, {"glTexImage2D", fTexImage}, {"glTexParameteri", fTexPar}, {"glTexEnvi", fTexEnv}, {"glPixelStorei", fPixelStore},
        {"glReadPixels", fReadPixels}, {"glFinish", fFinish}, {"glGetString", fGetString}, {"glGetError", fGetError}, {"glShadeModel", fShadeModel},
        {"glColor3f", fColor3f}, {"glGetIntegerv", fGetIntegerv}};
    unsigned i;
    if (!strcmp(symbole_demande, fautif)) { *adr = (void *)faute; return 0; }
    for (i = 0; i < sizeof table / sizeof table[0]; i++) if (!strcmp(table[i].nom, symbole_demande)) { *adr = table[i].f; return 0; }
    return -2802;
}
/* ---- ce que banc_sss.c fournit au banc graphique */
static char journal_nom[40]; static int journal_numero = 1, journal_prefixe, graphique, silence, complet, nsauter, total, numero;
static const char *resultats_nom; static long limite, jref, volApp, volSortie; static volatile int abandon; static double tbHz = 25e6;
static double horloge; static double sec(void) { horloge += 0.11; return horloge; }
static void repartir(void) { nsauter = 0; numero = 0; total = 0; }     /* r23 : plusieurs bancs à la suite */
static void copier(char *d, const char *s, int max) { int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0; }
static void t_hex8(Texte *t, ul32 v) { char h[9]; sprintf(h, "%08x", v); t_ajout(t, h); }
static void pascal_mac(const char *s, Str255 p) { symbole_demande = s; p[0] = (unsigned char)strlen(s); memcpy(p + 1, s, p[0]); }
static unsigned long ps_crc(const unsigned char *p, long n, unsigned long c) { long i; for (i = 0; i < n; i++) c = (c * 31 + p[i]) & 0xFFFFFFFFu; return c; }
static char essai_nom[56];
int mac9_essayer(void (*f)(void *), void *a, char *mots, Texte *t) {
    mots[0] = 0;
    if (setjmp(retour)) { garde = 0; strcpy(mots, "exception 4 (adresse absente), PC 01234567, adresse 00000010"); if (t) t_ligne(t, "  (registres)"); return 4; }
    garde = 1; f(a); garde = 0; return 0;
}
int mac9_est_raveogl(const char *n) { return !strncmp(n, "RAVEOGL", 7); }
void mac9_effacer(const char *n) { }
static void j_ligne(const char *l) { printf("%s\n", l); }
static void j_texte(Texte *t) { fwrite(t->b, 1, (size_t)t->n, stdout); t->n = 0; }
static const char *a_sauter_nom = "";
static int a_sauter(const char *n) { return !strcmp(n, a_sauter_nom); }
static void etat_lire(void) { } static void etat_ecrire(const char *e, int fin) { } static void j_ouvrir(void) { } static void etalonner(void) { }
static void garde_poser(void) { } static void garde_oter(void) { } static void resume(void) { printf("(resume)\n"); }
static void mac9_infos(Texte *t) { t_ligne(t, "Machine : essai sous Linux"); }
static void rate(const char *n, const char *r) { printf("RATE %s : %s\n", n, r); }
static void resultat(const char *n, double v, const char *u, ul32 crc, double ns) { if (strlen(n) > 55) abort(); printf("TEST %s %.2f %s CRC=%08x\n", n, v, u, crc); }
static int commencer(const char *n) { if (a_sauter(n)) { rate(n, "saute"); return 0; } if (strlen(n) > 47) abort(); copier(essai_nom, n, 56); printf("en cours : %s%s\n", n, silence ? " (silence)" : ""); abandon = 0; numero++; return 1; }
static void finir(const char *n) { printf("fini : %s\n", n); }
void *pf_alloc(unsigned long n) { return malloc(n); } void pf_free(void *p) { free(p); }
double pf_secondes(void) { return 0; } long pf_lire(const char *n, unsigned char **d) { return -1; } long pf_lire_integre(unsigned char **d) { return -1; }
int pf_ecrire(const char *n, const char *t, long k) { return 0; } void pf_afficher(const unsigned int *i, int w, int h) { } void pf_message(const char *t) { }
int pf_interrompu(void) { return 0; } void pf_infos(void *t) { } const char *pf_nom(void) { return "essai"; } double pf_vecteurs(long n) { return 0; }
#include "banc_graphique.inc"
int main(int argc, char **argv) {
    struct Port *e;
    int w = argc > 1 ? atoi(argv[1]) : 1920, h = argc > 2 ? atoi(argv[2]) : 1200, i;
    if (argc > 3) { sans_dsp = strchr(argv[3], 'd') != 0; sans_gl = strchr(argv[3], 'g') != 0; dsp_refus = strchr(argv[3], 'o') ? 'o' : strchr(argv[3], 's') ? 's' : 0; }
    if (argc > 4) a_sauter_nom = argv[4];
    if (argc > 5) fautif = argv[5];
    e = port_neuf(w, h, 32);
    ecran1.gdPMap = e->pm; SetRect(&ecran1.gdRect, 0, 0, (short)w, (short)h);
    banc_graph_lancer(e);
    printf("\nessais annonces : %d (total affiche : %d) ; sommets OpenGL : %ld ; x max %.1f, y max %.1f ; contexte DSp actif : %d\n", numero, total, gl_sommets, gl_xmax, gl_ymax, dsp_actif);
    for (i = 0; i < nappels; i++) printf("  %-26s %ld\n", noms_appels[i], appels[i]);
    return 0;
}
