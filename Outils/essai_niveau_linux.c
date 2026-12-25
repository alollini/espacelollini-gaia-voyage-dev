/* GaiaVoyage — essai sous Linux de l'essai NIVEAU de Gaia Mac OS 9 (Portable/mac9/essai_niveau.c), r29. Fausse boîte à
   outils ; les vraies boucles PowerPC tournent dans qemu-ppc : vérifie les empreintes, le format des lignes, et donne un
   journal à Outils/niveau.py. Les vitesses sont celles de qemu. Ne remplace pas le Mac.
     powerpc-linux-gnu-gcc -O2 -maltivec -static -w -IPortable -IPortable/mac9 Outils/essai_niveau_linux.c \
        Portable/mac9/instructions.c Portable/noyau.c Portable/maths.c -o /tmp/essai_niveau -lm
     qemu-ppc -cpu 7447A_v1.2 /tmp/essai_niveau > /tmp/A.txt
   (qemu ne calcule pas le bit FR du FPSCR : trois lignes « # FPSCR » y sont normales.) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "noyau.h"
#include "plateforme.h"
#define GV_COMMUN_MAC9_H               /* l'en-tête du Mac n'est pas lu : ses types sont ici */
typedef char *Ptr; typedef unsigned char Str255[256]; typedef short OSErr;
typedef struct { short top, left, bottom, right; } Rect;
typedef struct { Ptr baseAddr; short rowBytes; Rect bounds; short pixelSize; } PixMap, BitMap, *PixMapPtr, **PixMapHandle;
typedef struct Port { BitMap portBits; Rect portRect; PixMapPtr pmp; } *GrafPtr, *CGrafPtr, *GWorldPtr, *WindowPtr;
typedef struct { PixMapHandle gdPMap; Rect gdRect; } GDevice, *GDPtr, **GDHandle;
enum { noErr = 0, blackColor = 33, whiteColor = 30, srcCopy = 0 };
int altivec = 1;
static void SetRect(Rect *r, short l, short t, short ri, short b) { r->left = l; r->top = t; r->right = ri; r->bottom = b; }
static void OffsetRect(Rect *r, short dx, short dy) { r->left += dx; r->right += dx; r->top += dy; r->bottom += dy; }
static GWorldPtr port_neuf(int w, int h) {
    GWorldPtr p = calloc(1, sizeof *p);
    p->pmp = calloc(1, sizeof(PixMap)); p->pmp->rowBytes = (short)((w * 4) | 0x8000); p->pmp->pixelSize = 32;
    p->pmp->baseAddr = malloc((size_t)(w * 4) * h); SetRect(&p->portRect, 0, 0, w, h); p->portBits = *p->pmp;
    return p;
}
static OSErr NewGWorld(GWorldPtr *g, short prof, const Rect *r, void *a, void *b, long f) { *g = port_neuf(r->right, r->bottom); return 0; }
static PixMapHandle GetGWorldPixMap(GWorldPtr g) { return &g->pmp; }
static int LockPixels(PixMapHandle pm) { return 1; }
static void DisposeGWorld(GWorldPtr g) { free(g->pmp->baseAddr); free(g->pmp); free(g); }
static Ptr GetPixBaseAddr(PixMapHandle pm) { return (**pm).baseAddr; }
static CGrafPtr port;
static void SetGWorld(CGrafPtr p, GDHandle d) { port = p; }
static void GetGWorld(CGrafPtr *p, GDHandle *d) { *p = port; *d = 0; }
static void SetPort(GrafPtr p) { port = p; } static void GetPort(GrafPtr *p) { *p = port; }
static void ForeColor(long c) { } static void BackColor(long c) { } static void PaintRect(const Rect *r) { }
static void CopyBits(const BitMap *s, const BitMap *d, const Rect *rs, const Rect *rd, short m, void *rg) {   /* recopie droite */
    int y, ps = s->rowBytes & 0x3FFF, pd = d->rowBytes & 0x3FFF;
    if (rd->left < 0 || rd->top < 0) abort();
    for (y = 0; y < rs->bottom - rs->top; y++) memcpy(d->baseAddr + (rd->top + y) * pd + rd->left * 4, s->baseAddr + (rs->top + y) * ps, (size_t)(rs->right - rs->left) * 4);
}
static Ptr NewPtr(long n) { return malloc((size_t)n); }
static void DisposePtr(Ptr p) { free(p); }
static void BlockMoveData(const void *a, void *b, long n) { memcpy(b, a, (size_t)n); }
void *pf_alloc(unsigned long n) { return malloc(n); }
void pf_free(void *p) { free(p); }
double pf_secondes(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
double pf_secondes2(void) { return floor(pf_secondes() * 60.15) / 60.15; }
static int restants = -1;
int pf_interrompu(void) { return restants == 0; }
void pf_message(const char *t) { fprintf(stderr, "[%s]\n", t); if (restants > 0) restants--; }
void mac9_journal_ajouter(const char *t, long n) { fwrite(t, 1, (size_t)n, stdout); }
static const char *moi;
void mac9_entete(Texte *t) {
    t_ajout(t, "# systeme : "); t_ligne(t, moi && moi[0] == 'P' ? "Mac OS 9.2.2 dans Classic, Mac OS X 10.4.11" : "Mac OS 9.0.4");
    t_ajout(t, "# emulateur : "); t_ligne(t, moi ? moi : "aucun ne se nomme (vrai Mac ?)");
}
int sonde_68k_pret(void) { return 1; } int sonde_qd_pret(void) { return 1; }
unsigned long sonde_crc_68k(long n) { volatile long i; for (i = 0; i < n * 4096; i++) ; return 7; }
unsigned long sonde_crc_ppc(long n) { return 7; }
unsigned long sonde_mixed_mode(long n) { volatile long i; for (i = 0; i < n; i++) ; return (unsigned long)i; }
unsigned long sonde_qd_texte(long n) { volatile long i; for (i = 0; i < n * 1000; i++) ; return 0; }
double sonde_qd_texte_car(void) { return 74.0; }
void rave_niveau(WindowPtr f, double *l, double *a, char *nom) { *l = 61.5; *a = moi ? 812.0 : 0.0; strcpy(nom, moi ? "ShapeShift RAVE" : ""); }
void gaia_etape(const char *quoi) { }
int mac9_essayer(void (*f)(void *), void *arg, char *mots, Texte *t) {      /* essayer.c : ici, « p » en 3e argument : RAVE plante */
    strcpy(mots, "exception 4 (essai)");
    if (restants == -2) return 4;
    mots[0] = 0; f(arg); return 0;
}
#include <math.h>
#include "../Portable/mac9/essai_niveau.c"
int main(int c, char **v) {
    char verdict[100];
    int n;
    moi = c > 1 && v[1][0] != '-' ? v[1] : 0;                 /* la ligne de l'émulateur */
    if (c > 2) restants = v[2][0] == 'p' ? -2 : atoi(v[2]);   /* arrêt par l'utilisateur après tant de mesures ; p : RAVE plante */
    n = niveau_essai(port_neuf(1024, 768), verdict);
    fprintf(stderr, "%d mesures ; resume (%d caracteres) : %s\n", n, (int)strlen(verdict), verdict);
    return 0;
}
