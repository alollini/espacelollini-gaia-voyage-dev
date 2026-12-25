/* Essai de Portable/mac9/essayer.c sans Mac : voir essai_essayer.py. Ce qui vient d'ordinaire de Mac OS et de Gaia est
   refait ici, au plus court. */
#include "../Portable/mac9/commun_mac9.h"
int mac9_essayer(void (*f)(void *), void *arg, char *mots, Texte *t);
typedef long (*Attrapeur)(void *);
Attrapeur installe = 0;
static Attrapeur InstallExceptionHandler(Attrapeur a) { Attrapeur b = installe; installe = a; return b; }
pascal OSErr GetSharedLibrary(ConstStr63Param b, OSType a, LoadFlags f, ConnectionID *c, Ptr *p, Str255 e) { (void)a; (void)f; (void)p; (void)e; *c = (ConnectionID)5; return b[1] == 'I' && b[0] == 12 ? 0 : -1; }
pascal OSErr FindSymbol(ConnectionID c, ConstStr255Param n, Ptr *p, SymClass *s) { (void)s; *p = (Ptr)InstallExceptionHandler; return c == (ConnectionID)5 && n[0] == 23 && n[8] == 'E' ? 0 : -1; }
int port = 7, rendu = 0;
#undef GetGWorld
#undef SetGWorld
void GetGWorld(CGrafPtr *p, GDHandle *d) { *p = (CGrafPtr)&port; *d = 0; }
void SetGWorld(CGrafPtr p, GDHandle d) { (void)d; if (p == (CGrafPtr)&port) rendu++; }
int mac9_sssi(char *e, int max) { (void)e; (void)max; return 0; }
static char fonds[16384];
static int pris = 0;
void t_init(Texte *t, long n) { t->b = fonds + pris; pris += (int)n; t->n = 0; }
void pf_free(void *p) { (void)p; }
void t_ajout(Texte *t, const char *s) { while (*s) t->b[t->n++] = *s++; t->b[t->n] = 0; }
void t_ligne(Texte *t, const char *s) { t_ajout(t, s); t_ajout(t, "\n"); }
void t_entier(Texte *t, long v) { char c[12]; int k = 11; c[k] = 0; do c[--k] = (char)('0' + v % 10); while (v /= 10); t_ajout(t, c + k); }

/* ---- les fautes */
volatile unsigned long *nulle_part = (unsigned long *)0xDEAD0000UL;
static int profond(int n) { volatile int loin[200]; loin[n] = n; return n ? profond(n - 1) + loin[n] : (int)*nulle_part; }
static void lit(void *p) { *(int *)p = profond(20); }
static void ecrit(void *p) { double d = 1.5; __asm__ volatile ("fmr 20,%0\n\tli 20,77" : : "f"(d) : "fr20", "r20"); nulle_part[1] = 5; *(int *)p = 1; }
static void saute(void *p) { ((void (*)(void *))&nulle_part)(p); }           /* un « vecteur » qui mène nulle part */
static void illegale(void *p) { __asm__ volatile (".long 0"); *(int *)p = 1; }
static void bien(void *p) { *(int *)p = 42; }
static void deborde(void *p) { __asm__ volatile ("lis 1,0x6666\n\tstw 3,0(1)"); *(int *)p = 1; }      /* pile perdue */
static char dedans[100];
static int r_dedans;
static void emboite(void *p) { r_dedans = mac9_essayer(lit, p, dedans, 0); *(int *)p = 43; illegale(p); }
char sortie[8192];
int resultats[8], valeurs[8];
int essai(void) {
    static void (*const F[7])(void *) = {bien, lit, ecrit, saute, illegale, deborde, emboite};
    Texte t;
    int i, garde = 0x1234, justes = 0;
    double x = 2.25;
    t.b = sortie; t.n = 0;
    for (i = 0; i < 7; i++) {
        char mots[100];
        valeurs[i] = 0;
        resultats[i] = mac9_essayer(F[i], &valeurs[i], mots, i == 1 || i == 3 ? &t : 0);
        t_entier(&t, i); t_ajout(&t, " : "); t_entier(&t, resultats[i]); t_ajout(&t, " "); t_ajout(&t, mots); t_ligne(&t, "");
        x *= 2.0; garde++;
        if (rendu == (i ? i : 0) + (i == 6)) justes++;                      /* le port remis après chaque faute (deux pour la dernière) */
    }
    if (garde == 0x1234 + 7 && x == 2.25 * 128 && !installe) justes += 100;
    t_ajout(&t, "dedans : "); t_entier(&t, r_dedans); t_ajout(&t, " "); t_ligne(&t, dedans);
    return justes;
}
