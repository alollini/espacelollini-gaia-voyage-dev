/* GaiaVoyage — sonde 0.21, Mac OS 9 (PowerPC) : le banc demandé par le fil ShapeShiftShaver (13 déc. 2026).
   Lancé depuis la sonde (touche 2 : rapide, une minute environ ; touche 3 : complet, une dizaine de minutes), sans
   animation : rien d'autre ne tourne pendant les mesures.
   0.18 : les empreintes de calcul de la sonde (choix 1) sont aussi faites ici ; plus de constantes vectorielles
   rangées dans le code (Mac OS 9 le charge à 12 modulo 16 : lvx les lisait décalées) ; TextWidth et le texte de
   QuickDraw en Geneva 9 (avant : la police du système, propre à chaque disque) ; noms des essais de fichiers
   raccourcis ; tâches MP : codes d'erreur ; interruptions mesurées au moins 1 s ; résultats comparés seulement
   à un passage de la même version.
   0.19 (note du fil ShapeShiftShaver du 14 déc.) : tâche de 1 ms par InsTime puis par InsXTime (sans dérive :
   période et retard sur la grille) ; PrimeTime(0) après RmvTime ; tâches MP : si MPCreateQueue refuse, le code
   d'erreur et on passe ; en tête, la chaîne de Gestalt 'SSSi' si un émulateur la donne.
   0.20 (demande 2 du fil ShapeShiftShaver, 15 déc.) : extrêmes du FPU : une empreinte par opération (fadd, fmul,
   fdiv, fmadd, fctiw, fctiwz, frsp, fres, frsqrte) et par état des exceptions, en plus de celle d'ensemble.
   0.21 (demande 4 du même fil, 16 déc.) : une ligne DETAIL par opération de exc1.frsp et exc1.fres ; banc graphique
   (choix 0, demande d'Alex) dans banc_graphique.inc.
   1. Journal qui survit aux plantages (« GaiaVoyage banc N.txt », à côté de l'application) : avant chaque essai,
      « en cours : nom », écrit et forcé sur le disque (PBFlushFileSync puis FlushVol) ; après, « fini : nom durée ».
      Un essai qui a planté la fois d'avant est sauté (« GaiaVoyage banc etat.txt »). Chien de garde (Time Manager,
      une fois par seconde) : un essai de plus de 30 s est noté, et les essais longs s'arrêtent d'eux-mêmes.
      Lignes « TEST nom valeur unite CRC=xxxxxxxx NS=ns » ; fréquence équivalente (chaîne d'additions dépendantes).
   2. Banc d'instructions (instructions.c) : ns par instruction, meilleur de 5, boucle vide retranchée ; empreinte
      sur 4 096 tours, la même sur le vrai G4 et l'émulateur si le calcul est juste. Puis des appels système.
   3. Banc de robustesse : code PowerPC et 68k qui se modifie, Mixed Mode imbriqué, travail sous interruption
      (Time Manager, VBL, tâche différée), fichiers asynchrones, mémoire, Thread Manager et tâches MP, extrêmes du
      FPU et du VSCR, QuickDraw, son, horloges, calculs façon Photoshop (../image_ps.c).
   4. Fin : tableau nom / valeur / CRC avec « = » ou « different » par rapport au passage précédent
      (« GaiaVoyage banc resultats.txt »), puis les essais sautés ou ratés, et pourquoi.
   Tout s'écrit dans le dossier de l'application (fichiers temporaires effacés), sauf l'essai de fichiers sur le
   volume « Unix » de SheepShaver, s'il existe. À la fin, même après un essai raté : FPSCR, VSCR, profondeur de
   l'écran et tâches installées rendus. Graine fixe. Journal en ASCII pur, retours CR. */
#include "commun_mac9.h"
#include "instructions.h"
#include "../image_ps.h"
#include <MixedMode.h>
#include <Sound.h>
#include <OSUtils.h>

/* ------------------------------------------------------------------ déclarations absentes des en-têtes libres */
extern pascal OSErr FlushCodeCacheRange(void *adresse, unsigned long n);
typedef struct DTache { QElemPtr qLink; short qType; short dtFlags; ProcPtr dtAddr; long dtParam; long dtReserved; } DTache;
extern pascal OSErr DTInstall(DTache *t);
typedef unsigned long ThreadID;
typedef void *(*EntreeFil)(void *param);
extern pascal OSErr NewThread(unsigned long style, EntreeFil entree, void *param, long pile, unsigned long options,
                              void **resultat, ThreadID *id);
extern pascal OSErr YieldToAnyThread(void);
extern pascal OSErr DisposeThread(ThreadID id, void *resultat, Boolean recycler);
typedef struct { unsigned long hi, lo; } Micro64;
extern pascal void Microseconds(Micro64 *t);
/* 0.18 : les empreintes de la sonde (choix 1), refaites dans le banc */
unsigned long sonde_empreinte(int k);                  /* ../sonde.c : 0 entiers, 1 doubles, 2 fonctions */
unsigned long emp_fres(void);                          /* main_sonde_mac9.c */
unsigned long av_empreinte_estimations(void), av_empreinte_entiers(void), av_empreinte_denormaux_nj(int nj);
unsigned long av_fma(long n), av_flou(long n);
int av_preparer(void);

#define INFO_TM 0x0000B802u       /* Time Manager, tâche différée : registres, A1 = la tâche */
#define INFO_VBL 0x00009802u      /* VBL : registres, A0 = la tâche */
#define INFO_IO 0x00009802u       /* fin d'entrée-sortie : registres, A0 = le bloc de paramètres */
#define INFO_SON 0x000003C0u      /* rappel du Sound Manager : Pascal, 2 paramètres de 4 octets */
#define INFO_MM 0x00000FF1u       /* C, 3 paramètres de 4 octets, résultat de 4 octets */
#define INFO_RIEN 0x00000031u     /* C, aucun paramètre, résultat de 4 octets */
#define INFO_TRAP 0x00003FF1u     /* C, 4 paramètres de 4 octets, résultat de 4 octets */

/* 0.17 : un journal par passage, numéroté (« GaiaVoyage banc 1.txt », « 2 »...) : rien à renommer entre deux
   passages. Le fichier d'état reste le même : laissé en place, il fait sauter au passage suivant l'essai qui a
   planté ou gelé (en 0.15, renommé avec les journaux, il ne servait plus). */
static char journal_nom[40] = "GaiaVoyage banc 1.txt";
static int journal_numero = 1;
static int journal_prefixe = 16;            /* 0.21 : longueur de « GaiaVoyage banc » (17 pour « GaiaVoyage graph ») */
static const char *resultats_nom = "GaiaVoyage banc resultats.txt";   /* 0.21 : « GaiaVoyage graph resultats.txt » pour
                                                                         le banc graphique (31 caractères au plus) */
static int graphique = 0;                   /* 0.21 : banc graphique (choix 0) */
static int silence = 0;                     /* 0.22 : pas de ligne d'état à l'écran (contexte DrawSprocket actif) */
#define ETAT "GaiaVoyage banc etat.txt"

typedef unsigned long ul32;                 /* (noyau.h a déjà un ul32 : unsigned int) */
static int complet = 0;
static double tbHz = 25.0e6;          /* base de temps (mftb), étalonnée sur Microseconds */

/* ------------------------------------------------------------------ petits outils */
static long longueur(const char *s) { long n = 0; while (s[n]) n++; return n; }
static void copier(char *d, const char *s, int max) { int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0; }
static int egal(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void t_hex8(Texte *t, ul32 v) {
    char b[9]; int i;
    for (i = 7; i >= 0; i--) { b[i] = "0123456789abcdef"[v & 15]; v >>= 4; }
    b[8] = 0; t_ajout(t, b);
}
static ul32 crc_mot(ul32 c, ul32 v) { unsigned char b[4]; b[0] = (unsigned char)(v >> 24); b[1] = (unsigned char)(v >> 16);
                                   b[2] = (unsigned char)(v >> 8); b[3] = (unsigned char)v; return ps_crc(b, 4, c); }
static ul32 crc_d(ul32 c, double d) { union { double d; ul32 u[2]; } x; x.d = d; return crc_mot(crc_mot(c, x.u[0]), x.u[1]); }

/* 0.18 : vecteurs faits dans un tampon aligné à l'exécution, jamais de constante vectorielle rangée dans le code
   (Mac OS 9 charge le code à une adresse multiple de 4 seulement : lvx, qui ignore les 4 bits de poids faible,
   lisait ces constantes décalées de 12 octets, sur le vrai G4 comme dans l'émulateur) */
typedef __vector unsigned int vu32b;
static unsigned char brouillon_v[64];
static volatile unsigned char *case16(void) { return (volatile unsigned char *)(((ul32)brouillon_v + 15) & ~15u); }
static __vector float __attribute__((noinline)) vf4(float a, float b, float c, float d) {
    volatile float *p = (volatile float *)case16();
    p[0] = a; p[1] = b; p[2] = c; p[3] = d;
    return *(volatile __vector float *)p;
}
static vu32b __attribute__((noinline)) vu4(ul32 a, ul32 b, ul32 c, ul32 d) {
    volatile ul32 *p = (volatile ul32 *)case16();
    p[0] = a; p[1] = b; p[2] = c; p[3] = d;
    return *(volatile vu32b *)p;
}
static volatile ul32 * __attribute__((noinline)) ranger(vu32b v) {   /* ses 4 mots se lisent ensuite un à un */
    volatile vu32b *p = (volatile vu32b *)case16();
    *p = v;
    return (volatile ul32 *)p;
}
/* alignement à l'exécution (adresse modulo 16) du code, des données et de la pile : GCC suppose 16 partout */
static char repere_donnees[16] __attribute__((aligned(16))) = { 1 };
static char repere_bss[16] __attribute__((aligned(16)));
static void __attribute__((noinline, aligned(16))) repere_code(void) { __asm__ volatile (""); }
static void t_alignements(Texte *t) {
    ul32 code = *(ul32 *)(void *)repere_code, pile, don, bss;   /* (un pointeur de fonction désigne son vecteur) */
    __asm__ volatile ("mr %0,1" : "=r"(pile));
    /* adresses passées par l'assembleur : sinon GCC, qui croit à l'alignement déclaré, écrit 0 sans regarder */
    __asm__ volatile ("mr %0,%1" : "=r"(don) : "r"(repere_donnees));
    __asm__ volatile ("mr %0,%1" : "=r"(bss) : "r"(repere_bss));
    t_ajout(t, "alignement a l'execution (adresse modulo 16) : code "); t_entier(t, (long)(code & 15));
    t_ajout(t, ", donnees "); t_entier(t, (long)(don & 15));
    t_ajout(t, ", donnees a zero "); t_entier(t, (long)(bss & 15));
    t_ajout(t, ", pile "); t_entier(t, (long)(pile & 15)); t_ligne(t, "");
}

static unsigned long long tb(void) {
    ul32 hi, lo, hi2;
    do {
        __asm__ volatile ("mftbu %0" : "=r"(hi));
        __asm__ volatile ("mftb %0" : "=r"(lo));
        __asm__ volatile ("mftbu %0" : "=r"(hi2));
    } while (hi != hi2);
    return ((unsigned long long)hi << 32) | lo;
}
static double us_micro(void) { Micro64 m; Microseconds(&m); return (double)m.hi * 4294967296.0 + (double)m.lo; }
static double sec(void) { return (double)tb() / tbHz; }
static void etalonner(void) {                     /* fréquence de la base de temps : 2 × 0,25 s de Microseconds */
    int k;
    double meilleur = 0;
    for (k = 0; k < 2; k++) {
        double u0 = us_micro(), u1;
        unsigned long long t0 = tb(), t1;
        do { u1 = us_micro(); } while (u1 - u0 < 250000.0);
        t1 = tb();
        meilleur = (double)(t1 - t0) / ((u1 - u0) * 1.0e-6);
    }
    if (meilleur > 1.0e5) tbHz = meilleur;
}

/* ------------------------------------------------------------------ journal (survit aux plantages) */
static short jref = 0;
static void forcer(short ref) {
    ParamBlockRec pb;
    pb.ioParam.ioCompletion = 0; pb.ioParam.ioRefNum = ref;
    PBFlushFileSync(&pb);
    FlushVol(0, volSortie);
}
static int spec(const char *nom, FSSpec *s) { Str255 p; pascal_mac(nom, p); return FSMakeFSSpec(volSortie, dirSortie, p, s); }
static void j_ouvrir(void) {
    FSSpec s;
    int k;
    if (mac9_journal[0]) {                        /* r23 : le journal du lancement, à la suite de ce qui y est déjà */
        copier(journal_nom, mac9_journal, 40);
        journal_numero = 1;
        if (spec(journal_nom, &s) == fnfErr) FSpCreate(&s, 'ttxt', 'TEXT', -1);
        if (FSpOpenDF(&s, fsRdWrPerm, &jref) != noErr) jref = 0;
        return;
    }
    for (k = 1; k < 1000; k++) {                  /* le premier numéro libre */
        char *q = journal_nom + journal_prefixe;     /* après « GaiaVoyage banc » */
        if (k >= 100) *q++ = (char)('0' + k / 100);
        if (k >= 10) *q++ = (char)('0' + (k / 10) % 10);
        *q++ = (char)('0' + k % 10);
        q[0] = '.'; q[1] = 't'; q[2] = 'x'; q[3] = 't'; q[4] = 0;
        if (spec(journal_nom, &s) == fnfErr) break;
    }
    journal_numero = k;
    if (spec(journal_nom, &s) == fnfErr) FSpCreate(&s, 'ttxt', 'TEXT', -1);
    if (FSpOpenDF(&s, fsRdWrPerm, &jref) != noErr) { jref = 0; return; }
    SetEOF(jref, 0);
}
static void j_ligne(const char *texte) {          /* une ligne, écrite et forcée sur le disque */
    char b[1600];                                  /* 0.17 : en ASCII pur (en 0.15 : l'UTF-8 passait tel quel) */
    long n = 0;
    while (texte[n] && n < 510) n++;
    n = pf_ascii(texte, n, b);
    b[n++] = '\r';
    if (!jref) return;
    SetFPos(jref, fsFromLEOF, 0);
    FSWrite(jref, &n, b);
    forcer(jref);
}
static void j_texte(Texte *t) {                   /* plusieurs lignes */
    long i = 0, d = 0;
    char l[512];
    for (i = 0; i <= t->n; i++)
        if (i == t->n || t->b[i] == '\n') {
            long k = i - d;
            if (k > 510) k = 510;
            if (k > 0 || i < t->n) { long j; for (j = 0; j < k; j++) l[j] = t->b[d + j]; l[k] = 0; j_ligne(l); }
            d = i + 1;
        }
    t->n = 0;
}

/* état pour la fois suivante : essai en cours, essais à sauter */
static char sauter[40][48];
static int nsauter = 0;
static void etat_ecrire(const char *en_cours, int fin) {
    Texte t;
    int i;
    if (fin && !nsauter) { mac9_effacer(ETAT); return; }       /* r27 : fin normale, rien à sauter : plus de fichier */
    t_init(&t, 4096);
    t_ligne(&t, "Gaia banc " GV_VERSION " - etat (ne pas modifier)");
    for (i = 0; i < nsauter; i++) { t_ajout(&t, "sauter : "); t_ligne(&t, sauter[i]); }
    if (fin) t_ligne(&t, "fin : normale");
    else { t_ajout(&t, "en cours : "); t_ligne(&t, en_cours); }
    pf_ecrire(ETAT, t.b, t.n);
    pf_free(t.b);
}
static void etat_lire(void) {
    unsigned char *b = 0;
    long n = pf_lire(ETAT, &b), i = 0;
    int fin = 0;
    char en_cours[48] = "";
    if (n <= 0) return;
    while (i < n) {
        long d = i, k;
        char l[128];
        while (i < n && b[i] != '\r' && b[i] != '\n') i++;
        k = i - d; if (k > 127) k = 127;
        { long j; for (j = 0; j < k; j++) l[j] = (char)b[d + j]; l[k] = 0; }
        while (i < n && (b[i] == '\r' || b[i] == '\n')) i++;
        if (k > 9 && l[0] == 's' && l[1] == 'a' && l[6] == ' ' && nsauter < 40) copier(sauter[nsauter++], l + 9, 48);
        else if (k > 11 && l[0] == 'e' && l[1] == 'n' && l[2] == ' ') copier(en_cours, l + 11, 48);
        else if (k >= 3 && l[0] == 'f' && l[1] == 'i' && l[2] == 'n') fin = 1;
    }
    pf_free(b);
    if (!fin && en_cours[0] && nsauter < 40) copier(sauter[nsauter++], en_cours, 48);   /* il a planté */
}
static int a_sauter(const char *nom) { int i; for (i = 0; i < nsauter; i++) if (egal(sauter[i], nom)) return 1; return 0; }

/* ------------------------------------------------------------------ résultats */
typedef struct { char nom[56]; char unite[14]; double valeur, ns; ul32 crc; } Res;
static Res res[420];
static int nres = 0;
typedef struct { char nom[56]; char raison[160]; } Rate;
static Rate rates[120];
static int nrates = 0;
static void rate(const char *nom, const char *raison) {
    if (nrates < 120) { copier(rates[nrates].nom, nom, 56); copier(rates[nrates].raison, raison, 160); nrates++; }
}
/* r37 : ce que cette machine n'a pas n'est pas un essai raté : dit, mais pas compté */
static void sans_objet(const char *nom, const char *raison) {
    Texte t;
    t_init(&t, 260); t_ajout(&t, "  SANS OBJET ICI "); t_ajout(&t, nom); t_ajout(&t, " : "); t_ajout(&t, raison);
    j_ligne(t.b);
    pf_free(t.b);
}
static double dernier_mhz = 0.0;       /* r27 : pour le verdict du résumé */
static void resultat(const char *nom, double valeur, const char *unite, ul32 crc, double ns) {
    Texte t;
    if (egal(nom, "cpu.frequence_equivalente")) dernier_mhz = valeur;
    t_init(&t, 256);
    t_ajout(&t, "TEST "); t_ajout(&t, nom); t_ajout(&t, " ");
    t_reel(&t, valeur, valeur < 10 ? 4 : (valeur < 1000 ? 2 : 1)); t_ajout(&t, " "); t_ajout(&t, unite);
    t_ajout(&t, " CRC="); t_hex8(&t, crc); t_ajout(&t, " NS="); t_reel(&t, ns, ns < 10 ? 3 : 1);
    j_ligne(t.b);
    pf_free(t.b);
    if (nres < 420) {
        copier(res[nres].nom, nom, 56); copier(res[nres].unite, unite, 14);
        res[nres].valeur = valeur; res[nres].crc = crc; res[nres].ns = ns; nres++;
    }
}

/* chien de garde : une fois par seconde (Time Manager), compte les secondes de l'essai en cours */
typedef struct { TMTask tm; volatile long secondes; } Garde;
static Garde garde;
static int garde_pose = 0;
static volatile int abandon = 0;
static long limite = 30;
static void tache_garde(TMTask *t) {
    Garde *g = (Garde *)t;
    g->secondes++;
    if (g->secondes > limite) abandon = 1;
    PrimeTime((QElemPtr)t, 1000);
}
static void garde_poser(void) {
    garde.tm.tmAddr = NewRoutineDescriptor((ProcPtr)tache_garde, INFO_TM, kPowerPCISA);
    garde.tm.tmCount = 0; garde.tm.tmWakeUp = 0; garde.tm.tmReserved = 0;
    garde.secondes = 0;
    InsTime((QElemPtr)&garde.tm);
    PrimeTime((QElemPtr)&garde.tm, 1000);
    garde_pose = 1;
}
static void garde_oter(void) { if (garde_pose) { RmvTime((QElemPtr)&garde.tm); garde_pose = 0; } }

/* annonce d'un essai : journal, état, écran ; 0 s'il faut le sauter */
static double t_debut = 0;
static int numero = 0, total = 0;
static char essai_nom[56];                        /* r30 : le dernier commencé, pour dire lequel a planté */
static int commencer(const char *nom) {
    Texte t;
    if (a_sauter(nom)) { rate(nom, "saute : a plante ou gele au passage precedent"); return 0; }
    copier(essai_nom, nom, 56);
    t_init(&t, 200);
    t_ajout(&t, "en cours : "); t_ajout(&t, nom);
    j_ligne(t.b);
    etat_ecrire(nom, 0);
    t.n = 0;
    t_ajout(&t, "Banc "); t_ajout(&t, graphique ? "graphique" : (complet ? "complet" : "rapide")); t_ajout(&t, " : ");
    t_entier(&t, ++numero); t_ajout(&t, " / "); t_entier(&t, total); t_ajout(&t, "  "); t_ajout(&t, nom);
    t_ajout(&t, "  (Echap : arreter)");
    if (!silence) pf_message(t.b);
    pf_free(t.b);
    garde.secondes = 0; abandon = 0;
    t_debut = sec();
    return 1;
}
static void finir(const char *nom) {
    Texte t;
    double d = sec() - t_debut;
    t_init(&t, 200);
    t_ajout(&t, "fini : "); t_ajout(&t, nom); t_ajout(&t, " "); t_reel(&t, d, 3); t_ajout(&t, " s");
    if (d > 30.0) t_ajout(&t, "  (CHIEN DE GARDE : plus de 30 s)");
    if (abandon) t_ajout(&t, "  (arrete par le chien de garde)");
    j_ligne(t.b);
    pf_free(t.b);
}

/* ------------------------------------------------------------------ 1b. empreintes de calcul (0.18) */
#define EMP(nom, expr) if (!pf_interrompu() && commencer(nom)) { ul32 c_ = (ul32)(expr); resultat(nom, 1, "fait", c_, 0); finir(nom); }
static void r_empreintes(void) {
    j_ligne("--- empreintes de calcul (les memes que la sonde, choix 1 : identiques partout, sauf les estimations)");
    EMP("emp.entiers", sonde_empreinte(0))
    EMP("emp.doubles", sonde_empreinte(1))
    EMP("emp.fonctions", sonde_empreinte(2))
    if (typeProcesseur != 0x101) EMP("emp.ppc_fres_frsqrte_estimations", emp_fres())
    if (instr_altivec) {
        EMP("emp.av_estimations", av_empreinte_estimations())
        EMP("emp.av_entiers", av_empreinte_entiers())
        EMP("emp.av_denormaux_nj1", av_empreinte_denormaux_nj(1))
        EMP("emp.av_denormaux_nj0", av_empreinte_denormaux_nj(0))
        EMP("emp.av_fma_1_tour", av_fma(1))
        if (av_preparer()) EMP("emp.av_flou_1_tour", av_flou(1))
    }
}

/* ------------------------------------------------------------------ 2. banc d'instructions */
static double chrono(unsigned long (*f)(long), long n) {
    unsigned long long a = tb();
    f(n);
    return (double)(tb() - a) / tbHz;
}
/* r31 : en 512 tranches, arrêtées après une demi-seconde, et rapportées à n tours. Sous PP p4 et p5, lswi va vite, puis une
   interruption fait oublier la page au traducteur et tout le reste va 1000 fois moins vite : 3 minutes au lieu de 0,3 s. */
static double chrono_borne(unsigned long (*f)(long), long n) {
    long tranche = n / 512 > 64 ? n / 512 : 64, fait = 0;
    double s = 0;
    while (fait < n && s < 0.5) { long k = n - fait < 2 * tranche ? n - fait : tranche; s += chrono(f, k); fait += k; }
    return s * (double)n / (double)fait;
}
static double mhz = 0;
static void essai_instr(const Instr *t) {
    double cible = complet ? 0.06 : 0.012, s, meilleur = 1e30, pire = 0, vide = 1e30, ns;
    long n = 1024;
    ul32 crc;
    int r;
    if (!commencer(t->nom)) return;
    instr_preparer(t); crc = t->f(4096); instr_finir();          /* empreinte : nombre de tours fixe */
    instr_preparer(t); s = chrono(t->f, n);
    while (s < cible / 8 && n < 4000000) { n *= 4; instr_preparer(t); s = chrono(t->f, n); }
    n = (long)((double)n * cible / (s > 1e-7 ? s : 1e-7));
    if (n < 256) n = 256;
    if (n > 20000000) n = 20000000;
    for (r = 0; r < 5 && !abandon; r++) {
        instr_preparer(t); s = chrono_borne(t->f, n); if (s < meilleur) meilleur = s; if (s > pire) pire = s;
        s = chrono_borne(instr_vide, n); if (s < vide) vide = s;
    }
    instr_finir();
    ns = (meilleur - vide) / ((double)n * t->k) * 1.0e9;
    if (ns < 0.001) ns = 0.001;
    resultat(t->nom, 1000.0 / ns, egal(t->unite, "seq") ? "Mseq/s" : "Minstr/s", crc, ns);
    if (pire > 20.0 * meilleur || pire > 20.0 * cible) {
        Texte l;
        t_init(&l, 160);
        t_ajout(&l, "  RALENTI en route : "); t_reel(&l, meilleur / cible, 1); t_ajout(&l, " a "); t_reel(&l, pire / cible, 1);
        t_ajout(&l, " fois la duree prevue par l'etalonnage"); j_ligne(l.b);
        pf_free(l.b);
    }
    /* fréquence : une addition dépendante par cycle sur un G4. 0.17 : temps de la boucle entière (8 additions et
       un bdnz, que le G4 replie : il ne coûte rien), sans retrancher la boucle vide (2 cycles par tour sur un
       7447A, quand le bdnz est seul) : la 0.15 annonçait 1 990 MHz pour un G4 à 1 499 MHz */
    if (egal(t->nom, "int.add")) mhz = (double)n * t->k / meilleur * 1.0e-6;
    finir(t->nom);
}

/* appels système : f(n) fait n appels ; même mesure (meilleur de 3), empreinte sur 64 appels */
static Handle h_vers = 0;
static MenuHandle menu = 0;
static unsigned char *bloc_a = 0, *bloc_b = 0;
static long dossier_cent = 0;
static short vol_cent = 0;
/* 0.17 : empreinte sur les 23 octets écrits seulement (en 0.15 : 64, dont 41 jamais écrits ni effacés : elle
   changeait d'un passage à l'autre, sur l'émulateur comme ailleurs) */
static ul32 s_bmd16(long n) { long i; for (i = 0; i < n; i++) BlockMoveData(bloc_a, bloc_b + (i & 7), 16); return ps_crc(bloc_b, 23, 0); }
static ul32 s_bmd1k(long n) { long i; for (i = 0; i < n; i++) BlockMoveData(bloc_a, bloc_b, 1024); return ps_crc(bloc_b, 1024, 0); }
static ul32 s_bmd64k(long n) { long i; for (i = 0; i < n; i++) BlockMoveData(bloc_a, bloc_b, 65536); return ps_crc(bloc_b, 65536, 0); }
static ul32 s_handle(long n) {
    long i; ul32 c = 0;
    for (i = 0; i < n; i++) { Handle h = NewHandle(64 + (i & 63)); if (h) { c += (ul32)GetHandleSize(h); DisposeHandle(h); } }
    return c;
}
static ul32 s_res(long n) {
    long i; ul32 c = 0;
    for (i = 0; i < n; i++) { Handle h = Get1Resource('vers', 1); if (h) { c += (ul32)GetHandleSize(h); ReleaseResource(h); } }
    return c;
}
static ul32 s_fnum(long n) { long i; short f = 0; ul32 c = 0; for (i = 0; i < n; i++) { GetFNum("\pGeneva", &f); c += (ul32)f; } return c; }
static ul32 s_textwidth(long n) {
    static const char s[] = "Gaia DR4 : 1 812 millions d'etoiles";
    long i; ul32 c = 0;
    for (i = 0; i < n; i++) c += (ul32)TextWidth((void *)s, 0, (short)(10 + (i & 15)));
    return c;
}
static ul32 s_catinfo(long n) {
    long i; ul32 c = 0;
    CInfoPBRec pb;
    Str255 nom;
    for (i = 0; i < n; i++) {
        pb.hFileInfo.ioCompletion = 0; pb.hFileInfo.ioNamePtr = nom; pb.hFileInfo.ioVRefNum = vol_cent;
        pb.hFileInfo.ioDirID = dossier_cent; pb.hFileInfo.ioFDirIndex = (short)(1 + (i % 100));
        if (PBGetCatInfoSync(&pb) == noErr) c += (ul32)pb.hFileInfo.ioFlLgLen + nom[0];
    }
    return c;
}
static ul32 s_menu(long n) {
    long i; ul32 c = 0;
    for (i = 0; i < n; i++) { InsertMenuItem(menu, "\pGaia", 0); c += (ul32)CountMItems(menu); DeleteMenuItem(menu, 1); }
    return c;
}
static ul32 s_tick(long n) { long i; ul32 c = 0; for (i = 0; i < n; i++) c ^= (ul32)TickCount(); return c != 0x7FFFFFFF; }
static ul32 s_micro(long n) { long i; Micro64 m; m.lo = 0; for (i = 0; i < n; i++) Microseconds(&m); return m.lo != 1; }

static void essai_sys(const char *nom, ul32 (*f)(long)) {
    double cible = complet ? 0.06 : 0.015, s, meilleur = 1e30;
    long n = 16;
    ul32 crc;
    int r;
    if (!commencer(nom)) return;
    crc = f(64);
    s = chrono((unsigned long (*)(long))f, n);
    while (s < cible / 8 && n < 2000000 && !abandon) { n *= 4; s = chrono((unsigned long (*)(long))f, n); }
    n = (long)((double)n * cible / (s > 1e-7 ? s : 1e-7));
    if (n < 4) n = 4;
    for (r = 0; r < 3 && !abandon; r++) { s = chrono((unsigned long (*)(long))f, n); if (s < meilleur) meilleur = s; }
    resultat(nom, (double)n / meilleur * 1.0e-3, "kappels/s", crc, meilleur / (double)n * 1.0e9);
    finir(nom);
}

/* dossier de 100 fichiers pour PBGetCatInfoSync (effacé ensuite). 0.17 : noms de 6 caractères « fic 00 » ; en
   0.15, la longueur annoncée était 7, avec un caractère nul en plus : Classic (HFS+, sur le G4) le retirait,
   l'émulateur (HFS) le gardait, d'où une empreinte différente (+ 64 sur 64 appels), sans rapport avec le processeur */
/* 0.17 : vide un dossier de ses fichiers, quels que soient leurs noms (énumération : le premier, tant qu'il y en a) */
static void vider_dossier(short vol, long dir) {
    CInfoPBRec c;
    HParamBlockRec h;
    Str255 nom;
    int garde = 0;
    while (garde++ < 400) {
        c.hFileInfo.ioCompletion = 0; c.hFileInfo.ioNamePtr = nom; c.hFileInfo.ioVRefNum = vol;
        c.hFileInfo.ioDirID = dir; c.hFileInfo.ioFDirIndex = 1;
        if (PBGetCatInfoSync(&c) != noErr) break;
        if (c.hFileInfo.ioFlAttrib & 0x10) break;                 /* un dossier : on n'y touche pas */
        h.fileParam.ioCompletion = 0; h.fileParam.ioNamePtr = nom; h.fileParam.ioVRefNum = vol;
        h.fileParam.ioDirID = dir; h.fileParam.ioFVersNum = 0;
        if (PBHDeleteSync(&h) != noErr) break;
    }
}
static int cent_creer(void) {
    HParamBlockRec pb;
    Str255 nom;
    int i;
    pascal_mac("banc tmp 100", nom);
    pb.fileParam.ioCompletion = 0; pb.fileParam.ioNamePtr = nom; pb.fileParam.ioVRefNum = volApp;
    pb.fileParam.ioDirID = dirApp;
    if (PBDirCreateSync(&pb) == noErr) { dossier_cent = pb.fileParam.ioDirID; vol_cent = volApp; }
    else {                                    /* 0.17 : laissé par la 0.15 (ses fichiers ne s'effaçaient pas) */
        CInfoPBRec c;
        c.dirInfo.ioCompletion = 0; c.dirInfo.ioNamePtr = nom; c.dirInfo.ioVRefNum = volApp;
        c.dirInfo.ioDrDirID = dirApp; c.dirInfo.ioFDirIndex = 0;
        if (PBGetCatInfoSync(&c) != noErr || !(c.dirInfo.ioFlAttrib & 0x10)) return 0;
        dossier_cent = c.dirInfo.ioDrDirID; vol_cent = volApp;
        vider_dossier(vol_cent, dossier_cent);
    }
    for (i = 0; i < 100; i++) {
        FSSpec s; unsigned char f[16]; short ref; long k = i + 1;
        f[0] = 6; f[1] = 'f'; f[2] = 'i'; f[3] = 'c'; f[4] = ' '; f[5] = (unsigned char)('0' + i / 10); f[6] = (unsigned char)('0' + i % 10);
        f[7] = 0;
        FSMakeFSSpec(vol_cent, dossier_cent, f, &s);
        if (FSpCreate(&s, 'GVsn', 'TEMP', -1) == noErr && FSpOpenDF(&s, fsRdWrPerm, &ref) == noErr) {
            FSWrite(ref, &k, (Ptr)bloc_a); FSClose(ref);
        }
    }
    return 1;
}
static void cent_effacer(void) {
    Str255 nom;
    if (!dossier_cent) return;
    vider_dossier(vol_cent, dossier_cent);
    pascal_mac("banc tmp 100", nom);
    { FSSpec s; if (FSMakeFSSpec(volApp, dirApp, nom, &s) == noErr) FSpDelete(&s); }
    dossier_cent = 0;
}

/* ------------------------------------------------------------------ 3a. code PowerPC qui se modifie */
typedef struct { void *code; ul32 toc; } TVecteur;
static ul32 toc_actuel(void) { ul32 r; __asm__ volatile ("mr %0,2" : "=r"(r)); return r; }
/* 0.17 : en 0.15, ce vecteur était une variable locale : l'optimiseur ne voit pas qu'un appel par pointeur de
   fonction le lit (c'est une convention de Mac OS, pas du C), il avait supprimé ses deux écritures, et l'appel
   sautait à une adresse au hasard (plantage au premier essai de robustesse, sur le vrai G4 comme dans
   l'émulateur). Maintenant : variable globale volatile, et une barrière qui la montre lue avant chaque appel. */
static volatile TVecteur tv_ppc;
#define APPEL_TV(f) ({ __asm__ volatile ("" : : "r"(&tv_ppc) : "memory"); (f)(); })
static void r_auto_ppc(void) {
    const char *nom = "rob.code_ppc_modifie";
    ul32 *b, *c, *p;
    long (*f)(void);
    long i, erreurs = 0, n = complet ? 20000 : 2000;
    ul32 crc = 0;
    double t0;
    if (!commencer(nom)) return;
    b = (ul32 *)NewPtr(12288 + 64);
    if (!b) { rate(nom, "memoire"); finir(nom); return; }
    /* 1. li r3,k ; blr : k changé à chaque appel, MakeDataExecutable à chaque fois */
    c = (ul32 *)(((ul32)b + 31) & ~31u);
    c[0] = 0x38600000u; c[1] = 0x4E800020u;
    tv_ppc.code = c; tv_ppc.toc = toc_actuel();
    f = (long (*)(void))(void *)&tv_ppc;
    t0 = sec();
    for (i = 0; i < n && !abandon; i++) {
        long k = (long)((i * 7919) & 0x7FFF);
        c[0] = 0x38600000u | (ul32)k;
        MakeDataExecutable(c, 8);
        if (APPEL_TV(f) != k) erreurs++;
        crc = crc_mot(crc, (ul32)k);
    }
    resultat("rob.code_ppc_modifie.li_blr", (double)n / (sec() - t0) * 1e-3, "kappels/s", crc ^ (ul32)erreurs,
             (sec() - t0) / (double)n * 1e9);
    if (erreurs) { Texte t; t_init(&t, 120); t_ajout(&t, "code PowerPC modifie : "); t_entier(&t, erreurs);
                   t_ajout(&t, " appels ont rendu l'ancienne valeur"); rate(nom, t.b); pf_free(t.b); }
    /* 2. boucle à cheval sur une frontière de page de 4 Ko : li r3,0 ; li r4,N ; mtctr r4 ;
       L: addi r3,r3,1 ×6 ; addi r3,r3,K ; bdnz L ; blr — K (après la frontière) modifié entre les appels */
    p = (ul32 *)((((ul32)b + 64 + 4095) & ~4095u) - 16);  /* 4 mots avant une frontière, dans le bloc */
    {
        int j, m = 0;
        long N = 1000, erreurs2 = 0;
        ul32 *L;
        p[m++] = 0x38600000u;                             /* li r3,0 */
        p[m++] = 0x38800000u | (ul32)N;                    /* li r4,N */
        p[m++] = 0x7C8903A6u;                             /* mtctr r4 */
        L = p + m;
        for (j = 0; j < 6; j++) p[m++] = 0x38630001u;     /* addi r3,r3,1 (la frontière tombe au milieu) */
        p[m++] = 0x38630000u;                             /* addi r3,r3,K */
        p[m] = 0x42000000u | ((ul32)((L - (p + m)) * 4) & 0xFFFCu); m++;   /* bdnz L */
        p[m++] = 0x4E800020u;                             /* blr */
        tv_ppc.code = p;
        for (i = 0; i < (complet ? 2000 : 200) && !abandon; i++) {
            long K = (long)(i % 50);
            p[9] = 0x38630000u | (ul32)K;
            MakeDataExecutable(p, (ul32)(m * 4));
            if (APPEL_TV(f) != N * (6 + K)) erreurs2++;
        }
        resultat("rob.code_ppc_modifie.frontiere_4K", (double)i, "appels", crc_mot(0x4B, (ul32)erreurs2), 0);
        if (erreurs2) rate("rob.code_ppc_modifie.frontiere_4K", "boucle a cheval sur 4 Ko : resultats faux apres modification");
    }
    DisposePtr((Ptr)b);
    finir(nom);
}

/* ------------------------------------------------------------------ 3b, 3c. 68k : code modifié, Mixed Mode imbriqué */
static UniversalProcPtr upp_ppc_mm = 0;
static long mm_ppc(long profondeur, void *ppc, void *m68) {
    if (profondeur <= 0) return 1;
    return 5 * CallUniversalProc((UniversalProcPtr)m68, INFO_MM, profondeur - 1, ppc, m68) + 2;
}
static long mm_ref68(long d);
static long mm_refppc(long d) { return d <= 0 ? 1 : 5 * mm_ref68(d - 1) + 2; }
static long mm_ref68(long d) { return d <= 0 ? 1 : 3 * mm_refppc(d - 1) + 1; }
static Ptr code68(short id, long *taille) {         /* copie d'une ressource 'GV68' dans un bloc à nous */
    Handle h = Get1Resource('GV68', id);
    Ptr p;
    if (!h) return 0;
    *taille = GetHandleSize(h);
    p = NewPtr(*taille + 16);
    if (!p) return 0;
    BlockMoveData(*h, p, *taille);
    FlushCodeCacheRange(p, (unsigned long)*taille);
    return p;
}
static void r_68k(void) {
    long t1, t2, t3, i, erreurs = 0, n;
    Ptr a1, a2, a3;
    double t0;
    if (commencer("rob.code_68k_modifie")) {
        a3 = code68(132, &t3);
        if (!a3) rate("rob.code_68k_modifie", "ressource 'GV68' 132 absente");
        else {
            UniversalProcPtr u = NewRoutineDescriptor((ProcPtr)a3, INFO_RIEN, kM68kISA);
            long k, j;
            ul32 crc = 0;
            for (j = 0; j < t3 - 6; j += 2)          /* la constante 0x13572468 dans le code */
                if ((unsigned char)a3[j] == 0x13 && (unsigned char)a3[j + 1] == 0x57 && (unsigned char)a3[j + 2] == 0x24
                    && (unsigned char)a3[j + 3] == 0x68) break;
            if (CallUniversalProc(u, INFO_RIEN) != 0x13572468) erreurs++;
            n = complet ? 20000 : 2000;
            t0 = sec();
            for (i = 0; i < n && !abandon && j < t3 - 6; i++) {
                k = (long)(0x01000000 + i * 4099);
                a3[j] = (char)(k >> 24); a3[j + 1] = (char)(k >> 16); a3[j + 2] = (char)(k >> 8); a3[j + 3] = (char)k;
                FlushCodeCacheRange(a3, (unsigned long)t3);
                if (CallUniversalProc(u, INFO_RIEN) != k) erreurs++;
                crc = crc_mot(crc, (ul32)k);
            }
            resultat("rob.code_68k_modifie", (double)n / (sec() - t0) * 1e-3, "kappels/s", crc ^ (ul32)erreurs,
                     (sec() - t0) / (double)n * 1e9);
            if (erreurs) rate("rob.code_68k_modifie", "l'emulateur 68k a garde l'ancien code apres FlushCodeCacheRange");
            DisposeRoutineDescriptor(u);
        }
        finir("rob.code_68k_modifie");
    }
    if (commencer("rob.mixed_mode_10_niveaux")) {
        a1 = code68(130, &t1);
        if (!a1) rate("rob.mixed_mode_10_niveaux", "ressource 'GV68' 130 absente");
        else {
            UniversalProcPtr u68 = NewRoutineDescriptor((ProcPtr)a1, INFO_MM, kM68kISA);
            long attendu = mm_ref68(10);
            ul32 crc = 0;
            erreurs = 0;
            upp_ppc_mm = NewRoutineDescriptor((ProcPtr)mm_ppc, INFO_MM, kPowerPCISA);
            n = complet ? 20000 : 2000;
            t0 = sec();
            for (i = 0; i < n && !abandon; i++) {
                long r;
                if (!(i & 127) && i && sec() - t0 > 5.0) { j_ligne("  arrete apres 5 s : l'empreinte ne se compare pas"); break; }
                r = CallUniversalProc(u68, INFO_MM, 10L, upp_ppc_mm, u68);
                if (r != attendu) erreurs++;
                crc = crc_mot(crc, (ul32)r);
            }
            n = i;                                              /* r31 : ceux qui sont faits */
            resultat("rob.mixed_mode_10_niveaux", (double)n * 10 / (sec() - t0) * 1e-3, "kpassages/s", crc ^ (ul32)erreurs,
                     (sec() - t0) / ((double)n * 10) * 1e9);
            if (erreurs) rate("rob.mixed_mode_10_niveaux", "resultat faux dans les appels imbriques 68k / PowerPC");
            DisposeRoutineDescriptor(u68);
            DisposeRoutineDescriptor(upp_ppc_mm);
        }
        finir("rob.mixed_mode_10_niveaux");
    }
    if (commencer("rob.traps_68k")) {
        a2 = code68(131, &t2);
        if (!a2 || !bloc_a || !bloc_b) rate("rob.traps_68k", "ressource 'GV68' 131 absente");
        else {
            UniversalProcPtr ut = NewRoutineDescriptor((ProcPtr)a2, INFO_TRAP, kM68kISA);
            Handle h = NewHandle(200);
            ul32 r68, rppc = 0;
            long m = complet ? 200000 : 20000;
            if (h) {
                unsigned char sa[64], sb[64];
                t0 = sec();                                     /* r31 : 2000 tours d'abord ; 200 000 seulement en moins de 10 s */
                CallUniversalProc(ut, INFO_TRAP, 2000L, bloc_a, bloc_b, h);
                if ((sec() - t0) * (double)m / 2000.0 > 10.0) { m = 2000; j_ligne("  2000 tours seulement (lent ici) : l'empreinte ne se compare pas"); }
                for (i = 0; i < 64; i++) { bloc_a[i] = (unsigned char)(i * 3); sa[i] = bloc_a[i]; }
                t0 = sec();
                r68 = (ul32)CallUniversalProc(ut, INFO_TRAP, m, bloc_a, bloc_b, h);
                t0 = sec() - t0;
                for (i = 0; i < m; i++) {                   /* le même calcul en PowerPC */
                    BlockMoveData(sa, sb, 64);
                    rppc = rppc * 31 + sb[i & 63] + (ul32)(200 & 0xFF) + 7;
                    sa[i & 63] = (unsigned char)(sa[i & 63] + 1);
                }
                resultat("rob.traps_68k", (double)m / t0 * 1e-3, "ktours/s", r68, t0 / (double)m * 1e9);
                if (r68 != rppc) rate("rob.traps_68k", "les traps appeles du 68k donnent un autre resultat que le PowerPC");
                DisposeHandle(h);
            }
            DisposeRoutineDescriptor(ut);
        }
        finir("rob.traps_68k");
    }
}

/* ------------------------------------------------------------------ 3d. travail sous interruption */
typedef struct { TMTask tm; volatile long n, faux; } TacheTM;
typedef struct { VBLTask v; volatile long n, faux; } TacheVBL;
static TacheTM ttm;
static TacheVBL tvbl;
static DTache tdt;
static volatile long n_dt = 0, faux_dt = 0, dt_en_file = 0;
static volatile int actif = 0;
static ul32 attendu_tache = 0;
static UniversalProcPtr upp_dt = 0;
static double av_sauve[16] __attribute__((aligned(16)));
static ul32 av_sortie[4] __attribute__((aligned(16)));
static ul32 travail_tache(void) {                   /* entier, FPU, AltiVec : toujours le même résultat */
    ul32 x = 12345, i;
    double a = 1.25, b = 0.999;
    for (i = 0; i < 64; i++) x = x * 1664525u + 1013904223u;
    for (i = 0; i < 24; i++) a = a * b + 0.001;
    x ^= (ul32)(a * 1.0e6);
    if (instr_altivec) {                            /* vecteurs v0 à v2 sauvés et rendus à la main, VSCR aussi */
        __asm__ volatile (
            "li 9,0\n\tstvx 0,9,%[s]\n\tli 9,16\n\tstvx 1,9,%[s]\n\tli 9,32\n\tstvx 2,9,%[s]\n\t"
            "mfvscr 0\n\tli 9,48\n\tstvx 0,9,%[s]\n\t"
            "vspltisw 0,3\n\tvspltisw 1,5\n\tvadduwm 2,0,1\n\tvadduwm 2,2,2\n\tvmuloub 2,2,1\n\t"
            "stvx 2,0,%[o]\n\t"
            "li 9,48\n\tlvx 0,9,%[s]\n\tmtvscr 0\n\t"
            "li 9,0\n\tlvx 0,9,%[s]\n\tli 9,16\n\tlvx 1,9,%[s]\n\tli 9,32\n\tlvx 2,9,%[s]"
            : : [s] "b"(av_sauve), [o] "b"(av_sortie) : "r9", "memory");
        x ^= av_sortie[0] + av_sortie[3];
    }
    return x;
}
static void tache_dt(long param) {
    (void)param;
    n_dt++;
    if (travail_tache() != attendu_tache) faux_dt++;
    dt_en_file = 0;
}
static void tache_tm(TMTask *t) {
    TacheTM *m = (TacheTM *)t;
    ul32 fs = 0;
    union { double d; ul32 u[2]; } f;
    __asm__ volatile ("mffs %0" : "=f"(f.d));
    fs = f.u[1];
    m->n++;
    if (travail_tache() != attendu_tache) m->faux++;
    if (!dt_en_file && (m->n % 8) == 0) {           /* une tâche différée de temps en temps */
        dt_en_file = 1;
        tdt.qType = 7;                                  /* dtQType */ tdt.dtFlags = 0; tdt.dtAddr = upp_dt; tdt.dtParam = 0; tdt.dtReserved = 0;
        if (DTInstall(&tdt) != noErr) dt_en_file = 0;
    }
    f.u[0] = 0xFFF80000u; f.u[1] = fs;
    __asm__ volatile ("mtfsf 255,%0" : : "f"(f.d));  /* FPSCR rendu (les drapeaux de la tâche ne fuient pas) */
    if (actif) PrimeTime((QElemPtr)t, 1);
}
static void tache_vbl(VBLTask *v) {
    TacheVBL *b = (TacheVBL *)v;
    b->n++;
    if (travail_tache() != attendu_tache) b->faux++;
    if (actif) v->vblCount = 1;
}
/* calcul principal : 8 chaînes FPU (fmadd) et CR (champs 3 et 4), XER[CA], CTR posés au départ, dans un seul bloc
   d'assembleur (le compilateur ne peut rien y changer) et relus à la fin ; puis une chaîne AltiVec */
static ul32 calcul_principal(long n, long *mauvais) {
    double a0 = 1.0, a1 = 1.1, a2 = 1.2, a3 = 1.3, a4 = 1.4, a5 = 1.5, a6 = 1.6, a7 = 1.7;
    double k = 0.9999999, c = 1.0e-7;
    ul32 crc = 0;
    long i;
    *mauvais = 0;
    for (i = 0; i < n; i++) {
        ul32 cr, xer, ctr;
        long cpt;
        __asm__ volatile ("lis 0,0x1357\n\tori 0,0,0x2468\n\tmtcrf 0x18,0\n\t"       /* cr3 et cr4 */
                          "li 0,-1\n\taddic 0,0,1\n\t"                           /* XER[CA] = 1 */
                          "lis 0,0x0BAD\n\tori 0,0,0xF00D\n\tmtctr 0\n\t"
                          "li %[cpt],200\n"
                          "1:\n\t"
                          "fmadd %[a0],%[a0],%[k],%[c]\n\tfmadd %[a1],%[a1],%[k],%[c]\n\t"
                          "fmadd %[a2],%[a2],%[k],%[c]\n\tfmadd %[a3],%[a3],%[k],%[c]\n\t"
                          "fmadd %[a4],%[a4],%[k],%[c]\n\tfmadd %[a5],%[a5],%[k],%[c]\n\t"
                          "fmadd %[a6],%[a6],%[k],%[c]\n\tfmadd %[a7],%[a7],%[k],%[c]\n\t"
                          "addi %[cpt],%[cpt],-1\n\tcmpwi %[cpt],0\n\tbne 1b\n\t"
                          "mfcr %[cr]\n\tmfxer %[xer]\n\tmfctr %[ctr]"
                          : [a0] "+f"(a0), [a1] "+f"(a1), [a2] "+f"(a2), [a3] "+f"(a3), [a4] "+f"(a4), [a5] "+f"(a5),
                            [a6] "+f"(a6), [a7] "+f"(a7), [cr] "=r"(cr), [xer] "=r"(xer), [ctr] "=r"(ctr), [cpt] "=&b"(cpt)
                          : [k] "f"(k), [c] "f"(c)
                          : "r0", "cr0", "cr3", "cr4", "xer", "ctr");
        if ((cr & 0x000FF000u) != (0x13572468u & 0x000FF000u) || !(xer & 0x20000000u) || ctr != 0x0BADF00Du) (*mauvais)++;
    }
    crc = crc_d(crc_d(crc_d(crc_d(crc, a0), a1), a2), a3);
    crc = crc_d(crc_d(crc_d(crc_d(crc, a4), a5), a6), a7);
    if (instr_altivec) {                              /* 0.18 : vecteurs faits à l'exécution (voir vf4) */
        volatile ul32 *x;
        __vector float v = vf4(1.0f, 1.5f, 2.0f, 2.5f), w = vf4(0.99999f, 0.99998f, 0.99997f, 0.99996f);
        __vector float z = vf4(1e-6f, 2e-6f, 3e-6f, 4e-6f);
        for (i = 0; i < n * 50; i++) v = __builtin_altivec_vmaddfp(v, w, z);
        x = ranger((vu32b)v);
        for (i = 0; i < 4; i++) crc = crc_mot(crc, x[i]);
    }
    return crc;
}
static void r_interruptions(void) {
    const char *nom = "rob.interruptions";
    long n = complet ? 60000 : 8000, mauvais0 = 0, mauvais = 0, m1, tours = 0, fautes = 0;
    ul32 ref, avec = 0, r1;
    double t0, duree, cible = complet ? 4.0 : 1.0;     /* 0.18 : au moins 1 s (0.17 : 50 ms, trop court) */
    UniversalProcPtr utm, uvbl;
    if (!commencer(nom)) return;
    attendu_tache = travail_tache();
    ref = calcul_principal(n, &mauvais0);             /* sans interruption de notre part */
    utm = NewRoutineDescriptor((ProcPtr)tache_tm, INFO_TM, kPowerPCISA);
    uvbl = NewRoutineDescriptor((ProcPtr)tache_vbl, INFO_VBL, kPowerPCISA);
    upp_dt = NewRoutineDescriptor((ProcPtr)tache_dt, INFO_TM, kPowerPCISA);
    ttm.tm.tmAddr = utm; ttm.tm.tmCount = 0; ttm.tm.tmWakeUp = 0; ttm.tm.tmReserved = 0; ttm.n = 0; ttm.faux = 0;
    tvbl.v.qType = vType; tvbl.v.vblAddr = uvbl; tvbl.v.vblCount = 1; tvbl.v.vblPhase = 0; tvbl.n = 0; tvbl.faux = 0;
    n_dt = 0; faux_dt = 0; dt_en_file = 0;
    actif = 1;
    InsTime((QElemPtr)&ttm.tm);
    PrimeTime((QElemPtr)&ttm.tm, 1);
    VInstall(&tvbl.v);
    t0 = sec();
    do {                                               /* le même calcul (n tours) refait jusqu'à la durée voulue */
        r1 = calcul_principal(n, &m1);
        if (tours == 0) avec = r1;
        if (r1 != ref) fautes++;
        mauvais += m1;
        tours++;
    } while (sec() - t0 < cible && !abandon);
    duree = sec() - t0;
    actif = 0;
    RmvTime((QElemPtr)&ttm.tm);
    VRemove(&tvbl.v);
    t0 = sec();
    while (dt_en_file && sec() - t0 < 1.0) {}          /* la dernière tâche différée a fini */
    resultat("rob.interruptions.calcul", (double)n * tours / duree * 1e-3, "ktours/s", avec,
             duree / ((double)n * tours) * 1e9);
    resultat("rob.interruptions.time_manager", (double)ttm.n / duree, "par_s", crc_mot((ul32)ttm.faux, attendu_tache), 0);
    resultat("rob.interruptions.vbl", (double)tvbl.n / duree, "par_s", crc_mot((ul32)tvbl.faux, attendu_tache), 0);
    resultat("rob.interruptions.differees", (double)n_dt / duree, "par_s", crc_mot((ul32)faux_dt, attendu_tache), 0);
    if (fautes) rate(nom, "le calcul principal change quand des taches l'interrompent (FPR ou VR perdus)");
    if (mauvais > mauvais0 * tours) rate(nom, "CR, XER ou CTR changes par une interruption");
    if (ttm.faux || tvbl.faux || faux_dt) rate(nom, "les taches sous interruption calculent faux");
    if (ttm.n == 0) rate(nom, "la tache Time Manager ne s'est jamais declenchee");
    if (tvbl.n == 0) rate(nom, "la tache VBL ne s'est jamais declenchee");
    DisposeRoutineDescriptor(utm); DisposeRoutineDescriptor(uvbl);
    if (!dt_en_file) DisposeRoutineDescriptor(upp_dt);
    finir(nom);
}

/* ------------------------------------------------------------------ 3e. fichiers : écriture, lecture asynchrone */
typedef struct { ParamBlockRec pb; volatile int fini; } LectureAsync;
static void fin_lecture(ParmBlkPtr pb) { ((LectureAsync *)pb)->fini = 1; }
static void essai_fichiers(short vol, long dir, const char *etiquette) {
    Texte nomT;
    FSSpec s, s2;
    Str255 n1, n2;
    short ref = 0;
    long taille = complet ? 10L * 1024 * 1024 : 2L * 1024 * 1024, morceau = 65536, i, k;
    unsigned char *b = (unsigned char *)NewPtr(morceau), *b2 = (unsigned char *)NewPtr(morceau);
    ul32 crc_e = 0, crc_l = 0;
    double t0, te, tl, calcul = 0;
    LectureAsync la;
    UniversalProcPtr ufin;
    OSErr e;
    t_init(&nomT, 80);
    t_ajout(&nomT, "rob.fichiers."); t_ajout(&nomT, etiquette);
    if (!commencer(nomT.b)) { pf_free(nomT.b); return; }
    if (!b || !b2) { rate(nomT.b, "memoire"); goto sortie; }
    pascal_mac("banc tmp fichier", n1); pascal_mac("banc tmp fichier 2", n2);
    FSMakeFSSpec(vol, dir, n1, &s); FSpDelete(&s);
    FSMakeFSSpec(vol, dir, n2, &s2); FSpDelete(&s2);
    FSMakeFSSpec(vol, dir, n1, &s); FSMakeFSSpec(vol, dir, n2, &s2);
    if (FSpCreate(&s, 'GVsn', 'TEMP', -1) != noErr || FSpOpenDF(&s, fsRdWrPerm, &ref) != noErr) {
        rate(nomT.b, "impossible de creer le fichier"); goto sortie;
    }
    t0 = sec();
    for (k = 0; k < taille; k += morceau) {           /* écriture par morceaux de 64 Ko */
        long m = morceau;
        for (i = 0; i < morceau; i++) b[i] = (unsigned char)((k + i) * 2654435761u >> 24);
        crc_e = ps_crc(b, morceau, crc_e);
        if (FSWrite(ref, &m, (Ptr)b) != noErr) break;
    }
    forcer(ref);
    te = sec() - t0;
    /* lecture asynchrone, morceau par morceau ; pendant ce temps, du calcul */
    ufin = NewRoutineDescriptor((ProcPtr)fin_lecture, INFO_IO, kPowerPCISA);
    t0 = sec();
    for (k = 0; k < taille; k += morceau) {
        double c0;
        volatile double x = 1.0;
        la.fini = 0;
        la.pb.ioParam.ioCompletion = ufin; la.pb.ioParam.ioRefNum = ref; la.pb.ioParam.ioBuffer = (Ptr)b2;
        la.pb.ioParam.ioReqCount = morceau; la.pb.ioParam.ioPosMode = fsFromStart; la.pb.ioParam.ioPosOffset = k;
        e = PBReadAsync(&la.pb);
        c0 = sec();
        while (!la.fini && sec() - c0 < 10.0) x = x * 1.0000001 + 0.5;     /* calcul pendant la lecture */
        calcul += sec() - c0;
        if (e != noErr || la.pb.ioParam.ioResult != noErr) break;
        crc_l = ps_crc(b2, la.pb.ioParam.ioActCount, crc_l);
    }
    tl = sec() - t0;
    DisposeRoutineDescriptor(ufin);
    { Texte t; t_init(&t, 80); t_ajout(&t, nomT.b); t_ajout(&t, ".ecriture");      /* 0.18 : nom avec le volume */
      resultat(t.b, (double)taille / te / 1048576.0, "Mo/s", crc_e, te / ((double)taille / morceau) * 1e9); pf_free(t.b); }
    { Texte t; t_init(&t, 80); t_ajout(&t, nomT.b); t_ajout(&t, ".lecture_async");
      resultat(t.b, (double)taille / tl / 1048576.0, "Mo/s", crc_l, calcul / tl * 100.0); pf_free(t.b); }
    if (crc_l != crc_e) rate(nomT.b, "le fichier relu (lecture asynchrone) differe de ce qui a ete ecrit");
    /* SetEOF (raccourcir, rallonger), échange de fichiers, branche de ressources */
    {
        long fin;
        ul32 crc = 0;
        SetEOF(ref, taille / 2); GetEOF(ref, &fin); crc = crc_mot(crc, (ul32)fin);
        SetEOF(ref, taille / 2 + 1000); GetEOF(ref, &fin); crc = crc_mot(crc, (ul32)fin);
        FSClose(ref); ref = 0;
        if (FSpCreate(&s2, 'GVsn', 'TEMP', -1) == noErr) {
            short r2;
            if (FSpOpenDF(&s2, fsRdWrPerm, &r2) == noErr) { long m = 16; FSWrite(r2, &m, (Ptr)"GaiaVoyage 0.15!");   /* (texte gardé : l'empreinte en dépend) */ FSClose(r2); }
            e = FSpExchangeFiles(&s, &s2);
            crc = crc_mot(crc, (ul32)e);
            if (FSpOpenDF(&s, fsRdPerm, &r2) == noErr) { GetEOF(r2, &fin); crc = crc_mot(crc, (ul32)fin); FSClose(r2); }
            if (e == noErr && fin != 16) rate(nomT.b, "FSpExchangeFiles n'a pas echange les contenus");
        }
        FSpCreateResFile(&s, 'GVsn', 'TEMP', -1);
        {
            short rr = FSpOpenResFile(&s, fsRdWrPerm);
            if (rr != -1) {
                Handle h = NewHandle(1000);
                if (h) {
                    for (i = 0; i < 1000; i++) (*h)[i] = (char)(i * 7);
                    AddResource(h, 'GVts', 128, "\pessai");
                    WriteResource(h);
                    UpdateResFile(rr);
                }
                CloseResFile(rr);
                rr = FSpOpenResFile(&s, fsRdPerm);
                if (rr != -1) {
                    Handle h2 = Get1Resource('GVts', 128);
                    if (h2) { HLock(h2); crc = ps_crc((unsigned char *)*h2, GetHandleSize(h2), crc); HUnlock(h2); }
                    else rate(nomT.b, "ressource ecrite introuvable a la relecture");
                    CloseResFile(rr);
                }
            } else rate(nomT.b, "branche de ressources impossible a ouvrir");
        }
        { Texte t; t_init(&t, 80); t_ajout(&t, nomT.b); t_ajout(&t, ".seteof_ressources");
          resultat(t.b, 1, "fait", crc, 0); pf_free(t.b); }
    }
sortie:
    if (ref) FSClose(ref);
    FSpDelete(&s); FSpDelete(&s2);
    if (b) DisposePtr((Ptr)b);
    if (b2) DisposePtr((Ptr)b2);
    finir(nomT.b);
    pf_free(nomT.b);
}
static void r_fichiers(void) {
    HParamBlockRec pb;
    Str255 nomv;
    short i;
    essai_fichiers(volApp, dirApp, "app");                  /* 0.18 : noms courts (la 0.17 les coupait à 55) */
    for (i = 1; i < 40; i++) {                        /* le volume « Unix » de SheepShaver, s'il existe */
        pb.volumeParam.ioCompletion = 0; pb.volumeParam.ioNamePtr = nomv; pb.volumeParam.ioVRefNum = 0;
        pb.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&pb) != noErr) break;
        if (nomv[0] == 4 && nomv[1] == 'U' && nomv[2] == 'n' && nomv[3] == 'i' && nomv[4] == 'x') {
            essai_fichiers(pb.volumeParam.ioVRefNum, 2, "unix");
            return;
        }
    }
    j_ligne("(pas de volume Unix : essai de fichiers sur le volume partage de SheepShaver non fait)");
}

/* ------------------------------------------------------------------ 3f. mémoire */
static void r_memoire(void) {
    const char *nom = "rob.memoire";
    Handle petits[600], grands[8];
    int i, np = complet ? 600 : 300, ng = 0;
    ul32 crc = 0;
    long mauvais = 0, total = 0;
    double t0;
    if (!commencer(nom)) return;
    t0 = sec();
    for (i = 0; i < np; i++) {                        /* beaucoup de petits blocs, remplis d'un motif */
        long t = 16 + (i * 37) % 2000, j;
        petits[i] = NewHandle(t);
        if (petits[i]) for (j = 0; j < t; j++) (*petits[i])[j] = (char)(i + j);
    }
    for (i = 0; i < 8; i++) { grands[i] = NewHandle(1024L * 1024); if (grands[i]) { ng++; (**grands[i]) = (char)i; } }
    for (i = 0; i < np; i += 2) if (petits[i]) { DisposeHandle(petits[i]); petits[i] = 0; }   /* des trous */
    for (i = 1; i < np; i += 4) if (petits[i]) { HLock(petits[i]); }
    for (i = 3; i < np; i += 4) if (petits[i]) { MoveHHi(petits[i]); }
    CompactMem(0x7FFFFFFF);                           /* compaction pendant que des blocs bougent */
    for (i = 1; i < np; i += 4) if (petits[i]) HUnlock(petits[i]);
    for (i = 1; i < np; i += 2) if (petits[i]) {      /* contenu intact après les déplacements ? */
        long t = 16 + (i * 37) % 2000, j;
        if (GetHandleSize(petits[i]) != t) mauvais++;
        else for (j = 0; j < t; j++) if ((*petits[i])[j] != (char)(i + j)) { mauvais++; break; }
        crc = ps_crc((unsigned char *)*petits[i], t, crc);
    }
    {                                                 /* mémoire temporaire (TempNewHandle) */
        OSErr e;
        Handle tmp = TempNewHandle(4L * 1024 * 1024, &e);
        if (tmp) {
            long j;
            for (j = 0; j < 4L * 1024 * 1024; j += 4096) (*tmp)[j] = (char)(j >> 12);
            for (j = 0; j < 4L * 1024 * 1024; j += 4096) if ((*tmp)[j] != (char)(j >> 12)) mauvais++;
            DisposeHandle(tmp);
        } else j_ligne("(TempNewHandle de 4 Mo refuse : pas assez de memoire temporaire)");
    }
    {                                                 /* jusqu'à l'échec, puis tout rendre */
        Ptr pile[256];
        int np2 = 0;
        while (np2 < 256 && (pile[np2] = NewPtr(256L * 1024)) != 0) { (*pile[np2]) = 1; np2++; total += 256; }
        while (np2 > 0) DisposePtr(pile[--np2]);
    }
    for (i = 0; i < np; i++) if (petits[i]) DisposeHandle(petits[i]);
    for (i = 0; i < 8; i++) if (grands[i]) DisposeHandle(grands[i]);
    resultat("rob.memoire", (double)total / 1024.0, "Mo_libres_tas", crc ^ (ul32)mauvais, (sec() - t0) * 1e9 / np);
    if (mauvais) rate(nom, "contenu de blocs abime apres compaction ou deplacement");
    finir(nom);
}

/* ------------------------------------------------------------------ 3g. Thread Manager et tâches MP */
typedef struct { const unsigned char *p; long n; ul32 crc; volatile int fini; long tours; } Morceau;
static void *fil(void *param) {
    Morceau *m = (Morceau *)param;
    long i, pas = 4096;
    ul32 c = 0;
    for (i = 0; i < m->n; i += pas) { c = ps_crc(m->p + i, (m->n - i) < pas ? (m->n - i) : pas, c); YieldToAnyThread(); }
    m->crc = c;
    m->fini = 1;
    return 0;
}
typedef long (*MPCreeFile)(void **q);
typedef long (*MPCreeTache)(long (*e)(void *), void *p, unsigned long pile, void *q, void *a, void *b, unsigned long o, void **t);
typedef long (*MPAttendFile)(void *q, void **a, void **b, void **c, long delai);
typedef long (*MPDetruitFile)(void *q);
typedef unsigned long (*MPNombre)(void);
static long tache_mp(void *param) {
    Morceau *m = (Morceau *)param;
    long k;
    for (k = 0; k < m->tours || k == 0; k++) m->crc = ps_crc(m->p, m->n, 0);
    m->fini = 1;
    return 0;
}
static Ptr symbole(const char *bib, const char *nom) {
    static long connexions[4];
    Str255 b, n, err;                          /* (pascal_mac peut écrire 256 octets) */
    Ptr adresse = 0, principal;
    SymClass classe;
    long c = 0;
    pascal_mac(bib, b); pascal_mac(nom, n);
    if (GetSharedLibrary(b, 'pwpc', 1 /* kReferenceCFrag */, (ConnectionID *)&c, &principal, err) != noErr) return 0;
    if (FindSymbol((ConnectionID)c, n, &adresse, &classe) != noErr) return 0;
    (void)connexions;
    return adresse;
}
static void r_fils(void) {
    const char *nom = "rob.thread_manager";
    long taille = complet ? 4L * 1024 * 1024 : 1L * 1024 * 1024, i;
    unsigned char *d = (unsigned char *)NewPtr(taille);
    Morceau m[4];
    ul32 ref = 0, comb;
    double t0;
    if (!d) { if (commencer(nom)) { rate(nom, "memoire"); finir(nom); } return; }
    for (i = 0; i < taille; i++) d[i] = (unsigned char)(i * 131 ^ (i >> 7));
    for (i = 0; i < 4; i++) ref = crc_mot(ref, ps_crc(d + i * (taille / 4), taille / 4, 0));
    if (commencer(nom)) {
        ThreadID id[4];
        int ok = 1, fini;
        t0 = sec();
        for (i = 0; i < 4; i++) {
            m[i].p = d + i * (taille / 4); m[i].n = taille / 4; m[i].crc = 0; m[i].fini = 0;
            if (NewThread(1 /* kCooperativeThread */, fil, &m[i], 0, 0 /* lancé tout de suite */, 0, &id[i]) != noErr) ok = 0;
        }
        if (ok) {
            do { YieldToAnyThread(); fini = m[0].fini && m[1].fini && m[2].fini && m[3].fini; } while (!fini && sec() - t0 < 60);
            comb = 0;
            for (i = 0; i < 4; i++) comb = crc_mot(comb, m[i].crc);
            resultat(nom, (double)taille / (sec() - t0) / 1048576.0, "Mo/s", comb, 0);
            if (comb != ref) rate(nom, "les fils coopératifs ne donnent pas le meme resultat qu'un seul fil");
        } else rate(nom, "NewThread refuse");
        finir(nom);
    }
    if (commencer("rob.taches_mp")) {
        MPCreeFile creefile = (MPCreeFile)symbole("MPLibrary", "MPCreateQueue");
        MPCreeTache creetache = (MPCreeTache)symbole("MPLibrary", "MPCreateTask");
        MPAttendFile attend = (MPAttendFile)symbole("MPLibrary", "MPWaitOnQueue");
        MPDetruitFile detruit = (MPDetruitFile)symbole("MPLibrary", "MPDeleteQueue");
        MPNombre nproc = (MPNombre)symbole("MPLibrary", "MPProcessors");
        if (!creefile || !creetache || !attend || !detruit) sans_objet("rob.taches_mp", "MPLibrary absente : taches MP non essayees");
        else {
            void *q = 0, *taches[4];
            long lances = 0, eq;
            double t4 = 0.0;                           /* durée des quatre tâches d'origine */
            t0 = sec();
            eq = creefile(&q);
            if (eq != 0) {                             /* 0.19 : le code d'erreur, et on passe (conseil du fil SSS) */
                Texte t;
                t_init(&t, 200);
                t_ajout(&t, "Multiprocessing Services indisponibles : MPCreateQueue erreur "); t_entier(&t, eq);
                t_ajout(&t, " ; MPProcessors = "); t_entier(&t, nproc ? (long)nproc() : -1);
                t_ajout(&t, " ; essai passe");
                sans_objet("rob.taches_mp", t.b);
                pf_free(t.b);
            } else {
                for (i = 0; i < 4; i++) {
                    m[i].p = d + i * (taille / 4); m[i].n = taille / 4; m[i].crc = 0; m[i].fini = 0; m[i].tours = 1;
                    if (creetache(tache_mp, &m[i], 65536, q, 0, 0, 0, &taches[i]) == 0) lances++;
                }
                for (i = 0; i < lances; i++) { void *a, *b, *c; attend(q, &a, &b, &c, 0x7FFFFFFF); }
                t4 = sec() - t0;
                comb = 0;
                for (i = 0; i < 4; i++) comb = crc_mot(comb, m[i].crc);
                /* 0.22 (Power Mac à deux processeurs) : 1, 2 puis 4 tâches, chacune le même travail (environ
                   0,3 s) : le débit doit doubler de 1 à 2 tâches s'il y a deux processeurs, et rester le même sinon */
                if (lances == 4) {
                    static const int nt[3] = {1, 2, 4};
                    double debit[3] = {0, 0, 0}, tk;
                    long tours = t4 > 0.0 ? (long)(1.2 / t4) + 1 : 1, faites;
                    int e, k;
                    Texte t;
                    if (tours > 2000) tours = 2000;
                    t_init(&t, 200);
                    for (e = 0; e < 3 && !abandon; e++) {
                        ul32 c2 = 0;
                        faites = 0;
                        tk = sec();
                        for (k = 0; k < nt[e]; k++) {
                            m[k].crc = 0; m[k].fini = 0; m[k].tours = tours;
                            if (creetache(tache_mp, &m[k], 65536, q, 0, 0, 0, &taches[k]) == 0) faites++;
                        }
                        for (k = 0; k < faites; k++) { void *a, *b, *c; attend(q, &a, &b, &c, 0x7FFFFFFF); }
                        tk = sec() - tk;
                        for (k = 0; k < nt[e]; k++) c2 = crc_mot(c2, m[k].crc);
                        if (faites != nt[e] || tk <= 0.0) break;
                        debit[e] = (double)nt[e] * (double)tours * (double)(taille / 4) / tk / 1048576.0;
                        t.n = 0; t_ajout(&t, "rob.taches_mp."); t_entier(&t, nt[e]); t_ajout(&t, nt[e] > 1 ? "_taches" : "_tache");
                        resultat(t.b, debit[e], "Mo/s", c2, 0);
                    }
                    if (debit[0] > 0.0 && debit[2] > 0.0) {
                        t.n = 0; t_ajout(&t, "  gain des taches MP : 2 taches x "); t_reel(&t, debit[1] / debit[0], 2);
                        t_ajout(&t, ", 4 taches x "); t_reel(&t, debit[2] / debit[0], 2);
                        t_ajout(&t, " (MPProcessors = "); t_entier(&t, nproc ? (long)nproc() : -1);
                        t_ajout(&t, " ; attendu : le nombre de processeurs)");
                        j_ligne(t.b);
                        resultat("rob.taches_mp.gain_2_taches", debit[1] / debit[0], "fois", 0, 0);
                    }
                    pf_free(t.b);
                }
                detruit(q);
                { Texte t; t_init(&t, 60); t_ajout(&t, "rob.taches_mp_"); t_entier(&t, nproc ? (long)nproc() : 1); t_ajout(&t, "_processeurs");
                  resultat(t.b, t4 > 0.0 ? (double)taille / t4 / 1048576.0 : 0.0, "Mo/s", comb, 0); pf_free(t.b); }
                if (comb != ref || lances != 4) rate("rob.taches_mp", "les taches MP ne donnent pas le meme resultat qu'un seul fil");
            }
        }
        finir("rob.taches_mp");
    }
    DisposePtr((Ptr)d);
}

/* ------------------------------------------------------------------ 3h. extrêmes du FPU ; 3i. VSCR */
static void r_fpu_extremes(void) {
    const char *nom = "rob.fpu_extremes";
    static const ul32 valeurs[][2] = {
        {0x41E00000u, 0x00000000u},   /* 2^31 */           {0xC1E00000u, 0x00200000u},   /* -2^31 - 1 */
        {0x7FF80000u, 0x00000123u},   /* NaN calme, charge */ {0x7FF00000u, 0x00000456u},   /* NaN signalant */
        {0x80000000u, 0x00000000u},   /* -0 */             {0x00000000u, 0x00000001u},   /* plus petit dénormal */
        {0x47EFFFFFu, 0xE0000000u},   /* juste au-dessus du plus grand simple */ {0x7FF00000u, 0x00000000u},  /* +inf */
        {0x3FF00000u, 0x00000001u},   /* 1 + epsilon */     {0x00100000u, 0x00000000u},   /* plus petit normal */
    };
    int nv = (int)(sizeof valeurs / sizeof valeurs[0]), mode, i, j, ex;
    ul32 crc = 0, fs0;
    union { double d; ul32 u[2]; } a, b, r, f;
    if (!commencer(nom)) return;
    __asm__ volatile ("mffs %0" : "=f"(f.d)); fs0 = f.u[1];
    for (ex = 0; ex < 2; ex++)                         /* sans puis avec les exceptions permises (VE OE UE ZE XE) */
        for (mode = 0; mode < 4; mode++) {             /* les 4 modes d'arrondi */
            for (i = 0; i < nv; i++)
                for (j = 0; j < nv; j++) {
                    a.u[0] = valeurs[i][0]; a.u[1] = valeurs[i][1]; b.u[0] = valeurs[j][0]; b.u[1] = valeurs[j][1];
                    f.u[0] = 0xFFF80000u; f.u[1] = (ul32)mode | (ex ? 0xF8u : 0u);
                    __asm__ volatile ("mtfsf 255,%0" : : "f"(f.d));
                    __asm__ volatile ("fadd %0,%1,%2" : "=f"(r.d) : "f"(a.d), "f"(b.d)); crc = crc_d(crc, r.d);
                    __asm__ volatile ("mffs %0" : "=f"(f.d)); crc = crc_mot(crc, f.u[1]);
                    __asm__ volatile ("fmul %0,%1,%2" : "=f"(r.d) : "f"(a.d), "f"(b.d)); crc = crc_d(crc, r.d);
                    __asm__ volatile ("mffs %0" : "=f"(f.d)); crc = crc_mot(crc, f.u[1]);
                    __asm__ volatile ("fdiv %0,%1,%2" : "=f"(r.d) : "f"(a.d), "f"(b.d)); crc = crc_d(crc, r.d);
                    __asm__ volatile ("mffs %0" : "=f"(f.d)); crc = crc_mot(crc, f.u[1]);
                    __asm__ volatile ("fmadd %0,%1,%2,%1" : "=f"(r.d) : "f"(a.d), "f"(b.d)); crc = crc_d(crc, r.d);
                    __asm__ volatile ("mffs %0" : "=f"(f.d)); crc = crc_mot(crc, f.u[1]);
                }
            for (i = 0; i < nv; i++) {
                a.u[0] = valeurs[i][0]; a.u[1] = valeurs[i][1];
                f.u[0] = 0xFFF80000u; f.u[1] = (ul32)mode | (ex ? 0xF8u : 0u);
                __asm__ volatile ("mtfsf 255,%0" : : "f"(f.d));
                __asm__ volatile ("fctiw %0,%1" : "=f"(r.d) : "f"(a.d)); crc = crc_mot(crc, r.u[1]);
                __asm__ volatile ("mffs %0" : "=f"(f.d)); crc = crc_mot(crc, f.u[1]);
                __asm__ volatile ("fctiwz %0,%1" : "=f"(r.d) : "f"(a.d)); crc = crc_mot(crc, r.u[1]);
                __asm__ volatile ("frsp %0,%1" : "=f"(r.d) : "f"(a.d)); crc = crc_d(crc, r.d);
                __asm__ volatile ("mffs %0" : "=f"(f.d)); crc = crc_mot(crc, f.u[1]);
                __asm__ volatile ("fres %0,%1" : "=f"(r.d) : "f"(a.d)); crc = crc_d(crc, r.d);
                __asm__ volatile ("frsqrte %0,%1" : "=f"(r.d) : "f"(a.d)); crc = crc_d(crc, r.d);
                __asm__ volatile ("mffs %0" : "=f"(f.d)); crc = crc_mot(crc, f.u[1]);
            }
        }
    resultat(nom, (double)(2 * 4 * (nv * nv * 4 + nv * 6)), "operations", crc, 0);
    /* 0.20 (demande 2 du fil ShapeShiftShaver) : en plus, une empreinte par opération et par état des exceptions
       (exc0 : interdites, exc1 : permises), chaque opération seule (FPSCR remis avant elle : rien ne vient de la
       précédente) ; résultat et FPSCR après elle. L'empreinte d'ensemble ci-dessus reste celle de la 0.19. */
    {
        static const char *const noms[9] = { "fadd", "fmul", "fdiv", "fmadd", "fctiw", "fctiwz", "frsp", "fres",
                                             "frsqrte" };
        ul32 c9[2][9];
        /* 0.21 (demande 4 du fil ShapeShiftShaver) : une ligne par opération de exc1.frsp et exc1.fres (80 lignes) */
        static struct { unsigned char op, mode, i; ul32 r0, r1, fp; } det[80];
        int ndet = 0, op;
        for (ex = 0; ex < 2; ex++) for (op = 0; op < 9; op++) c9[ex][op] = 0;
        for (ex = 0; ex < 2; ex++)
            for (mode = 0; mode < 4; mode++)
                for (i = 0; i < nv; i++)
                    for (j = 0; j < nv; j++)
                        for (op = 0; op < 9; op++) {
                            if (op >= 4 && j > 0) continue;              /* un argument : une fois par valeur */
                            a.u[0] = valeurs[i][0]; a.u[1] = valeurs[i][1];
                            b.u[0] = valeurs[j][0]; b.u[1] = valeurs[j][1];
                            f.u[0] = 0xFFF80000u; f.u[1] = (ul32)mode | (ex ? 0xF8u : 0u);
                            __asm__ volatile ("mtfsf 255,%0" : : "f"(f.d));
                            switch (op) {
                            case 0: __asm__ volatile ("fadd %0,%1,%2" : "=f"(r.d) : "f"(a.d), "f"(b.d)); break;
                            case 1: __asm__ volatile ("fmul %0,%1,%2" : "=f"(r.d) : "f"(a.d), "f"(b.d)); break;
                            case 2: __asm__ volatile ("fdiv %0,%1,%2" : "=f"(r.d) : "f"(a.d), "f"(b.d)); break;
                            case 3: __asm__ volatile ("fmadd %0,%1,%2,%1" : "=f"(r.d) : "f"(a.d), "f"(b.d)); break;
                            case 4: __asm__ volatile ("fctiw %0,%1" : "=f"(r.d) : "f"(a.d)); break;
                            case 5: __asm__ volatile ("fctiwz %0,%1" : "=f"(r.d) : "f"(a.d)); break;
                            case 6: __asm__ volatile ("frsp %0,%1" : "=f"(r.d) : "f"(a.d)); break;
                            case 7: __asm__ volatile ("fres %0,%1" : "=f"(r.d) : "f"(a.d)); break;
                            default: __asm__ volatile ("frsqrte %0,%1" : "=f"(r.d) : "f"(a.d)); break;
                            }
                            __asm__ volatile ("mffs %0" : "=f"(f.d));
                            c9[ex][op] = (op == 4 || op == 5) ? crc_mot(c9[ex][op], r.u[1]) : crc_d(c9[ex][op], r.d);
                            c9[ex][op] = crc_mot(c9[ex][op], f.u[1]);
                            if (ex == 1 && (op == 6 || op == 7) && ndet < 80) {
                                det[ndet].op = (unsigned char)op; det[ndet].mode = (unsigned char)mode; det[ndet].i = (unsigned char)i;
                                det[ndet].r0 = (op == 4 || op == 5) ? 0 : r.u[0]; det[ndet].r1 = r.u[1]; det[ndet].fp = f.u[1];
                                ndet++;
                            }
                        }
        f.u[0] = 0xFFF80000u; f.u[1] = fs0;                    /* FPSCR rendu avant d'écrire dans le journal */
        __asm__ volatile ("mtfsf 255,%0" : : "f"(f.d));
        for (ex = 0; ex < 2; ex++)
            for (op = 0; op < 9; op++) {
                Texte t;
                t_init(&t, 64);
                t_ajout(&t, ex ? "rob.fpu_extremes.exc1." : "rob.fpu_extremes.exc0."); t_ajout(&t, noms[op]);
                resultat(t.b, (double)(4 * (op < 4 ? nv * nv : nv)), "operations", c9[ex][op], 0);
                pf_free(t.b);
            }
        j_ligne("DETAIL exc1 : operation, mode d'arrondi (0 au plus pres, 1 vers 0, 2 vers +inf, 3 vers -inf), valeur, resultat, FPSCR apres");
        for (i = 0; i < ndet; i++) {
            Texte t;
            t_init(&t, 160);
            t_ajout(&t, "DETAIL exc1."); t_ajout(&t, noms[det[i].op]); t_ajout(&t, " mode="); t_entier(&t, det[i].mode);
            t_ajout(&t, " v="); t_hex8(&t, valeurs[det[i].i][0]); t_hex8(&t, valeurs[det[i].i][1]);
            t_ajout(&t, " r="); t_hex8(&t, det[i].r0); t_hex8(&t, det[i].r1);
            t_ajout(&t, " fpscr="); t_hex8(&t, det[i].fp);
            j_ligne(t.b);
            pf_free(t.b);
        }
    }
    f.u[0] = 0xFFF80000u; f.u[1] = fs0;
    __asm__ volatile ("mtfsf 255,%0" : : "f"(f.d));
    finir(nom);
}
static void r_vscr(void) {
    const char *nom = "rob.vscr_saturation";
    if (!instr_altivec) { if (commencer(nom)) { rate(nom, "pas d'AltiVec"); finir(nom); } return; }
    if (!commencer(nom)) return;
    {                                                /* 0.18 : vecteurs faits à l'exécution (voir vf4) */
        vu32b x, y, z, s;
        ul32 crc = 0;
        int k;
        __asm__ volatile ("mfvscr %0" : "=v"(s));        /* VSCR d'origine */
        for (k = 0; k < 4; k++) {
            x = vu4(0x7FFFFFF0u, 0x80000010u, 0xFF00FF00u, 0x00010203u);
            y = vu4(0x00000020u, 0xFFFFFF00u, 0x01800180u, 0xFFFEFDFCu);
            z = vu4(0, 0, 0, (k & 1 ? 0x00010000u : 0) | (k & 2 ? 1u : 0));   /* NJ, SAT au départ */
            __asm__ volatile ("mtvscr %0" : : "v"(z));
            __asm__ volatile ("vaddsws %0,%0,%1" : "+v"(x) : "v"(y));
            __asm__ volatile ("mfvscr %0" : "=v"(z)); crc = crc_mot(crc, ranger(z)[3]);
            __asm__ volatile ("vsububs %0,%0,%1" : "+v"(x) : "v"(y));
            __asm__ volatile ("mfvscr %0" : "=v"(z)); crc = crc_mot(crc, ranger(z)[3]);
            __asm__ volatile ("vpkswss %0,%0,%1" : "+v"(x) : "v"(y));
            __asm__ volatile ("mfvscr %0" : "=v"(z)); crc = crc_mot(crc, ranger(z)[3]);
            __asm__ volatile ("vadduhs %0,%0,%1" : "+v"(x) : "v"(y));
            __asm__ volatile ("mfvscr %0" : "=v"(z)); crc = crc_mot(crc, ranger(z)[3]);
            { int i; volatile ul32 *u = ranger(x); for (i = 0; i < 4; i++) crc = crc_mot(crc, u[i]); }
        }
        __asm__ volatile ("mtvscr %0" : : "v"(s));        /* rendu */
        resultat(nom, 16, "operations", crc, 0);
    }
    finir(nom);
}

/* ------------------------------------------------------------------ 3j. QuickDraw : profondeurs, modes, régions */
static ul32 crc_gworld(GWorldPtr g) {
    PixMapHandle pm = GetGWorldPixMap(g);
    ul32 c = 0;
    long l, oct;
    short haut;
    Ptr base;
    LockPixels(pm);
    base = GetPixBaseAddr(pm);
    oct = (long)((**pm).rowBytes & 0x3FFF);
    haut = (short)((**pm).bounds.bottom - (**pm).bounds.top);
    {
        long larg = ((long)((**pm).bounds.right - (**pm).bounds.left) * (**pm).pixelSize + 7) / 8;
        for (l = 0; l < haut; l++) c = ps_crc((unsigned char *)base + l * oct, larg, c);
    }
    UnlockPixels(pm);
    return c;
}
static void r_quickdraw(void) {
    static const short profs[6] = {1, 2, 4, 8, 16, 32};
    const char *nom = "rob.quickdraw";
    Rect r;
    GWorldPtr src = 0, dst = 0, masque = 0;
    CGrafPtr ancien;
    GDHandle ancienD;
    RgnHandle rg = 0, rg2 = 0;
    int i, k;
    if (!commencer(nom)) return;
    SetRect(&r, 0, 0, 128, 128);
    GetGWorld(&ancien, &ancienD);
    if (NewGWorld(&src, 32, &r, 0, 0, 0) != noErr || NewGWorld(&masque, 1, &r, 0, 0, 0) != noErr) {
        rate(nom, "NewGWorld refuse"); goto fin;
    }
    SetGWorld(src, 0); LockPixels(GetGWorldPixMap(src));
    {                                                    /* une image : dégradé de rectangles, ovales, texte */
        RGBColor c;
        for (i = 0; i < 16; i++) {
            Rect q;
            c.red = (unsigned short)(i * 4096); c.green = (unsigned short)(65535 - i * 4096); c.blue = (unsigned short)(i * 2000);
            RGBForeColor(&c);
            SetRect(&q, i * 8, 0, i * 8 + 8, 128); PaintRect(&q);
        }
        c.red = 65535; c.green = 65535; c.blue = 0; RGBForeColor(&c);
        SetRect(&r, 20, 20, 100, 90); PaintOval(&r);
        ForeColor(blackColor); MoveTo(10, 110);
        TextFont(3); TextSize(9); TextFace(0);           /* 0.18 : Geneva 9 (avant : la police du système) */
        DrawString("\pGaia 0.15");
        SetRect(&r, 0, 0, 128, 128);
    }
    SetGWorld(masque, 0); LockPixels(GetGWorldPixMap(masque));
    EraseRect(&r); { Rect q; SetRect(&q, 30, 10, 110, 118); PaintOval(&q); }
    rg = NewRgn(); rg2 = NewRgn();                       /* région de quelques centaines de rectangles */
    OpenRgn();
    for (i = 0; i < 300; i++) { Rect q; SetRect(&q, (i * 37) % 120, (i * 53) % 120, (i * 37) % 120 + 6, (i * 53) % 120 + 5); FrameRect(&q); }
    CloseRgn(rg);
    for (k = 0; k < 6; k++) {
        ul32 crc;
        double t0 = sec();
        Texte t;
        if (NewGWorld(&dst, profs[k], &r, 0, 0, 0) != noErr) { rate(nom, "NewGWorld refuse a une profondeur"); continue; }
        SetGWorld(dst, 0); LockPixels(GetGWorldPixMap(dst));
        ForeColor(blackColor); BackColor(whiteColor);
        EraseRect(&r);
        CopyBits((BitMap *)*GetGWorldPixMap(src), (BitMap *)*GetGWorldPixMap(dst), &r, &r, srcCopy, 0);
        crc = crc_gworld(dst);
        CopyBits((BitMap *)*GetGWorldPixMap(src), (BitMap *)*GetGWorldPixMap(dst), &r, &r, srcCopy + 64, 0);  /* ditherCopy */
        crc = crc_mot(crc, crc_gworld(dst));
        CopyBits((BitMap *)*GetGWorldPixMap(src), (BitMap *)*GetGWorldPixMap(dst), &r, &r, transparent, 0);
        crc = crc_mot(crc, crc_gworld(dst));
        { RGBColor op; op.red = op.green = op.blue = 32768; OpColor(&op); }
        CopyBits((BitMap *)*GetGWorldPixMap(src), (BitMap *)*GetGWorldPixMap(dst), &r, &r, blend, 0);
        crc = crc_mot(crc, crc_gworld(dst));
        CopyBits((BitMap *)*GetGWorldPixMap(src), (BitMap *)*GetGWorldPixMap(dst), &r, &r, srcCopy, rg);   /* avec région */
        crc = crc_mot(crc, crc_gworld(dst));
        CopyMask((BitMap *)*GetGWorldPixMap(src), (BitMap *)*GetGWorldPixMap(masque), (BitMap *)*GetGWorldPixMap(dst), &r, &r, &r);
        crc = crc_mot(crc, crc_gworld(dst));
        CopyDeepMask((BitMap *)*GetGWorldPixMap(src), (BitMap *)*GetGWorldPixMap(masque), (BitMap *)*GetGWorldPixMap(dst), &r, &r, &r, srcCopy, 0);
        crc = crc_mot(crc, crc_gworld(dst));
        {                                                /* image (PICT) enregistrée puis rejouée */
            PicHandle pic = OpenPicture(&r);
            Rect q; SetRect(&q, 10, 10, 60, 50);
            PaintRect(&q); FrameOval(&r); MoveTo(5, 120); LineTo(120, 5);
            ClosePicture();
            EraseRect(&r);
            if (pic) { DrawPicture(pic, &r); KillPicture(pic); }
            crc = crc_mot(crc, crc_gworld(dst));
        }
        UnionRgn(rg, rg, rg2); crc = crc_mot(crc, (ul32)GetHandleSize((Handle)rg2));
        UnlockPixels(GetGWorldPixMap(dst));
        SetGWorld(ancien, ancienD);
        DisposeGWorld(dst); dst = 0;
        t_init(&t, 60); t_ajout(&t, "rob.quickdraw."); t_entier(&t, profs[k]); t_ajout(&t, "_bits");
        resultat(t.b, 9, "operations", crc, (sec() - t0) / 9 * 1e9);
        pf_free(t.b);
    }
    {                                                    /* profondeur de l'écran changée puis rendue */
        GDHandle gd = GetMainDevice();
        short p0 = gd ? (**(**gd).gdPMap).pixelSize : 0, p1;
        if (gd && p0 != 8 && HasDepth(gd, 8, 0, 0)) {
            double t0 = sec();
            SetDepth(gd, 8, 0, 0);
            p1 = (**(**gd).gdPMap).pixelSize;
            SetDepth(gd, p0, 0, 0);
            resultat("rob.quickdraw.setdepth_8_puis_rendue", (sec() - t0) * 1000.0, "ms",
                     crc_mot((ul32)p1, (ul32)(**(**gd).gdPMap).pixelSize), 0);
            if ((**(**gd).gdPMap).pixelSize != p0) rate(nom, "profondeur de l'ecran pas rendue");
        } else j_ligne("(SetDepth : ecran deja en 256 couleurs ou 8 bits refuse : non essaye)");
    }
fin:
    SetGWorld(ancien, ancienD);
    if (rg) DisposeRgn(rg);
    if (rg2) DisposeRgn(rg2);
    if (src) DisposeGWorld(src);
    if (masque) DisposeGWorld(masque);
    finir(nom);
}

/* ------------------------------------------------------------------ 3k. son */
static volatile long rappels = 0;
static void rappel_son(SndChannelPtr c, SndCommand *cmd) { (void)c; (void)cmd; rappels++; }
static void r_son(void) {
    const char *nom = "rob.son";
    SndChannelPtr canal = 0;
    UniversalProcPtr urap;
    SoundHeader *en;
    Ptr b;
    long n = 2205, i, tours = complet ? 20 : 6;
    double t0;
    ul32 crc = 0;
    if (!commencer(nom)) return;
    b = NewPtrClear(sizeof(SoundHeader) + n + 16);
    if (!b) { rate(nom, "memoire"); finir(nom); return; }
    en = (SoundHeader *)b;                             /* 0,1 s, 22 050 Hz, 8 bits, un son doux (440 Hz) */
    en->samplePtr = 0; en->length = (unsigned long)n; en->sampleRate = 0x56220000u; en->loopStart = 0; en->loopEnd = 0;
    en->encode = 0; en->baseFrequency = 60;
    for (i = 0; i < n; i++) {
        long ph = (i * 440 * 256 / 22050) & 255;
        long v = ph < 128 ? ph : 255 - ph;             /* triangle */
        en->sampleArea[i] = (unsigned char)(128 + (v - 64) / 4);
        crc = crc_mot(crc, en->sampleArea[i]);
    }
    rappels = 0;
    urap = NewRoutineDescriptor((ProcPtr)rappel_son, INFO_SON, kPowerPCISA);
    if (SndNewChannel(&canal, sampledSynth, 0, (SndCallbackUPP)urap) != noErr) { rate(nom, "SndNewChannel refuse"); goto fin; }
    t0 = sec();
    for (i = 0; i < tours; i++) {
        SndCommand c;
        c.cmd = bufferCmd; c.param1 = 0; c.param2 = (long)en;
        SndDoCommand(canal, &c, false);
        c.cmd = callBackCmd; c.param1 = 0; c.param2 = i;
        SndDoCommand(canal, &c, false);
    }
    while (rappels < tours && sec() - t0 < 10.0) {}
    resultat(nom, (double)rappels, "rappels", crc_mot(crc, (ul32)rappels), (sec() - t0) / tours * 1e9);
    if (rappels != tours) rate(nom, "des rappels du Sound Manager manquent");
    SndDisposeChannel(canal, true);
fin:
    DisposeRoutineDescriptor(urap);
    DisposePtr(b);
    finir(nom);
}

/* ------------------------------------------------------------------ 3l. horloges */
/* 0.19 (après la note du fil ShapeShiftShaver du 14 déc.) : une tâche de 1 ms de deux façons.
   - InsTime, réarmée par PrimeTime depuis elle-même : chaque période vaut 1 ms + le retard de livraison
     (c'était la seule mesure de la 0.18 : 1,261 ms en moyenne dans SSS sur le M4).
   - InsXTime (tmWakeUp à 0 avant le premier PrimeTime) : le réveil suivant part du réveil précédent, sans
     dérive ; la période moyenne doit rester à 1,000 ms ; le retard se mesure sur la grille idéale.
   - PrimeTime(0) après RmvTime : la tâche doit attendre le temps qui lui restait (SSS 0.1.57 et avant la
     relançaient aussitôt : tmCount lu sur 16 bits). */
typedef AbsoluteTime (*FonctionUpTime)(void);          /* (structure rendue par adresse : comme UpTime lui-même) */
static unsigned long long absolu(AbsoluteTime t) { return ((unsigned long long)t.hi << 32) | t.lo; }
static volatile unsigned long long tm_dernier = 0;
static volatile double tm_max = 0, tm_somme = 0;
static volatile long tm_n = 0;
static void tache_retard(TMTask *t) {                  /* InsTime : écarts entre deux appels */
    unsigned long long x = tb();
    if (tm_dernier) {
        double d = (double)(x - tm_dernier);
        tm_somme += d; if (d > tm_max) tm_max = d;
        tm_n++;
    }
    tm_dernier = x;
    if (actif) PrimeTime((QElemPtr)t, 1);
}
static volatile unsigned long long tx_depart = 0, tx_premier = 0, tx_dernier = 0;
static volatile double tx_par_ms = 25000.0, tx_somme = 0, tx_max = -1.0e30;
static volatile long tx_n = 0, tx_plus_1ms = 0;
static void tache_grille(TMTask *t) {                  /* InsXTime : retard sur la grille départ + k ms */
    unsigned long long x = tb();
    double retard;
    tx_n++;
    retard = (double)(long long)(x - tx_depart) - (double)tx_n * tx_par_ms;
    tx_somme += retard; if (retard > tx_max) tx_max = retard;
    if (retard > tx_par_ms) tx_plus_1ms++;
    if (tx_n == 1) tx_premier = x;
    tx_dernier = x;
    if (actif) PrimeTime((QElemPtr)t, 1);
}
static volatile unsigned long long rep_tb = 0;
static volatile int rep_fait = 0;
static void tache_reprise(TMTask *t) { rep_tb = tb(); rep_fait = 1; }

static void attendre_ticks(double secondes) {          /* attente sur TickCount (horloge de Mac OS) */
    long m0 = (long)TickCount(), m1;
    do { m1 = (long)TickCount(); if (abandon) break; } while ((double)(m1 - m0) / 60.15 < secondes);
}

static void r_horloges(void) {
    const char *nom = "rob.horloges";
    double duree = complet ? 20.0 : 10.0, u0, u1, k0, k1;      /* r37 : 20 s et non 60 : un battement de TickCount y vaut 0,08 % */
    unsigned long long b0, b1, up0 = 0, up1 = 0;
    FonctionUpTime uptime = (FonctionUpTime)symbole("DriverServicesLib", "UpTime");
    TMTask tt;
    UniversalProcPtr u;
    if (!commencer(nom)) return;
    /* r27 : rien ne bouge à l'écran pendant cette mesure (rien ne doit la troubler) : le dire, on croyait l'ordinateur bloqué */
    if (!silence) pf_message(complet ? "Mesure des horloges : attendre 20 s (l'écran ne bouge pas, c'est normal)"
                                     : "Mesure des horloges : attendre 10 s (l'écran ne bouge pas, c'est normal)");
    u0 = us_micro(); b0 = tb(); k0 = (double)TickCount(); if (uptime) up0 = absolu(uptime());
    /* 1. InsTime, la moitié du temps */
    u = NewRoutineDescriptor((ProcPtr)tache_retard, INFO_TM, kPowerPCISA);
    tt.tmAddr = u; tt.tmCount = 0; tt.tmWakeUp = 0; tt.tmReserved = 0;
    tm_dernier = 0; tm_max = 0; tm_somme = 0; tm_n = 0; actif = 1;
    InsTime((QElemPtr)&tt); PrimeTime((QElemPtr)&tt, 1);
    attendre_ticks(duree / 2);
    actif = 0; RmvTime((QElemPtr)&tt);
    DisposeRoutineDescriptor(u);
    /* 2. InsXTime, l'autre moitié */
    if (!abandon) {
        u = NewRoutineDescriptor((ProcPtr)tache_grille, INFO_TM, kPowerPCISA);
        tt.tmAddr = u; tt.tmCount = 0; tt.tmWakeUp = 0; tt.tmReserved = 0;
        tx_par_ms = tbHz / 1000.0; tx_somme = 0; tx_max = -1.0e30; tx_n = 0; tx_plus_1ms = 0;
        tx_premier = tx_dernier = 0; actif = 1;
        InsXTime((QElemPtr)&tt);
        tx_depart = tb();
        PrimeTime((QElemPtr)&tt, 1);
        attendre_ticks(duree / 2);
        actif = 0; RmvTime((QElemPtr)&tt);
        DisposeRoutineDescriptor(u);
    }
    u1 = us_micro(); b1 = tb(); k1 = (double)TickCount(); if (uptime) up1 = absolu(uptime());
    {
        double s_us = (u1 - u0) * 1e-6, s_tb = (double)(b1 - b0) / tbHz, s_tk = (k1 - k0) / 60.15;
        resultat("rob.horloges.tickcount_sur_microseconds", s_tk / s_us, "rapport", 0x71C, 0);
        resultat("rob.horloges.base_de_temps_sur_microseconds", s_tb / s_us, "rapport", 0x7B, 0);
        if (uptime) {                                  /* UpTime : unités de la base de temps sur Mac OS 9 */
            double s_up = (double)(up1 - up0) / tbHz;
            resultat("rob.horloges.uptime_sur_microseconds", s_up / s_us, "rapport", 0x0F, 0);
        } else j_ligne("(UpTime introuvable dans DriverServicesLib)");
        if (tm_n > 0) {
            resultat("rob.horloges.instime_1ms_periode_moyenne", tm_somme / tm_n / tbHz * 1000.0, "ms", 0x1E, 0);
            resultat("rob.horloges.instime_1ms_periode_pire", tm_max / tbHz * 1000.0, "ms", 0x1F, 0);
        } else rate(nom, "la tache de 1 ms (InsTime) ne s'est jamais declenchee");
        if (tx_n > 1) {
            resultat("rob.horloges.insxtime_1ms_periode_moyenne",
                     (double)(tx_dernier - tx_premier) / (double)(tx_n - 1) / tbHz * 1000.0, "ms", 0x20, 0);
            resultat("rob.horloges.insxtime_1ms_retard_moyen", tx_somme / tx_n / tbHz * 1000.0, "ms", 0x21, 0);
            resultat("rob.horloges.insxtime_1ms_retard_pire", tx_max / tbHz * 1000.0, "ms", 0x22, 0);
            resultat("rob.horloges.insxtime_1ms_retards_de_plus_de_1ms", (double)tx_plus_1ms, "appels", 0x23, 0);
        } else if (!abandon) rate(nom, "la tache de 1 ms (InsXTime) ne s'est jamais declenchee");
        { Texte t; t_init(&t, 120); t_ajout(&t, "(base de temps etalonnee : "); t_reel(&t, tbHz / 1e6, 3);
          t_ajout(&t, " MHz ; InsTime puis InsXTime, "); t_reel(&t, duree / 2, 0); t_ajout(&t, " s chacun)");
          j_ligne(t.b); pf_free(t.b); }
    }
    /* 3. PrimeTime(0) après RmvTime : 100 ms demandées, arrêt au bout de 30 ms, reprise */
    if (!abandon) {
        unsigned long long t0, t1;
        long reste;
        double attente = -1.0;
        int classe;
        u = NewRoutineDescriptor((ProcPtr)tache_reprise, INFO_TM, kPowerPCISA);
        tt.tmAddr = u; tt.tmCount = 0; tt.tmWakeUp = 0; tt.tmReserved = 0;
        rep_fait = 0; rep_tb = 0;
        InsXTime((QElemPtr)&tt);
        PrimeTime((QElemPtr)&tt, 100);
        t0 = tb();
        while (!rep_fait && (double)(tb() - t0) < tbHz * 0.030) {}
        RmvTime((QElemPtr)&tt);
        reste = tt.tmCount;                            /* le temps qui restait (négatif : µs ; positif : ms) */
        if (rep_fait) classe = 5;                      /* partie avant 30 ms : anormal */
        else {
            InsXTime((QElemPtr)&tt);
            t1 = tb();
            PrimeTime((QElemPtr)&tt, 0);
            while (!rep_fait && (double)(tb() - t1) < tbHz * 0.5) {}
            RmvTime((QElemPtr)&tt);
            if (rep_fait) attente = (double)(rep_tb - t1) / tbHz * 1000.0;
            classe = !rep_fait ? 3 : attente < 5.0 ? 0 : (attente > 55.0 && attente < 85.0) ? 1
                   : (attente > 85.0 && attente < 115.0) ? 2 : 4;
        }
        DisposeRoutineDescriptor(u);
        resultat("rob.horloges.primetime_0_apres_rmvtime", attente, "ms", crc_mot(0x50300000u, (ul32)classe), 0);
        { Texte t; t_init(&t, 200);
          t_ajout(&t, "(PrimeTime(0) apres RmvTime : tmCount au retrait = "); t_entier(&t, reste);
          t_ajout(&t, classe == 1 ? " ; reprise avec le reste, environ 70 ms : attendu"
                    : classe == 0 ? " ; repartie aussitot"
                    : classe == 2 ? " ; reprise avec les 100 ms entieres"
                    : classe == 3 ? " ; jamais repartie (0,5 s)"
                    : classe == 5 ? " ; partie avant 30 ms" : " ; autre delai");
          t_ajout(&t, ")"); j_ligne(t.b); pf_free(t.b); }
    }
    finir(nom);
}

/* ------------------------------------------------------------------ 3n. calculs façon Photoshop */
static void r_photoshop(void) {
    int w = complet ? 1000 : 500, h = w;
    long n = 3L * w * h;
    unsigned char *a = (unsigned char *)NewPtr(n), *b = (unsigned char *)NewPtr(n), *c = (unsigned char *)NewPtr(n);
    unsigned char *d = (unsigned char *)NewPtr(n), *cm = (unsigned char *)NewPtr(4L * w * h);
    unsigned char *z = (unsigned char *)NewPtr(2 * n + 1024);
    float *f = (float *)NewPtr(n * (long)sizeof(float));
    double t0, mp = (double)w * h / 1.0e6;
    ul32 crc;
    long k, k2;
    if (!a || !b || !c || !d || !cm || !z || !f) {
        if (commencer("ps.memoire")) { rate("ps.memoire", "memoire insuffisante pour l'image (augmenter la memoire de la sonde)"); finir("ps.memoire"); }
        goto fin;
    }
    ps_generer(a, w, h, 20261213u);
    ps_generer(b, w, h, 777u);
#define PS(nom, expr, mpix) if (commencer(nom)) { t0 = sec(); crc = (expr); t0 = sec() - t0; \
        resultat(nom, (mpix) / t0, "Mpixels/s", crc, t0 / ((mpix) * 1e6) * 1e9); finir(nom); }
    PS("ps.flou_gaussien_entier", ps_flou_entier(a, c, d, w, h), mp)
    PS("ps.flou_gaussien_flottant", ps_flou_flottant(a, d, f, w, h, 2.0f), mp)
    ps_flou_entier(a, c, d, w, h);
    PS("ps.masque_flou", ps_accentuer(a, c, d, w, h, 80, 3), mp)
    PS("ps.bicubique_reduction_moitie", ps_bicubique(a, w, h, d, w / 2, h / 2), mp / 4)
    PS("ps.bicubique_agrandissement_x1.4", ps_bicubique(a, w / 2, h / 2, z, w * 7 / 10, h * 7 / 10), mp / 2)
    PS("ps.rotation_17_degres_bilineaire", ps_rotation(a, d, w, h, 17.0f), mp)
    PS("ps.niveaux_et_courbes", ps_courbes(a, d, w, h), mp)
    PS("ps.fusion_produit", ps_fusion(a, b, d, w, h, 0), mp)
    PS("ps.fusion_incrustation", ps_fusion(a, b, d, w, h, 1), mp)
    PS("ps.fusion_superposition", ps_fusion(a, b, d, w, h, 2), mp)
    PS("ps.rvb_cmjn_rvb", ps_cmjn(a, cm, d, w, h), mp)
    if (commencer("ps.lzw")) {
        t0 = sec(); k = ps_lzw_coder(a, n, z, 2 * n + 1024); k2 = k > 0 ? ps_lzw_decoder(z, k, d, n + 16) : -1; t0 = sec() - t0;
        crc = k > 0 ? ps_crc(z, k, 0) : 0;
        resultat("ps.lzw_coder_et_decoder", mp / t0, "Mpixels/s", crc ^ (k2 == n ? 0 : 0xBAD), t0 / (mp * 1e6) * 1e9);
        if (k2 != n || ps_crc(d, n, 0) != ps_crc(a, n, 0)) rate("ps.lzw", "LZW : l'image decodee differe de l'originale");
        finir("ps.lzw");
    }
    if (commencer("ps.packbits")) {
        t0 = sec(); k = ps_packbits_coder(a, n, z); k2 = ps_packbits_decoder(z, k, d, n + 16); t0 = sec() - t0;
        resultat("ps.packbits_coder_et_decoder", mp / t0, "Mpixels/s", ps_crc(z, k, 0) ^ (k2 == n ? 0 : 0xBAD), t0 / (mp * 1e6) * 1e9);
        if (k2 != n || ps_crc(d, n, 0) != ps_crc(a, n, 0)) rate("ps.packbits", "PackBits : l'image decodee differe de l'originale");
        finir("ps.packbits");
    }
    j_ligne("(decodage JPEG par QuickTime : pas encore)");
fin:
    if (a) DisposePtr((Ptr)a);
    if (b) DisposePtr((Ptr)b);
    if (c) DisposePtr((Ptr)c);
    if (d) DisposePtr((Ptr)d);
    if (cm) DisposePtr((Ptr)cm);
    if (z) DisposePtr((Ptr)z);
    if (f) DisposePtr((Ptr)f);
}

/* ------------------------------------------------------------------ 4. résumé, comparaison avec la fois d'avant */
typedef struct { char nom[56]; ul32 crc; } Ancien;
static void resume(void) {
    unsigned char *b = 0;
    long n = pf_lire(resultats_nom, &b), i = 0;
    Ancien *anc = (Ancien *)NewPtr(420 * (long)sizeof(Ancien));
    int na = 0, j, egaux = 0, diff = 0, nouveaux = 0, autre_version = 0;
    Texte t;
    {                                                      /* 0.18 : première ligne « version x.yy » */
        static const char v[] = "version " GV_VERSION;
        long k = 0;
        while (v[k] && k < n && b[k] == (unsigned char)v[k]) k++;
        if (n > 0 && (v[k] || (k < n && b[k] != '\r' && b[k] != '\n'))) autre_version = 1;   /* autre sonde : rien à comparer */
    }
    while (anc && !autre_version && n > 0 && i < n && na < 420) {           /* lignes « nom crc » */
        long d = i, k = 0;
        while (i < n && b[i] != ' ' && b[i] != '\r' && b[i] != '\n') i++;
        if (i - d > 0 && i - d < 56 && i < n && b[i] == ' ') {
            ul32 c = 0;
            for (k = 0; k < i - d; k++) anc[na].nom[k] = (char)b[d + k];
            anc[na].nom[k] = 0;
            i++;
            while (i < n && ((b[i] >= '0' && b[i] <= '9') || (b[i] >= 'a' && b[i] <= 'f'))) {
                c = (c << 4) | (ul32)(b[i] <= '9' ? b[i] - '0' : b[i] - 'a' + 10); i++;
            }
            anc[na].crc = c; na++;
        }
        while (i < n && b[i] != '\r' && b[i] != '\n') i++;
        while (i < n && (b[i] == '\r' || b[i] == '\n')) i++;
    }
    if (b) pf_free(b);
    t_init(&t, 200000);
    t_ligne(&t, "");
    t_ligne(&t, "RESUME (= : meme empreinte qu'au passage precedent ; different ; nouveau)");
    if (autre_version) t_ligne(&t, "(passage precedent fait par une autre version de la sonde : empreintes non comparees)");
    t_ligne(&t, "nom                                              valeur          unite         CRC       / avant");
    for (j = 0; j < nres; j++) {
        int k, trouve = -1;
        long l;
        for (k = 0; k < na; k++) if (egal(anc[k].nom, res[j].nom)) { trouve = k; break; }
        t_ajout(&t, res[j].nom); for (l = longueur(res[j].nom); l < 49; l++) t_ajout(&t, " ");
        if (longueur(res[j].nom) >= 49) t_ajout(&t, " ");                 /* 0.18 : jamais collé */
        { Texte v; t_init(&v, 40); t_reel(&v, res[j].valeur, res[j].valeur < 10 ? 4 : 2); t_ajout(&t, v.b);
          for (l = v.n; l < 16; l++) t_ajout(&t, " "); if (v.n >= 16) t_ajout(&t, " "); pf_free(v.b); }
        t_ajout(&t, res[j].unite); for (l = longueur(res[j].unite); l < 14; l++) t_ajout(&t, " ");
        if (longueur(res[j].unite) >= 14) t_ajout(&t, " ");
        t_hex8(&t, res[j].crc);
        if (trouve < 0) { t_ligne(&t, "  nouveau"); nouveaux++; }
        else if (anc[trouve].crc == res[j].crc) { t_ligne(&t, "  ="); egaux++; }
        else { t_ligne(&t, "  different"); diff++; }
    }
    t_ajout(&t, "Empreintes : "); t_entier(&t, egaux); t_ajout(&t, " egales, "); t_entier(&t, diff);
    t_ajout(&t, " differentes, "); t_entier(&t, nouveaux); t_ligne(&t, " nouvelles (par rapport au passage precedent)");
    t_ligne(&t, "");
    if (nrates == 0) t_ligne(&t, "ESSAIS SAUTES OU RATES : aucun");
    else {
        t_ligne(&t, "ESSAIS SAUTES OU RATES");
        for (j = 0; j < nrates; j++) { t_ajout(&t, "  "); t_ajout(&t, rates[j].nom); t_ajout(&t, " : "); t_ligne(&t, rates[j].raison); }
    }
    j_texte(&t);
    t.n = 0;                                              /* les empreintes, pour la fois suivante */
    t_ligne(&t, "version " GV_VERSION);
    for (j = 0; j < nres; j++) { t_ajout(&t, res[j].nom); t_ajout(&t, " "); t_hex8(&t, res[j].crc); t_ligne(&t, ""); }
    pf_ecrire(resultats_nom, t.b, t.n);
    pf_free(t.b);
    if (anc) DisposePtr((Ptr)anc);
}

/* r23 : plusieurs bancs à la suite dans le même lancement (enchaînement) : chacun repart de zéro */
static void repartir(void) {
    nsauter = 0; nres = 0; nrates = 0; numero = 0; total = 0; mhz = 0; abandon = 0; silence = 0;
}

#include "banc_graphique.inc"            /* 0.21 : banc graphique (choix 0), banc_graph_lancer */

/* ------------------------------------------------------------------ le banc */
int banc_sss_lancer(int est_complet, int altivec_present) {
    const Instr *liste;
    int ni = instr_liste(&liste), i;
    Texte t;
    repartir();
    graphique = 0; journal_prefixe = 16; resultats_nom = "GaiaVoyage banc resultats.txt";
    complet = est_complet;
    instr_altivec = altivec_present;
    limite = complet ? 120 : 30;
    instr_sauver();
    etat_lire();
    j_ouvrir();
    etalonner();
    t_init(&t, 4096);
    t_ajout(&t, "Gaia " GV_VERSION " - banc demande par le fil ShapeShiftShaver - passage ");
    t_entier(&t, journal_numero); t_ligne(&t, "");
    t_ajout(&t, "mode : "); t_ligne(&t, complet ? "complet (une dizaine de minutes)" : "rapide (une minute environ)");
    mac9_infos(&t);
    t_alignements(&t);
    t_ajout(&t, "base de temps : "); t_reel(&t, tbHz / 1.0e6, 3); t_ligne(&t, " MHz (mftb, etalonnee sur Microseconds)");
    t_ligne(&t, "Format : TEST nom valeur unite CRC=empreinte NS=nanosecondes par operation");
    t_ligne(&t, "Avant chaque essai : « en cours : nom » ; apres : « fini : nom duree ». Un essai qui plante ou gele");
    t_ligne(&t, "est saute au lancement suivant (GaiaVoyage banc etat.txt, dans le dossier du journal : le laisser en place).");
    t_ligne(&t, "NB : ns par instruction = boucle vide retranchee. Sur un vrai G4, le bdnz de la boucle d'essai est");
    t_ligne(&t, "replie (gratuit), pas celui de la boucle vide : les instructions d'un cycle y paraissent ~25 % plus");
    t_ligne(&t, "rapides. La frequence equivalente compte la boucle entiere, sans rien retrancher (0.17).");
    t_ligne(&t, "Empreintes comparees au passage precedent seulement s'il a ete fait par la meme version de la sonde.");
    if (nsauter) { t_ajout(&t, "Sautes cette fois (plantes avant) : "); t_entier(&t, nsauter); t_ligne(&t, ""); }
    t_ligne(&t, "");
    j_texte(&t);
    pf_free(t.b);
    garde_poser();
    total = ni + 10 + 12 + 25 + 18;
    bloc_a = (unsigned char *)NewPtr(65536 + 64); bloc_b = (unsigned char *)NewPtr(65536 + 64);
    if (bloc_a) for (i = 0; i < 65536; i++) bloc_a[i] = (unsigned char)(i * 7);
    if (bloc_b) for (i = 0; i < 65536; i++) bloc_b[i] = 0;                /* 0.17 : rien de non écrit */
    r_empreintes();
    /* 2. instructions */
    j_ligne("--- banc d'instructions (ns par instruction : meilleur de 5, boucle vide retranchee ; CRC sur 4096 tours)");
    for (i = 0; i < ni && !pf_interrompu(); i++) {
        if (liste[i].fam >= 3 && !instr_altivec) { rate(liste[i].nom, "pas d'AltiVec"); continue; }
        essai_instr(&liste[i]);
    }
    if (mhz > 0) resultat("cpu.frequence_equivalente", mhz, "MHz", 0x4D48, 1000.0 / mhz);
    /* appels système */
    j_ligne("--- appels systeme");
    menu = NewMenu(250, "\pGaia");
    h_vers = 0;
    if (bloc_a && bloc_b && !pf_interrompu()) {
        essai_sys("sys.BlockMoveData_16o", s_bmd16);
        essai_sys("sys.BlockMoveData_1Ko", s_bmd1k);
        essai_sys("sys.BlockMoveData_64Ko", s_bmd64k);
    }
    if (!pf_interrompu()) essai_sys("sys.NewHandle+DisposeHandle", s_handle);
    if (!pf_interrompu()) essai_sys("sys.Get1Resource+ReleaseResource", s_res);
    if (!pf_interrompu()) essai_sys("sys.GetFNum", s_fnum);
    if (!pf_interrompu()) {                       /* 0.18 : Geneva 9 (en 0.17 : la police du système, propre au disque) */
        GrafPtr port;
        short f0, s0, st0;
        GetPort(&port);
        f0 = port->txFont; s0 = port->txSize; st0 = port->txFace;
        TextFont(3); TextSize(9); TextFace(0);
        essai_sys("sys.TextWidth_Geneva_9", s_textwidth);
        TextFont(f0); TextSize(s0); TextFace((Style)st0);
    }
    if (!pf_interrompu() && cent_creer()) { essai_sys("sys.PBGetCatInfoSync_100_fichiers", s_catinfo); cent_effacer(); }
    if (menu && !pf_interrompu()) essai_sys("sys.InsertMenuItem+DeleteMenuItem", s_menu);
    if (!pf_interrompu()) essai_sys("sys.TickCount", s_tick);
    if (!pf_interrompu()) essai_sys("sys.Microseconds", s_micro);
    /* 3. robustesse */
    j_ligne("--- banc de robustesse");
    if (!pf_interrompu()) r_auto_ppc();
    if (!pf_interrompu()) r_68k();
    if (!pf_interrompu()) r_interruptions();
    if (!pf_interrompu()) r_fichiers();
    if (!pf_interrompu()) r_memoire();
    if (!pf_interrompu()) r_fils();
    if (!pf_interrompu()) r_fpu_extremes();
    if (!pf_interrompu()) r_vscr();
    if (!pf_interrompu()) r_quickdraw();
    if (!pf_interrompu()) r_son();
    if (!pf_interrompu()) r_horloges();
    if (!pf_interrompu()) r_photoshop();
    j_ligne("(Open Transport, TCP et UDP en boucle locale : pas encore)");
    /* 4. résumé */
    garde_oter();
    instr_finir();
    resume();
    mac9_effacer(resultats_nom);                               /* r27 : à la fin il ne reste que le journal */
    etat_ecrire("", 1);
    if (menu) DisposeMenu(menu);
    if (bloc_a) DisposePtr((Ptr)bloc_a);
    if (bloc_b) DisposePtr((Ptr)bloc_b);
    if (jref) { FSClose(jref); FlushVol(0, volSortie); jref = 0; }
    return 0;
}

/* 0.18 : le nom du journal de ce passage (« GaiaVoyage banc 3.txt »), pour le message de fin */
const char *banc_sss_journal(void) { return journal_nom; }

/* nettoyage de secours (appelé à la sortie de la sonde, quoi qu'il arrive) */
void banc_sss_nettoyer(void) {
    actif = 0;
    garde_oter();
    instr_finir();
    cent_effacer();
    if (jref) { FSClose(jref); jref = 0; }
}

/* r27 : pour le résumé du journal */
int banc_sss_rates(void) { return nrates; }
double banc_sss_mhz(void) { return dernier_mhz; }
