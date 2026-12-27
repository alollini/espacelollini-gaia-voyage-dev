/* Voir essai_enchainement.py : TOUT le programme Gaia de Mac OS 9 (fenêtre du lancement, monde, orbite, animation, visuel) en code PowerPC
   sous Linux (qemu-ppc). Fausse boîte à outils ; l'écran et les GWorld sont de vrais blocs suivis d'une page interdite : un octet
   écrit de trop arrête tout, comme sur le Mac. Né du plantage de la r33 à la r35 (l'orbite laissait ses images à l'animation). */
#include "Mac.h"
#include "noyau.h"
#include "plateforme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <setjmp.h>
#include <time.h>
#include <sys/mman.h>
#include <unistd.h>

/* ---- mémoire gardée */
typedef struct { size_t total; char *debut; } Garde;
static void *garder(unsigned long n) {
    size_t p = 4096, utile = (n + 15) & ~15UL, t = ((utile + sizeof(Garde) + p - 1) & ~(p - 1)) + p;
    char *b = mmap(0, t, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *r;
    if (b == MAP_FAILED) return 0;
    mprotect(b + t - p, p, PROT_NONE);
    r = b + t - p - utile;
    ((Garde *)r)[-1].total = t; ((Garde *)r)[-1].debut = b;
    return r;
}
static void lacher(void *q) { if (q) { Garde g = ((Garde *)q)[-1]; munmap(g.debut, g.total); } }
static unsigned long plafond = ~0UL;                            /* « m » : au-delà, pas de mémoire : le petit monde (scénarios rapides) */
void *pf_alloc(unsigned long n) { return n > plafond ? 0 : garder(n); }
void pf_free(void *p) { lacher(p); }

/* ---- horloge, événements : « ESSAI:secondes:c » (clic) ou « :q » (touche q), dans l'ordre */
static double t_base;
double pf_secondes(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9 - t_base; }
long TickCount(void) { return (long)(pf_secondes() * 60.15); }
static char essai_en_cours[40] = "(fenetre)"; static double essai_debut;
static const char *script[20]; static int nscript, iscript;
static char *cocher[20]; static int ncocher;                       /* titres (début) des cases à basculer avant Lancer */

/* ---- dessin */
struct Qd qd; short SW0 = 1280, SH0 = 720;
static PixMap pmEcran, *ppmEcran = &pmEcran; static GDevice gd0, *pgd = &gd0; static struct Port ecranPort, *port = &ecranPort; static GDHandle dev = &pgd;
static unsigned int fore = 0;
GDHandle GetMainDevice(void) { return &pgd; }
void SetRect(Rect *r, short l, short t, short ri, short b) { r->left = l; r->top = t; r->right = ri; r->bottom = b; }
void OffsetRect(Rect *r, short a, short b) { r->left += a; r->right += a; r->top += b; r->bottom += b; }
static GWorldPtr port_neuf(int w, int h, int prof) {
    GWorldPtr p = calloc(1, sizeof *p); int o = prof / 8;
    p->pmp = calloc(1, sizeof(PixMap)); p->pmp->rowBytes = (short)((w * o) | 0x8000); p->pmp->pixelSize = (short)prof;
    p->pmp->baseAddr = garder((unsigned long)(w * o) * h); if (!p->pmp->baseAddr) return 0;
    SetRect(&p->portRect, 0, 0, w, h); p->pmp->bounds = p->portRect; p->portBits = *(BitMap *)p->pmp; p->portBits.pixelSize = prof;
    return p;
}
static int ngw = 0;
OSErr NewGWorld(GWorldPtr *g, short prof, const Rect *r, void *a, void *b, long f) { *g = port_neuf(r->right - r->left, r->bottom - r->top, prof); if (*g) ngw++; return *g ? 0 : -108; }
void DisposeGWorld(GWorldPtr g) { lacher(g->pmp->baseAddr); free(g->pmp); free(g); ngw--; }
PixMapHandle GetGWorldPixMap(GWorldPtr g) { return &g->pmp; }
char *GetPixBaseAddr(PixMapHandle h) { return (**h).baseAddr; }
int LockPixels(PixMapHandle h) { return 1; }
void GetGWorld(CGrafPtr *p, GDHandle *d) { *p = port; *d = dev; }
void SetGWorld(CGrafPtr p, GDHandle d) { port = p; }
void SetPort(GrafPtr p) { port = p; } void GetPort(GrafPtr *p) { *p = port; }
void ForeColor(long c) { fore = c == whiteColor ? 0xFFFFFF : 0; } void BackColor(long c) { }
void RGBForeColor(const RGBColor *c) { fore = (c->red >> 8) << 16 | (c->green >> 8) << 8 | c->blue >> 8; }
void PaintRect(const Rect *r) {
    int x, y; BitMap *b = &port->portBits; int rb = b->rowBytes & 0x3FFF;
    if (b->pixelSize != 32) return;
    for (y = r->top < 0 ? 0 : r->top; y < r->bottom && y < port->portRect.bottom; y++) for (x = r->left < 0 ? 0 : r->left; x < r->right && x < port->portRect.right; x++) *(unsigned int *)(b->baseAddr + y * rb + 4 * x) = fore;
}
static long n_copies;
void CopyBits(const BitMap *s, const BitMap *d, const Rect *a, const Rect *b, short mode, void *rgn) {
    int x, y, sw = a->right - a->left, sh = a->bottom - a->top, dw = b->right - b->left, dh = b->bottom - b->top, rs = s->rowBytes & 0x3FFF, rd = d->rowBytes & 0x3FFF;
    n_copies++;
    if (s->pixelSize != 32 || d->pixelSize != 32) return;
    if (a->right > s->bounds.right || a->bottom > s->bounds.bottom) { printf("FAUX : CopyBits lit hors de l'image source (%d x %d dans %d x %d)\n", a->right, a->bottom, s->bounds.right, s->bounds.bottom); fflush(stdout); _exit(7); }
    for (y = 0; y < dh; y++) { int Y = b->top + y; const unsigned int *l = (const unsigned int *)(s->baseAddr + (a->top + (long)y * sh / dh) * rs) + a->left; unsigned int *o = (unsigned int *)(d->baseAddr + (long)Y * rd);
        if (Y < 0 || Y >= d->bounds.bottom) continue;
        for (x = 0; x < dw; x++) if (b->left + x >= 0 && b->left + x < d->bounds.right) o[b->left + x] = l[(long)x * sw / dw]; }
}
/* ---- texte : gardé, pour vérifier que l'utilisateur voit quelque chose */
static char dernier_texte[256]; static long n_textes; static int px, py;
void MoveTo(short x, short y) { px = x; py = y; }
static int bavard;
static void noter_fenetre(const char *);
void DrawString(const unsigned char *p) {
    int i, k; memcpy(dernier_texte, p + 1, p[0]); dernier_texte[p[0]] = 0;
    noter_fenetre(dernier_texte);
    if (port->portBits.baseAddr == ecranPort.portBits.baseAddr) {
        n_textes++;
        for (i = 0; i < p[0]; i++) for (k = 0; k < 4; k++) { int x = px + 6 * i + k, y = py - 4; if (x >= 0 && x < SW0 && y >= 0 && y < SH0) ((unsigned int *)(ecranPort.portBits.baseAddr))[y * SW0 + x] = 0xFFFFFF; }
        if (bavard) printf("    ecran (%d) : %s\n", py, dernier_texte);
    }
}
short StringWidth(const unsigned char *p) { return (short)(p[0] * 6); }
/* ---- fenêtres, contrôles */
static ControlHandle tous[24]; static int ncontroles; static WindowPtr fenetre;
WindowPtr NewCWindow(void *s, const Rect *r, const unsigned char *t, int v, int p, WindowPtr d, int g, long c) {
    WindowPtr w = calloc(1, sizeof *w); w->portBits = ecranPort.portBits; w->pmp = ecranPort.pmp; w->portRect = *r; OffsetRect(&w->portRect, -r->left, -r->top); if (p == noGrowDocProc) fenetre = w; return w;
}
void SizeWindow(WindowPtr w, short l, short h, int m) { SetRect(&w->portRect, 0, 0, l, h); }
void MoveWindow(WindowPtr w, short x, short y, int d) { int h = w->portRect.bottom; printf("  fenetre %d x %d en %d, %d\n", w->portRect.right, h, x, y); if (x < 0 || y < 40 || y + h > SH0) printf("FAUX : la fenetre depasse l'ecran\n"); }
void ShowWindow(WindowPtr w) { }
void DisposeWindow(WindowPtr w) { if (w == fenetre) fenetre = 0; free(w); }
ControlHandle NewControl(WindowPtr w, const Rect *r, const unsigned char *t, int v, short val, short a, short b, short proc, long ref) {
    ControlHandle h = malloc(sizeof *h); *h = calloc(1, sizeof **h); (**h).contrlRect = *r; (**h).valeur = val; (**h).id = (int)ref; memcpy((**h).titre, t + 1, t[0]); tous[ncontroles++] = h; return h;
}
short GetControlValue(ControlHandle c) { return (**c).valeur; } void SetControlValue(ControlHandle c, short v) { (**c).valeur = v; }
static ControlHandle vise; static int etapev;
static char textes_fenetre[40][256]; static int ntf;
static void photo_fenetre(void) { int i; for (i = 0; i < ntf; i++) printf("  | %s\n", textes_fenetre[i]); ntf = 0; }
int WaitNextEvent(int m, EventRecord *e, long s, void *r) {
    int i;
    memset(e, 0, sizeof *e);
    if (fenetre) {                                              /* la fenêtre du lancement */
        if (etapev++ == 0) { e->what = updateEvt; e->message = (long)fenetre; return 1; }
        if (etapev - 2 < ncocher) {
            vise = 0;
            for (i = 0; i < ncontroles; i++) if (!strncmp((**tous[i]).titre, cocher[etapev - 2], strlen(cocher[etapev - 2]))) vise = tous[i];
            if (!vise) { printf("PAS DE CASE %s\n", cocher[etapev - 2]); exit(9); }
            e->what = mouseDown; return 1;
        }
        for (i = 0; i < ncontroles; i++) if ((**tous[i]).id < 100) printf("  [%c] %s\n", (**tous[i]).valeur ? 'x' : ' ', (**tous[i]).titre);
        photo_fenetre(); e->what = keyDown; e->message = 13; return 1;
    }
    if (iscript < nscript) {                                    /* un geste prévu ? */
        char nom[40]; double t; char g; int k = 0; const char *p = script[iscript];
        while (p[k] && p[k] != ':' && k < 39) { nom[k] = p[k]; k++; } nom[k] = 0;
        sscanf(p + k, ":%lf:%c", &t, &g);
        if (!strcmp(nom, essai_en_cours) && pf_secondes() - essai_debut >= t) { iscript++; printf("  >>> %s\n", p); if (g == 'k') { printf("ARRET BRUTAL (voulu)\n"); fflush(stdout); _exit(99); } if (g == 'p') { static int np; char f[20]; void photo(const char *); sprintf(f, "photo%d.ppm", ++np); photo(f); return 0; } if (g == 'c') e->what = mouseDown; else { e->what = keyDown; e->message = g; } return 1; }
    }
    if (s > 0) usleep(1000 * s);
    return 0;
}
void FlushEvents(int m, int a) { }
short FindWindow(Point p, WindowPtr *w) { *w = fenetre; return inContent; }
short FindControl(Point p, WindowPtr w, ControlHandle *c) { *c = vise; return 1; }
short TrackControl(ControlHandle c, Point p, void *f) { return 1; } int TrackGoAway(WindowPtr w, Point p) { return 0; }
void GetDateTime(unsigned long *s) { *s = (unsigned long)time(0); }
void SecondsToDate(unsigned long s, DateTimeRec *d) { time_t t = (time_t)s; struct tm *m = localtime(&t); d->hour = (short)m->tm_hour; d->minute = (short)m->tm_min; d->second = (short)m->tm_sec; }
void Delay(long n, LONGINT *x) { usleep(16000 * n); }
void BlockMoveData(const void *s, void *d, long n) { memmove(d, s, (size_t)n); }
/* ---- 68k, ressources, images PICT : le strict nécessaire */
static char faux68[2][16]; static char *pf68[2] = {faux68[0], faux68[1]};
Handle Get1Resource(long type, short id) { return (Handle)&pf68[id & 1]; }
long GetHandleSize(Handle h) { return 16; }
UniversalProcPtr NewRoutineDescriptor(ProcPtr p, long i, int isa) { return (UniversalProcPtr)p; }
long CallUniversalProc(UniversalProcPtr p, long info, ...) {
    va_list a; long r; va_start(a, info);
    if ((char *)p == faux68[0]) { const unsigned char *d = va_arg(a, const unsigned char *); long n = va_arg(a, long); const unsigned long *T = va_arg(a, const unsigned long *); unsigned long c = ~va_arg(a, unsigned long); while (n-- > 0) c = T[(c ^ *d++) & 255] ^ (c >> 8); r = (long)~c; }
    else r = va_arg(a, long) + 1;
    va_end(a); return r;
}
static long bidon[64]; static long *pbidon = bidon;
RgnHandle NewRgn(void) { return (RgnHandle)&pbidon; } PicHandle OpenCPicture(const OpenCPicParams *p) { return (PicHandle)&pbidon; }

/* ---- commun_mac9.c, sur de vrais fichiers ; retours '\r' comme là-bas */
#define MAC9_RESUME 118
char mac9_journal[32] = ""; const char *mac9_sortie = "ici"; int altivec = 1; long typeProcesseur = 0x10C;
void pascal_mac(const char *s, Str255 p) { int n = 0; while (s[n] && n < 255) { p[n + 1] = (unsigned char)s[n]; n++; } p[0] = (unsigned char)n; }
long pf_ascii(const char *s, long n, char *d) { memcpy(d, s, n); return n; }
static char *monde_bin;
long pf_lire_integre(unsigned char **b) { FILE *f = fopen(monde_bin, "rb"); long k; if (!f) return -1; fseek(f, 0, 2); k = ftell(f); rewind(f); *b = garder((unsigned long)k); k = (long)fread(*b, 1, (size_t)k, f); fclose(f); return k; }
int mac9_existe(const char *n) { FILE *f = fopen(n, "rb"); if (f) fclose(f); return f != 0; }
long pf_lire(const char *n, unsigned char **b) { FILE *f = fopen(n, "rb"); long k; if (!f) return -1; fseek(f, 0, 2); k = ftell(f); rewind(f); *b = garder((unsigned long)k + 1); k = (long)fread(*b, 1, (size_t)k, f); fclose(f); return k; }
static void cr(FILE *f, const char *t, long n) { long i; for (i = 0; i < n; i++) fputc(t[i] == '\n' ? '\r' : t[i], f); }
static long section = -1;
int pf_ecrire(const char *n, const char *t, long k) {
    if (mac9_journal[0] && !strcmp(n, "GaiaVoyage journal.txt")) { FILE *f = fopen(mac9_journal, "r+b"); if (section < 0) { fseek(f, 0, 2); section = ftell(f); } fseek(f, section, 0); cr(f, t, k); fflush(f); ftruncate(fileno(f), ftell(f)); fclose(f); return 0; }
    { FILE *f = fopen(n, "wb"); cr(f, t, k); fclose(f); } return 0;
}
void mac9_effacer(const char *n) { remove(n); } void pf_effacer(const char *n) { remove(n); }
void mac9_demarrer(void) { } const char *pf_nom(void) { return "Mac OS 9 simule (qemu-ppc)"; } void mac9_infos(Texte *t) { t_ligne(t, "Machine : simulee"); }
static const char *moteur_rave = "sss";                          /* « sss » : un moteur qui marche ; « sss+ » : le même, aux points lents ; « sss- » : le même, lent en tout ; « perdu » : son contexte se perd à la 40e image ; « ogl » : RAVEOGL sans OpenGL ; « non » : le logiciel d'Apple seul */
static int classic(void) { return !strncmp(moteur_rave, "ogl", 3); }      /* « ogl » : sans OpenGL ; « ogl+ » : OpenGL là, mais le moteur plante quand même */
int mac9_sssi(char *e, int m) { if (classic()) { e[0] = 0; return 0; } strcpy(e, "ShapeShiftShaver r82 ; machine essai"); return 1; }
int mac9_classic(char *e, int m) { e[0] = 0; if (classic()) strcpy(e, "10.4.12"); return classic(); }
int mac9_identite(char *e, int m) { if (classic()) { strcpy(e, "Ptolemy-Ports p8 ; machine essai"); return 1; } return mac9_sssi(e, m); }
int mac9_machine(char *m) { strcpy(m, classic() ? "Pp8essai" : "Sr82essai"); return (int)strlen(m); }
int mac9_eclat3d(void) { return 0; }
void mac9_journal_nommer(const char *r) { static int n; if (r && r[0]) strcpy(mac9_journal, r); else { do sprintf(mac9_journal, "J%d.txt", ++n); while (mac9_existe(mac9_journal)); } }
void mac9_journal_ajouter(const char *t, long n) {
    FILE *f = fopen(mac9_journal, "ab"); cr(f, t, n); fclose(f); section = -1;
    if (n > 6 && !strncmp(t, "\n==== ", 6)) { int k = 0; const char *p = t + 6; while (p[k] && strncmp(p + k, " ====", 5) && k < 39) { essai_en_cours[k] = p[k]; k++; } { static long n0; if (n0 || n_textes) printf("    (%ld lignes de texte)\n", n_textes - n0); n0 = n_textes; } essai_en_cours[k] = 0; essai_debut = pf_secondes(); printf("  == %s\n", essai_en_cours); fflush(stdout); }
}
long mac9_journal_taille(void) { FILE *f = fopen(mac9_journal, "ab"); long n; fseek(f, 0, 2); n = ftell(f); fclose(f); return n; }
void mac9_journal_ligne_a(long p, const char *t) { FILE *f = fopen(mac9_journal, "r+b"); int k = 0; char l[MAC9_RESUME + 1]; if (p < 0) { fclose(f); return; } while (k < MAC9_RESUME && t[k]) { l[k] = t[k]; k++; } while (k < MAC9_RESUME) l[k++] = ' '; l[MAC9_RESUME] = '\r'; fseek(f, p, 0); fwrite(l, 1, sizeof l, f); fclose(f); }

/* ---- RAVE : un faux moteur */
typedef struct { long left, right, top, bottom; } QARect; typedef struct QAC QAC;
struct QAC { void *prive; long version; void (*setFloat)(QAC *, long, float); void (*setInt)(QAC *, long, unsigned long); void (*setPtr)(QAC *, long, const void *); void *getFloat, *getInt, *getPtr, *drawPoint, *drawLine, *drawTriGouraud;
    void (*drawTriTexture)(const QAC *, const float *, const float *, const float *, unsigned long); void (*drawVGouraud)(const QAC *, unsigned long, long, const float *, const unsigned long *); void (*drawVTexture)(const QAC *, unsigned long, long, const float *, const unsigned long *); void *drawBitmap; void (*renderStart)(const QAC *, const QARect *, const QAC *); long (*renderEnd)(const QAC *, const QARect *); void *autres[40]; };
static QAC ctx; static QARect zr; static long rave_images, rave_tri, rave_pts, rave_carres, rave_hors; static int ctx_ouvert, tex_vivantes; static int m_apple, m_autre;
static void r_f(QAC *c, long t, float v) { } static void r_i(QAC *c, long t, unsigned long v) { } static void r_p(QAC *c, long t, const void *v) { }
static unsigned int *ecran_px(int x, int y) { return (unsigned int *)ecranPort.portBits.baseAddr + (zr.top + y) * SW0 + zr.left + x; }
static void r_debut(const QAC *c, const QARect *a, const QAC *b) { int y; for (y = 0; y < zr.bottom - zr.top; y++) memset(ecran_px(0, y), 0, 4 * (zr.right - zr.left)); }
static double dette;      /* « sss- » : une carte lente : 50 microsecondes par triangle avec texture, 2 par pixel d'étoile, payées à la fin de l'image */
static long r_fin(const QAC *c, const QARect *a) { rave_images++; if (moteur_rave[3] == '-') { double t = pf_secondes() + dette; while (pf_secondes() < t) ; } dette = 0; return !strcmp(moteur_rave, "perdu") && rave_images >= 40; }
static int dedans(const float *v) { int k = v[0] >= 0 && v[1] >= 0 && v[0] <= zr.right - zr.left && v[1] <= zr.bottom - zr.top; if (!k) rave_hors++; return k; }
static void r_tri(const QAC *c, const float *a, const float *b, const float *d, unsigned long f) { rave_tri++; dette += 50e-6; if (dedans(a) & dedans(b) & dedans(d)) { int x = (a[0] + b[0] + d[0]) / 3, y = (a[1] + b[1] + d[1]) / 3; if (x < zr.right - zr.left && y < zr.bottom - zr.top) *ecran_px(x, y) = 0x4060A0; } }
static void r_vtex(const QAC *c, unsigned long n, long mode, const float *v, const unsigned long *f) { if (mode != 3 || n % 3) { printf("FAUX : lot de textures\n"); _exit(8); } for (; n; n -= 3, v += 48) r_tri(c, v, v + 16, v + 32, 0); }
static void r_pts(const QAC *c, unsigned long n, long mode, const float *v, const unsigned long *f) {
    if (mode == 3) { if (n % 6) { printf("FAUX : carres d'etoiles\n"); _exit(8); } rave_carres += n / 6; dette += 2e-6 * (n / 6); for (; n; n -= 6, v += 48) { int k; for (k = 0; k < 6; k++) dedans(v + 8 * k); if (v[0] < zr.right - zr.left && v[1] < zr.bottom - zr.top) *ecran_px(v[0], v[1]) = 0xC0C0C0; } return; }
    if (moteur_rave[3] == '+') { double t = pf_secondes() + 2.8e-6 * n; while (pf_secondes() < t) ; }                     /* comme RAVEOGL sur le Mac Pro d'Alex, 27 déc. */
    rave_pts += n; dette += 2e-6 * n; for (; n; n--, v += 8) if (dedans(v) && v[0] < zr.right - zr.left && v[1] < zr.bottom - zr.top) *ecran_px(v[0], v[1]) = 0xC0C0C0; }
static void *r_premier(const void *d) { return &m_apple; } static void *r_suivant(const void *d, const void *m) { return m == &m_apple && strcmp(moteur_rave, "non") ? (void *)&m_autre : 0; }
static long r_gestalt(const void *m, long s, void *r) {
    const char *nom = m == &m_apple ? "Apple Software" : classic() ? "RAVEOGL" : "ShapeShiftShaver OpenGL";
    if (s == 5) *(long *)r = (long)strlen(nom) + 1; else if (s == 6) strcpy(r, nom);
    else if (s == 7 && m == &m_autre && classic()) ((void (*)(void))*(void *volatile *)&(void *){0})();
    else *(long *)r = s == 0 ? 0x7ffff2ff : s == 2 ? (m == &m_autre) : s == 3 ? (m == &m_autre ? 16 : 0) : 0;
    return 0;
}
static long r_ctx(const void *d, const QARect *z, const void *k, const void *m, unsigned long f, QAC **c) {
    if (classic()) ((void (*)(void))*(void *volatile *)&(void *){0})();      /* une fonction d'OpenGL absente */
    zr = *z; if (zr.left < 0 || zr.top < 0 || zr.right > SW0 || zr.bottom > SH0) { printf("FAUX : contexte RAVE hors de l'écran\n"); _exit(7); }
    ctx.setFloat = r_f; ctx.setInt = r_i; ctx.setPtr = r_p; ctx.drawTriTexture = r_tri; ctx.drawVGouraud = r_pts; ctx.drawVTexture = r_vtex; ctx.renderStart = r_debut; ctx.renderEnd = r_fin; ctx_ouvert++; *c = &ctx; printf("    contexte RAVE %ld x %ld en %ld,%ld\n", zr.right - zr.left, zr.bottom - zr.top, zr.left, zr.top); return 0;
}
static void r_ctxfin(QAC *c) { ctx_ouvert--; } static long r_tex(const void *m, unsigned long f, long g, const void *im, void **t) { *t = malloc(4); tex_vivantes++; return 0; } static void r_texfin(const void *m, void *t) { free(t); tex_vivantes--; }
char *mac9_rave(const char *n) {
    return !strcmp(moteur_rave, "aucun") ? 0 : (char *)(!strcmp(n, "QADeviceGetFirstEngine") ? (void *)r_premier : !strcmp(n, "QADeviceGetNextEngine") ? (void *)r_suivant : !strcmp(n, "QAEngineGestalt") ? (void *)r_gestalt : !strcmp(n, "QADrawContextNew") ? (void *)r_ctx
        : !strcmp(n, "QADrawContextDelete") ? (void *)r_ctxfin : !strcmp(n, "QATextureNew") ? (void *)r_tex : !strcmp(n, "QATextureDelete") ? (void *)r_texfin : (void *)0);
}
int mac9_opengl(long *e) { int absent = !strcmp(moteur_rave, "ogl"); if (e) *e = absent ? -2804 : 0; return !absent; }
int mac9_raveogl = 0; int mac9_est_raveogl(const char *n) { return !strncmp(n, "RAVEOGL", 7); }

/* ---- le Dossier Système (composants.c, le vrai) : ce que chaque machine a dans Extensions (dossier 1) et Tableaux de bord (2) ; « d » : sans DrawSprocketLib ; « g » : OpenGL là, mais il manque un fichier */
static const char *sans = "";
static const struct { int ou; const char *nom; OSType type, createur; } fichiers[] = {{1, "ATI Driver Update", 'INIT', 'ATIx'}, {1, "ATI Radeon 3D Accelerator", 'shlb', 'ATIx'}, {1, "Ati Resource Manager", 'shlb', 'ATIx'}, {1, "Atiyah", 'INIT', 'xxxx'},
    {1, "USB Device Extension", 'INIT', 'usbd'}, {1, "USB Support", 'INIT', 'usbd'}, {1, "FireWire Support", 'INIT', 'fire'}, {1, "QuickTime FireWire DV Enabler", 'ndrv', 'dvfw'}, {1, "AirPort Support", 'INIT', 'airp'}, {1, "NVIDIA Driver Update", 'INIT', 'nvda'},
    {1, "Extension Audio Apple", 'INIT', 'aaud'}, {1, "Apple Enet", 'ndrv', 'cfrg'}, {1, "Horloge r\216seau", 'appe', 'tims'}, {1, "QuickTime\252", 'INIT', 'mpgs'}, {2, "\203conomiseur d'\216nergie", 'APPC', 'wnkl'}, {2, "Son", 'APPC', 'sond'},
    {1, "OpenGLEngine", 'shlb', 'ogl '}, {1, "OpenGLMemory", 'shlb', 'ogl '}, {1, "OpenGLRenderer", 'shlb', 'ogl '}, {1, "OpenGLUtility", 'shlb', 'ogl '}, {1, "OpenGLLibrary", 'shlb', 'ogl '}};
OSErr FindFolder(short v, OSType t, Boolean c, short *vol, LONGINT *dir) { if (v != -32768) return -43; *vol = -1; *dir = t == 'extn' ? 1 : 2; return 0; }
OSErr PBGetCatInfoSync(CInfoPBRec *c) {
    int i, n = 0, gl = mac9_opengl(0) && !strchr(sans, 'g');
    for (i = 0; i < (int)(sizeof fichiers / sizeof *fichiers); i++) {
        if (fichiers[i].ou != c->hFileInfo.ioDirID || (!strncmp(fichiers[i].nom, "OpenGL", 6) && !gl)) continue;
        if (++n == c->hFileInfo.ioFDirIndex) { c->hFileInfo.ioNamePtr[0] = (unsigned char)strlen(fichiers[i].nom); memcpy(c->hFileInfo.ioNamePtr + 1, fichiers[i].nom, strlen(fichiers[i].nom)); c->hFileInfo.ioFlAttrib = 0; c->hFileInfo.ioFlFndrInfo.fdType = fichiers[i].type; c->hFileInfo.ioFlFndrInfo.fdCreator = fichiers[i].createur; return 0; }
    }
    return -43;
}
OSErr GetSharedLibrary(const unsigned char *n, OSType a, int f, ConnectionID *c, Ptr *p, unsigned char *e) { return strchr(sans, 'd') ? -2804 : 0; }

/* ---- essayer.c : les vraies fautes, par signaux ; hors garde : arrêt brutal */
static sigjmp_buf retour[4]; static int garde;
static void faute(int s) { if (garde) siglongjmp(retour[garde - 1], s); { const char m[] = "ARRET BRUTAL (faute de memoire, hors garde)\n"; write(1, m, sizeof m - 1); } _exit(99); }
int mac9_essayer(void (*f)(void *), void *a, char *mots, Texte *t) {
    int s, ici = garde; mots[0] = 0;
    if ((s = sigsetjmp(retour[ici], 1))) { garde = ici; strcpy(mots, "exception 1 (instruction illegale), PC ffc10000"); if (t) t_ligne(t, "  (registres)"); return 1; }
    garde = ici + 1; f(a); garde = ici; return 0;
}
/* ---- les autres essais : faux, mais ils parlent à l'écran et écoutent, comme les vrais ; deux secondes chacun */
static int faux_essai(const char *nom, char *v) {
    double t0 = pf_secondes(); long n0 = n_textes; char m[80]; int i = 0;
    while (pf_secondes() - t0 < 2.0 && !pf_interrompu()) { sprintf(m, "%s : mesure %d", nom, ++i); pf_message(m); usleep(100000); }
    printf("  > %s : %.1f s, %ld lignes a l'ecran\n", nom, pf_secondes() - t0, n_textes - n0);
    if (n_textes == n0) printf("FAUX : rien a l'ecran pendant %s\n", nom);
    if (v) sprintf(v, "%d mesures", i); return i;
}
int niveau_essai(WindowPtr f, char *v) { return faux_essai("niveau", v); } int rave_essai(WindowPtr f, Texte *t, char *v) { if (mac9_raveogl) r_ctx(0, 0, 0, 0, 0, 0); return faux_essai("theiere", v); }
int ravecheck_essai(WindowPtr f, char *v) { return faux_essai("ravecheck", v); } long sonde_sss_essai(char *v) { return faux_essai("sonde", v); }
int banc_sss_lancer(int c, int a) { faux_essai("banc", 0); return 0; } int banc_graph_lancer(WindowPtr f) { faux_essai("graphique", 0); return 0; }
void banc_sss_nettoyer(void) { } int banc_sss_rates(void) { return 0; } double banc_sss_mhz(void) { return 368.0; }
void (*__DTOR_LIST__[2])(void); void (*__CTOR_LIST__[2])(void); void (*__stdio_exit_handler)(void);
void photo(const char *nom) { FILE *f = fopen(nom, "wb"); int i; fprintf(f, "P6 %d %d 255\n", SW0, SH0); for (i = 0; i < SW0 * SH0; i++) { unsigned int v = ((unsigned int *)ecranPort.portBits.baseAddr)[i]; fputc(v >> 16, f); fputc(v >> 8, f); fputc(v, f); } fclose(f); }
static void noter_fenetre(const char *t) { if (fenetre && port == (struct Port *)fenetre && ntf < 40) strcpy(textes_fenetre[ntf++], t); }
int gaia(void);
int main(int c, char **v) {
    int i, r; struct sigaction s; struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t); t_base = t.tv_sec - 1;
    memset(&s, 0, sizeof s); s.sa_handler = faute; s.sa_flags = SA_NODEFER; sigaction(SIGSEGV, &s, 0); sigaction(SIGILL, &s, 0); sigaction(SIGBUS, &s, 0); setvbuf(stdout, 0, _IOLBF, 0);
    monde_bin = v[1];
    for (i = 2; i + 1 < c; i += 2) { char o = v[i][0]; if (o == 'r') moteur_rave = v[i + 1]; if (o == 's') script[nscript++] = v[i + 1]; if (o == 'c') cocher[ncocher++] = v[i + 1]; if (o == 'e') sscanf(v[i + 1], "%hdx%hd", &SW0, &SH0); if (o == 'v') bavard = 1; if (o == 'x') sans = v[i + 1]; if (o == 'm') plafond = strtoul(v[i + 1], 0, 10); }
    SetRect(&gd0.gdRect, 0, 0, SW0, SH0); pmEcran.pixelSize = 32; gd0.gdPMap = &ppmEcran; qd.screenBits.bounds = gd0.gdRect;
    { GWorldPtr g = port_neuf(SW0, SH0, 32); ecranPort = *g; }
    r = gaia();
    printf("fin : code %d ; GWorld restants %d ; contextes RAVE ouverts %d, textures %d ; RAVE : %ld images, %ld triangles, %ld points, %ld carres d'un pixel, %ld hors de l'image\n", r, ngw, ctx_ouvert, tex_vivantes, rave_images, rave_tri, rave_pts, rave_carres, rave_hors);
    if (rave_hors) printf("FAUX : des sommets hors de l'image\n");
    return r;
}
