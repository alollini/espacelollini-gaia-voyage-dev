/* Voir essai_reprise.py : la fin de Portable/mac9/main_sonde_mac9.c (fenêtre, état, journal, enchaînement) sous Linux.
   Fausse boîte à outils ; les fichiers sont de vrais fichiers du dossier courant. */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <time.h>
#include "noyau.h"
#include "plateforme.h"
typedef unsigned char Str255[256]; typedef short OSErr; typedef unsigned char Boolean; typedef unsigned long OSType_;
#define LONGINT long
typedef struct { short top, left, bottom, right; } Rect;
typedef struct { short v, h; } Point;
typedef struct Port { Rect portRect; } *GrafPtr, *CGrafPtr, *WindowPtr;
typedef struct { short pixelSize; } PixMap, *PixMapPtr, **PixMapHandle;
typedef struct { PixMapHandle gdPMap; Rect gdRect; } GDevice, *GDPtr, **GDHandle;
typedef struct { Rect contrlRect; short valeur; int id; char titre[260]; } ControlRecord, *ControlPtr, **ControlHandle;
typedef struct { short what; long message; Point where; short modifiers; } EventRecord;
typedef struct { short year, month, day, hour, minute, second, dayOfWeek; } DateTimeRec;
enum { everyEvent = -1, updateEvt = 6, keyDown = 3, mouseDown = 1, charCodeMask = 255, cmdKey = 256, inSysWindow = 2, inDrag = 4, inGoAway = 6,
       inContent = 3, noGrowDocProc = 4, plainDBox = 2, checkBoxProc = 1, pushButProc = 0 };
static struct { struct { Rect bounds; } screenBits; } qd;
static PixMap pm = {32}, *ppm = &pm; static GDevice gd0 = {&ppm, {0, 0, 768, 1024}}, *pgd = &gd0;
static GDHandle GetMainDevice(void) { return &pgd; }
static void SetRect(Rect *r, short l, short t, short ri, short b) { r->left = l; r->top = t; r->right = ri; r->bottom = b; }
static void OffsetRect(Rect *r, short a, short b) { r->left += a; r->right += a; r->top += b; r->bottom += b; }
static void InsetRect(Rect *r, short a, short b) { }
static WindowPtr NewCWindow(void *s, Rect *r, const void *t, int v, int p, WindowPtr d, int g, long c) { WindowPtr w = calloc(1, sizeof *w); w->portRect = *r; return w; }
static void DisposeWindow(WindowPtr w) { free(w); }
static ControlHandle tous[20]; static int ncontroles;
static ControlHandle NewControl(WindowPtr w, Rect *r, const unsigned char *t, int v, short val, short a, short b, short proc, long ref) {
    ControlHandle h = malloc(sizeof *h); *h = calloc(1, sizeof **h); (**h).contrlRect = *r; (**h).valeur = val; (**h).id = (int)ref;
    memcpy((**h).titre, t + 1, t[0]); tous[ncontroles++] = h; return h;
}
static short GetControlValue(ControlHandle c) { return (**c).valeur; }
static void SetControlValue(ControlHandle c, short v) { (**c).valeur = v; }
#define RIEN(n) static void n() { }
RIEN(SetPort) RIEN(InitCursor) RIEN(BeginUpdate) RIEN(EndUpdate) RIEN(EraseRect) RIEN(TextFont) RIEN(TextSize) RIEN(TextFace) RIEN(MoveTo)
RIEN(DrawControls) RIEN(PenSize) RIEN(FrameRoundRect) RIEN(PenNormal) RIEN(SystemClick) RIEN(DragWindow) RIEN(GlobalToLocal) RIEN(SizeWindow) RIEN(MoveWindow) RIEN(ShowWindow) RIEN(LineTo)
static int TrackGoAway(WindowPtr w, Point p) { return 0; }
static void Delay(long n, long *x) { }
static void DrawString(const unsigned char *p) { printf("  texte : %.*s\n", p[0], p + 1); }
static short StringWidth(const unsigned char *p) { return (short)(p[0] * 6); }
void pascal_mac(const char *s, Str255 p) { int n = 0; while (s[n] && n < 255) { p[n + 1] = (unsigned char)s[n]; n++; } p[0] = (unsigned char)n; }
static const char *bouton;                                    /* le bouton pressé ; rien : Entrée */
static WindowPtr fenetre_cases;
static int etapev;
static int WaitNextEvent(int m, EventRecord *e, long s, void *r) {
    int i;
    memset(e, 0, sizeof *e);
    if (etapev++ == 0) { e->what = updateEvt; e->message = (long)fenetre_cases; return 1; }
    for (i = 0; i < ncontroles; i++) if ((**tous[i]).id < 100) printf("  [%c] %s\n", (**tous[i]).valeur ? 'x' : ' ', (**tous[i]).titre);
    if (bouton) { e->what = mouseDown; return 1; }
    e->what = keyDown; e->message = 13; return 1;
}
static short FindWindow(Point p, WindowPtr *w) { *w = fenetre_cases; return inContent; }
static int FindControl(Point p, WindowPtr w, ControlHandle *c) { int i; for (i = 0; i < ncontroles; i++) if (!strcmp((**tous[i]).titre, bouton)) { *c = tous[i]; return 1; } printf("PAS DE BOUTON %s\n", bouton); exit(9); }
static int TrackControl(ControlHandle c, Point p, void *f) { return 1; }
static void GetDateTime(unsigned long *s) { *s = (unsigned long)time(0); }
static void SecondsToDate(unsigned long s, DateTimeRec *d) { time_t t = (time_t)s; struct tm *m = localtime(&t); d->hour = (short)m->tm_hour; d->minute = (short)m->tm_min; d->second = (short)m->tm_sec; }

/* ---- commun_mac9.c, sur de vrais fichiers ; retours '\r' comme là-bas */
#define MAC9_RESUME 118
char mac9_journal[32] = ""; const char *mac9_sortie = "ici"; int altivec = 1;
void *pf_alloc(unsigned long n) { return malloc(n); } void pf_free(void *p) { free(p); }
double pf_secondes(void) { return (double)clock() / CLOCKS_PER_SEC; }
static int stop; int pf_interrompu(void) { return stop || 1; }
void pf_message(const char *t) { printf("  message : %s\n", t); }
void pf_ecran(int *w, int *h) { *w = 1024; *h = 768; }
long pf_lire_integre(unsigned char **b) { *b = malloc(4); return 4; }
int mac9_existe(const char *n) { FILE *f = fopen(n, "rb"); if (f) fclose(f); return f != 0; }
long pf_lire(const char *n, unsigned char **b) { FILE *f = fopen(n, "rb"); long k; if (!f) return -1; fseek(f, 0, 2); k = ftell(f); rewind(f); *b = malloc((size_t)k + 1); k = (long)fread(*b, 1, (size_t)k, f); fclose(f); return k; }
static void cr(FILE *f, const char *t, long n) { long i; for (i = 0; i < n; i++) fputc(t[i] == '\n' ? '\r' : t[i], f); }
int pf_ecrire(const char *n, const char *t, long k) { FILE *f = fopen(n, "wb"); cr(f, t, k); fclose(f); return 0; }
void mac9_effacer(const char *n) { remove(n); }
void mac9_demarrer(void) { }
static const char *classic;
int mac9_sssi(char *e, int m) { if (classic) return 0; strcpy(e, "ShapeShiftShaver r80"); return 1; }
int mac9_classic(char *e, int m) { if (classic) strcpy(e, "10.4.12"); return classic != 0; }
int mac9_identite(char *e, int m) { return mac9_sssi(e, m); }
int mac9_machine(char *m) { strcpy(m, classic ? "Classic" : "Sr80essai"); return (int)strlen(m); }
void mac9_journal_nommer(const char *r) { static int n; if (r && r[0]) strcpy(mac9_journal, r); else { do sprintf(mac9_journal, "J%d.txt", ++n); while (mac9_existe(mac9_journal)); } }
void mac9_journal_ajouter(const char *t, long n) { FILE *f = fopen(mac9_journal, "ab"); cr(f, t, n); fclose(f); }
long mac9_journal_taille(void) { FILE *f = fopen(mac9_journal, "ab"); long n; fseek(f, 0, 2); n = ftell(f); fclose(f); return n; }
void mac9_journal_ligne_a(long p, const char *t) { FILE *f = fopen(mac9_journal, "r+b"); int k = 0; char l[MAC9_RESUME + 1]; if (p < 0) { fclose(f); return; } while (k < MAC9_RESUME && t[k]) { l[k] = t[k]; k++; } while (k < MAC9_RESUME) l[k++] = ' '; l[MAC9_RESUME] = '\r'; fseek(f, p, 0); fwrite(l, 1, sizeof l, f); fclose(f); }

/* ---- les essais, faux : « plante » (arrêt brutal : le programme s'arrête net) ou « exception » (rattrapée) à l'étape dite */
static const char *plante = "", *exception = "";
static jmp_buf retour; static int garde;
int mac9_raveogl = 0;
void gaia_etape(const char *q);
static void etape_faite(const char *nom) {
    printf("  > %s\n", nom);
    if (!strcmp(nom, plante)) { printf("  ARRET BRUTAL\n"); fflush(stdout); _Exit(0); }
    if (!strcmp(nom, exception)) { if (!garde) { printf("EXCEPTION SANS GARDE\n"); exit(8); } longjmp(retour, 1); }
}
int mac9_essayer(void (*f)(void *), void *a, char *mots, Texte *t) {
    mots[0] = 0;
    if (setjmp(retour)) { garde = 0; strcpy(mots, "exception 4 (adresse absente), PC 01234567, adresse 00000010"); t_ligne(t, "  (registres)"); return 4; }
    garde = 1; f(a); garde = 0; return 0;
}
int monde_essai(char *v) { etape_faite("monde"); strcpy(v, "1 103 093 etoiles"); return 0; }
int mac9_opengl(long *e) { return 1; }
int rave_prevoir(char *par) { strcpy(par, "RAVE, essai"); return 1; }
int rave_dessiner(int (*f)(void), char *par) { strcpy(par, "RAVE, essai"); return f(); }
int niveau_essai(WindowPtr f, char *v) { gaia_etape("processeur"); etape_faite("niveau"); strcpy(v, "28 mesures"); return 1; }
int rave_essai(WindowPtr f, Texte *t, char *v) { gaia_etape(mac9_raveogl ? "RAVE, RAVEOGL" : "RAVE, Apple"); etape_faite(mac9_raveogl ? "raveogl" : "theiere"); t_ligne(t, "TEST rave 1"); strcpy(v, "2 mesures"); return 1; }
int ravecheck_essai(WindowPtr f, char *v) { gaia_etape("RaveCheck, scene 1"); etape_faite(mac9_raveogl ? "raveogl.check" : "ravecheck"); strcpy(v, "20 scenes"); return 1; }
long sonde_sss_essai(char *v) { etape_faite("sonde"); strcpy(v, "21684 cas"); return 1; }
static void banc(const char *nom) {                           /* comme banc_sss.c : il saute l'étape « en cours » d'un arrêt brutal */
    unsigned char *b = 0; long n = pf_lire("GaiaVoyage banc etat.txt", &b); char l[200];
    if (n > 0) { b[n] = 0; if (strstr((char *)b, nom)) { printf("  > %s SAUTE par le banc\n", nom); return; } }
    sprintf(l, "Gaia banc r38 - etat (ne pas modifier)\nen cours : %s\n", nom); pf_ecrire("GaiaVoyage banc etat.txt", l, (long)strlen(l));
    etape_faite(nom);
}
int banc_sss_lancer(int c, int a) { banc("banc.fpu"); return 0; }
int banc_graph_lancer(WindowPtr f) { banc("gfx.gl.ouverture"); return 0; }
void banc_sss_nettoyer(void) { } int banc_sss_rates(void) { return 0; } double banc_sss_mhz(void) { return 368.0; }
int sonde_passes_max, sonde_visuel; double sonde_ips, sonde_orbite, sonde_tenue, sonde_etoiles; long sonde_reduites; float sonde_gaz = 1; char sonde_bilan[200];
int mac9_composants(Texte *m, Texte *i, Texte *n) { t_ajout(m, "aucun"); t_ajout(i, "aucun"); return 0; }      /* composants.c : joué par essai_enchainement.py */
int sonde_lancer(void) { etape_faite("animation"); sonde_ips = 14.4; return 0; }
int sonde_performance(void) { etape_faite(sonde_orbite > 0 ? "orbite" : "visuel"); return 0; }
void (*__DTOR_LIST__[2])(void); void (*__CTOR_LIST__[2])(void); void (*__stdio_exit_handler)(void);
static WindowPtr fen; static Rect ecran; static int SW, SH, profondeur, quitter;
static void masquer(int m) { } static void tout_redessiner(void) { } static void texte2(const char *s) { }
enum { mDownMask = 2, keyDownMask = 8, autoKeyMask = 32 }; static void FlushEvents(int m, int a) { } static long TickCount(void) { return 0; }
static char titre_essai[80]; static long debut_tics; static int dessine;
static int lire_auto(void) { return 0; }
#define NewCWindow(a, b, t, v, p, d, g, c) (fenetre_cases = NewCWindow(a, b, t, v, p, d, g, c))
#define main gaia
#include "extrait.inc"
#undef main
int main(int c, char **v) {
    int i;
    for (i = 1; i + 1 < c; i += 2) {
        if (v[i][0] == 'p') plante = v[i + 1];
        if (v[i][0] == 'e') exception = v[i + 1];
        if (v[i][0] == 'b') bouton = v[i + 1];
        if (v[i][0] == 'c') classic = v[i + 1];
    }
    return gaia();
}
