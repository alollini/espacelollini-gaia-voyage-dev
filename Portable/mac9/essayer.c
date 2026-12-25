/* Gaia r30 — un essai qui plante ne ferme plus le programme.
   mac9_essayer(f, arg) lance f ; si une exception du processeur survient pendant f (accès à une adresse absente ou
   interdite, instruction illégale…), au lieu que Mac OS ferme l'application, la main revient ici et les essais suivants
   se font. Moyen : l'Exception Manager (InterfaceLib, depuis System 7.1.2) appelle « attraper », qui change l'adresse de
   reprise : l'exécution repart dans « revenir », qui fait un longjmp vers mac9_essayer.
   Raison d'être : dans Classic, le moteur RAVE « RAVEOGL » d'Apple ferme l'application dès qu'on s'en sert (r29, deux
   machines, quatre essais sur quatre).
   Limites : ce que f avait ouvert n'est pas refermé (mémoire, contexte 3D) ; un blocage ou un plantage de tout Mac OS ne
   s'attrape pas : pour cela, « Gaia etat.txt » (main_sonde_mac9.c).
   Sous SSS, rien n'est installé : l'émulateur traite lui-même les accès fautifs, et ses essais n'en ont pas.
   Essayé sans Mac : Outils/essai_essayer.py (le code de Retro68 sur un PowerPC simulé, de vraies fautes). */
#include "commun_mac9.h"
#include <setjmp.h>

/* <MachineExceptions.h>, absent des en-têtes libres : seulement ce qui sert */
typedef struct { unsigned long haut, bas; } Mot64;
typedef struct { Mot64 ctr, lr, pc; unsigned long cr, xer, msr, mq, genre, dsisr, dar, reserve; } EtatMachine;
typedef struct { unsigned long zone, adresse; long erreur; unsigned long reference; } AccesFautif;
typedef struct { unsigned long genre; EtatMachine *m; Mot64 *r; void *fpu; AccesFautif *acces; void *vecteurs; } Exception9;
typedef long (*Attrapeur)(Exception9 *);                      /* une fonction PowerPC, pas un RoutineDescriptor */
static Attrapeur (*installer)(Attrapeur);                      /* InstallExceptionHandler, cherchée à l'exécution : absente, on s'en passe */

static jmp_buf retours[3];
static volatile int niveau = 0;        /* essais emboîtés en cours ; 0 : aucun, l'exception suit son cours normal */
static struct { unsigned long genre, pc, lr, adresse, r[32], code[8]; int dehors; } vu;

static void __attribute__((noinline)) revenir(int ou) { longjmp(retours[ou], 1); }

static long attraper(Exception9 *x) {
    unsigned long g = x->genre;
    const unsigned long *vecteur = (const unsigned long *)revenir;                 /* adresse du code, puis TOC */
    int i, ou = niveau - 1;
    if (ou < 0 || g < 1 || (g > 8 && g < 12) || g > 14) return 1;                 /* pas pour nous (trace, point d'arrêt…) */
    vu.genre = g; vu.pc = x->m->pc.bas; vu.lr = x->m->lr.bas;
    vu.adresse = g >= 3 && g <= 7 && x->acces ? x->acces->adresse : 0;
    for (i = 0; i < 32; i++) vu.r[i] = x->r[i].bas;
    /* le code autour du PC, pour retrouver la bibliothèque ; pas si c'est le PC lui-même qui est fautif */
    vu.dehors = (vu.pc & 3) != 0 || vu.pc < 0x4000 || (g >= 3 && g <= 7 && (vu.adresse & ~0xFFFUL) == (vu.pc & ~0xFFFUL));
    for (i = 0; i < 8; i++) vu.code[i] = vu.dehors ? 0 : ((const unsigned long *)vu.pc)[i - 5];
    /* la pile repart d'où setjmp l'a notée (premier mot, aligné à 8) : celle de l'essai peut être fautive */
    x->r[1].bas = *(const unsigned long *)(((unsigned long)retours[ou] + 7) & ~7UL) - 256;
    x->r[2].bas = vecteur[1];
    x->r[3].bas = (unsigned long)ou;
    x->m->pc.bas = vecteur[0];
    return 0;                                                                     /* noErr : reprendre avec ces registres */
}

static void t_hexa(Texte *t, unsigned long v) {
    char c[9];
    int i;
    for (i = 7; i >= 0; i--) { c[i] = "0123456789abcdef"[v & 15]; v >>= 4; }
    c[8] = 0;
    t_ajout(t, c);
}

int mac9_essayer(void (*f)(void *), void *arg, char *mots, Texte *t) {
    static const char *const NOM[15] = {"?", "instruction illegale", "trap", "acces refuse", "adresse absente", "zone exclue",
        "ecriture interdite", "page introuvable", "instruction privilegiee", "?", "?", "?", "entiers", "virgule flottante", "pile debordee"};
    static int cherche = 0;
    CGrafPtr port;
    GDHandle ecran;
    Attrapeur volatile avant = 0;                                                /* (volatile : écrits de part et d'autre de setjmp) */
    unsigned long volatile genre = 0;
    char e[8];
    int ici = niveau, i;
    mots[0] = 0;
    if (!cherche) {
        Str255 err;
        Ptr a = 0;
        SymClass classe;
        ConnectionID c = 0;
        cherche = 1;
        if (!mac9_sssi(e, 8) && GetSharedLibrary("\pInterfaceLib", 'pwpc', 1 /* kReferenceCFrag */, &c, &a, err) == noErr
            && FindSymbol(c, "\pInstallExceptionHandler", &a, &classe) == noErr) installer = (Attrapeur (*)(Attrapeur))a;
    }
    if (!installer || ici >= 3) { f(arg); return 0; }
    GetGWorld(&port, &ecran);
    if (!ici) avant = installer(attraper);
    if (setjmp(retours[ici]) == 0) {
        niveau = ici + 1;
        f(arg);
    } else genre = vu.genre;
    niveau = ici;
    if (!ici) installer(avant);
    if (genre) {
        Texte m;
        double zero = 0.0;
        __asm__ volatile ("mtfsf 0xff,%0" : : "f"(zero));                         /* FPSCR comme au départ */
        SetGWorld(port, ecran);
        t_init(&m, 160);
        t_ajout(&m, "exception "); t_entier(&m, (long)genre); t_ajout(&m, " ("); t_ajout(&m, NOM[genre]); t_ajout(&m, "), PC "); t_hexa(&m, vu.pc);
        if (genre >= 3 && genre <= 7) { t_ajout(&m, ", adresse "); t_hexa(&m, vu.adresse); }
        for (i = 0; i < 99 && i < m.n; i++) mots[i] = m.b[i];
        mots[i] = 0;
        pf_free(m.b);
        if (t) {
            t_ajout(t, "  "); t_ajout(t, mots); t_ajout(t, ", LR "); t_hexa(t, vu.lr); t_ligne(t, "");
            for (i = 0; i < 32; i++) { t_ajout(t, i % 8 ? " " : "  r"); if (!(i % 8)) { t_entier(t, i); t_ajout(t, i < 10 ? "  : " : " : "); } t_hexa(t, vu.r[i]); if (i % 8 == 7) t_ligne(t, ""); }
            t_ajout(t, "  code (le mot fautif entre crochets) :");
            if (vu.dehors) t_ajout(t, " illisible");
            else for (i = 0; i < 8; i++) { t_ajout(t, i == 5 ? " [" : " "); t_hexa(t, vu.code[i]); if (i == 5) t_ajout(t, "]"); }
            t_ligne(t, "");
        }
    }
    return (int)genre;
}
