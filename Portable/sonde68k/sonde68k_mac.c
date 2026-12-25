/* Sonde 68k 1 — l'application 68k (68020 au moins, System 7.1 à Mac OS 9.2) : ORCHESTRE 005, 25 déc. 2026.
   Elle tourne partout où tourne du code 68k de Mac : Basilisk II, SSS avec et sans DR ou traduction directe, Classic,
   un vrai Mac. Un seul essai (bouton Lancer), un seul journal, au format de la sonde de SSS (compare.py le lit tel quel).
   Réutilise de Gaia : le journal, les volumes, l'identité de l'émulateur (../mac9/commun_mac9.c). */
#include "../mac9/commun_mac9.h"
#include "coeur68k.h"
#include "vitesse68k.h"
#include "fpu68k.h"

#define VERSION68 "5"
/* L'état : « en cours : » l'étape ou le groupe, et « saute : » ceux qui ont déjà planté (ils s'ajoutent d'un lancement à
   l'autre). Écrit dès le démarrage ; s'il est encore là au lancement suivant, ce qui était en cours a planté. */
#define ETAT "Sonde68k etat.txt"
#define LARG 460
#define HAUT 172

static WindowPtr w;
static ControlHandle bLancer, bQuitter;
static char ligne[2][160];             /* les deux lignes d'état */
static int arrete = 0;

/* ------------------------------------------------------------------ la fenêtre */
static void copier_texte(char *d, const char *s) { int i = 0; while (s[i] && i < 159) { d[i] = s[i]; i++; } d[i] = 0; }
static void ecrire_a(short y, const char *texte) {             /* une ligne, coupée au bord de la fenêtre */
    Str255 p;
    pascal_mac(texte, p);
    while (p[0] && StringWidth(p) > LARG - 32) p[0]--;
    MoveTo(16, y);
    DrawString(p);
}
static void etat_dessiner(void) {
    Rect r;
    int i;
    SetPort((GrafPtr)w);
    SetRect(&r, 0, 76, LARG, 124);
    EraseRect(&r);
    TextFont(0); TextSize(12);
    for (i = 0; i < 2; i++) { ecrire_a((short)(92 + 20 * i), ligne[i]); }
}
static void etat(const char *a, const char *b) {
    if (a) copier_texte(ligne[0], a);
    copier_texte(ligne[1], b ? b : "");
    etat_dessiner();
}
static void dessiner(void) {
    Rect b;
    SetPort((GrafPtr)w);
    EraseRect(&((GrafPtr)w)->portRect);
    TextFont(0); TextSize(12); TextFace(0);
    ecrire_a(26, "Ce processeur 68k calcule-t-il juste ? À quelle vitesse ?");
    ecrire_a(46, "Un seul essai, d'une à deux minutes au plus ; un seul journal.");
    etat_dessiner();
    DrawControls(w);
    if ((**bLancer).contrlVis) {
        b = (**bLancer).contrlRect;
        InsetRect(&b, -4, -4); PenSize(3, 3); FrameRoundRect(&b, 16, 16); PenNormal();
    }
}
/* un événement ; rend 1 (Lancer), 2 (Quitter ou Arrêter), 0 (rien) */
static int evenement(long attente) {
    EventRecord ev;
    if (!WaitNextEvent(everyEvent, &ev, attente, 0)) return 0;
    if (ev.what == updateEvt) {
        BeginUpdate((WindowPtr)ev.message);
        if ((WindowPtr)ev.message == w) dessiner();
        EndUpdate((WindowPtr)ev.message);
    } else if (ev.what == keyDown) {
        char k = (char)(ev.message & charCodeMask);
        if ((k == 0x0D || k == 0x03) && (**bLancer).contrlVis) return 1;
        if (k == 0x1B || ((ev.modifiers & cmdKey) && (k == '.' || k == 'q' || k == 'Q' || k == 'w' || k == 'W'))) return 2;
    } else if (ev.what == mouseDown) {
        WindowPtr ou;
        short part = FindWindow(ev.where, &ou);
        if (part == inSysWindow) SystemClick(&ev, ou);
        else if (ou != w) return 0;
        else if (part == inDrag) DragWindow(w, ev.where, &qd.screenBits.bounds);
        else if (part == inGoAway) { if (TrackGoAway(w, ev.where)) return 2; }
        else if (part == inContent) {
            ControlHandle c = 0;
            Point pt = ev.where;
            SetPort((GrafPtr)w);
            GlobalToLocal(&pt);
            if (FindControl(pt, w, &c) && c && TrackControl(c, pt, 0)) return c == bLancer ? 1 : 2;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ ce que le cœur demande */
static const char *nomGroupe = "";
static long faits, total;
void s68_sortie(const char *t, long n) { mac9_journal_ajouter(t, n); }
/* _HWPriv, sélecteur 9 (FlushCodeCacheRange) : seulement cette plage, les traductions du reste survivent ; sinon tout */
static short plage_neuve(void *p, long n) {
    register long d0 __asm__("d0") = 9;
    register void *a0 __asm__("a0") = p;
    register long a1 __asm__("a1") = n;
    __asm__ volatile (".short 0xA098" : "+d"(d0), "+a"(a0), "+a"(a1) : : "d1", "d2", "cc", "memory");
    return (short)d0;
}
static int hwpriv = 0;                  /* _HWPriv existe */
void s68_code_neuf(void *p, long n) { if (!hwpriv || plage_neuve(p, n) != noErr) FlushCodeCache(); }
u32 s68_us(void) { return (u32)mac9_us(); }
int s68_arret(void) {
    Texte t;
    t_init(&t, 120);
    t_ajout(&t, "Groupe "); t_ajout(&t, nomGroupe); t_ajout(&t, " : "); t_entier(&t, faits); t_ajout(&t, " cas sur "); t_entier(&t, total);
    etat(0, t.b);
    pf_free(t.b);
    faits += 128;
    if (evenement(0) == 2) arrete = 1;
    return arrete;
}

/* ------------------------------------------------------------------ l'état */
static char sautes[200] = "";          /* « groupe,groupe, » */
static int contient(const char *liste, const char *nom) {
    int i, j;
    for (i = 0; liste[i]; ) {
        for (j = 0; nom[j] && liste[i + j] == nom[j]; j++) ;
        if (!nom[j] && liste[i + j] == ',') return 1;
        while (liste[i] && liste[i] != ',') i++;
        if (liste[i]) i++;
    }
    return 0;
}
static void sauter(const char *nom) {
    int n = 0;
    if (!nom[0] || contient(sautes, nom)) return;
    while (sautes[n]) n++;
    while (*nom && n < 198) sautes[n++] = *nom++;
    sautes[n++] = ','; sautes[n] = 0;
}
static void en_cours(const char *quoi) {
    Texte t;
    t_init(&t, 400);
    { char m[24]; mac9_machine(m); t_ajout(&t, "machine : "); t_ligne(&t, m); }
    t_ajout(&t, "en cours : "); t_ligne(&t, quoi);
    if (sautes[0]) { t_ajout(&t, "saute : "); t_ligne(&t, sautes); }
    pf_ecrire(ETAT, t.b, t.n);
    pf_free(t.b);
}
/* l'état du lancement précédent ; « plante » : ce qui était en cours (vide : fin normale) */
static void etat_relire(char *plante, int max) {
    unsigned char *b = 0;
    long n = pf_lire(ETAT, &b), i = 0;
    int mien = 0;                      /* sonde 5 : le dossier partagé sert à plusieurs émulateurs : l'arrêt d'un autre n'est pas le nôtre */
    char nom[24];
    plante[0] = 0;
    mac9_machine(nom);
    while (b && i < n) {
        char l[220];
        int k = 0, j;
        while (i < n && b[i] >= 32) { if (k < 219) l[k++] = (char)b[i]; i++; }
        while (i < n && b[i] < 32) i++;
        l[k] = 0;
        if (k > 10 && l[0] == 'm' && l[8] == ':') { for (j = 0; nom[j] && l[10 + j] == nom[j]; j++) ; mien = !nom[j] && !l[10 + j]; }
        else if (k > 11 && l[0] == 'e' && l[9] == ':') { for (j = 0; j < max - 1 && l[11 + j]; j++) plante[j] = l[11 + j]; plante[j] = 0; }
        else if (k > 8 && l[0] == 's' && l[6] == ':') { for (j = 0; j < 199 && l[8 + j]; j++) sautes[j] = l[8 + j]; sautes[j] = 0; }
    }
    if (b) pf_free(b);
    if (!mien) plante[0] = sautes[0] = 0;
}

/* ------------------------------------------------------------------ les vitesses */
static void mesurer(const Vitesse *l, int n, const char *unite) {
    int i, r;
    Texte t;
    t_init(&t, 400);
    for (i = 0; i < n && !arrete; i++) {
        u32 tours = 1000, s = 0, juste = l[i].f(1000), t0, meilleur = 0xffffffffu;
        etat("Vitesses…", l[i].nom);
        for (;;) {                                                       /* combien de tours pour un quart de seconde ? */
            t0 = s68_us(); l[i].f(tours); s = s68_us() - t0;
            if (s >= 20000 || tours > 200000000u) break;
            tours *= s < 2000 ? 8 : 2;
        }
        tours = (u32)((double)tours * 250000.0 / (double)(s ? s : 1));
        for (r = 0; r < 3; r++) { t0 = s68_us(); l[i].f(tours); s = s68_us() - t0; if (s && s < meilleur) meilleur = s; }
        t_ajout(&t, "bm "); t_ajout(&t, l[i].nom); t_ajout(&t, " ");
        t_reel(&t, (double)l[i].instr * (double)tours / (double)meilleur, 1); t_ajout(&t, unite);
        if (l[i].octets) { t_ajout(&t, " "); t_reel(&t, (double)l[i].octets * (double)tours / (double)meilleur, 1); t_ajout(&t, " Mo/s"); }
        t_ajout(&t, !l[i].attendu ? "" : juste == l[i].attendu ? " juste" : " FAUX"); t_ajout(&t, " ; "); t_ligne(&t, l[i].quoi);
        mac9_journal_ajouter(t.b, t.n);
        t.n = 0;
        if (evenement(0) == 2) arrete = 1;
    }
    pf_free(t.b);
}
static void vitesses(void) {
    const Vitesse *l;
    int n = v68_liste(&l);
    unsigned char *m = (unsigned char *)pf_alloc(65536 + 16);
    if (!m) return;
    v68_preparer((unsigned char *)(((unsigned long)m + 15) & ~15ul));
    mesurer(l, n, " MIPS");
    pf_free(m);
}

/* ------------------------------------------------------------------ le coprocesseur (sonde 3, demande d'Alex du 25 déc.)
   Toujours une réponse au journal, « # FPU 68k : … ». Gestalt dit non : rien n'est essayé. Il dit oui : une seule addition,
   sous notre vecteur 11 (instruction 0xF... inconnue) ; elle passe : vitesse, précision, puis les cas du groupe « fpu ». */
#define ETAPE_FPU "coprocesseur"
static const char *fpu_dit = "";                                         /* pour la fenêtre, à la fin */
static void fpu_chercher(Texte *t) {
    static const char *const PUCE[4] = {"?", "68881", "68882", "celui du 68040"};
    long v = 0;
    OSErr err = Gestalt(0x66707520 /* 'fpu ' */, &v);
    t_ajout(t, "# FPU 68k : ");
    if (err != noErr || v <= 0) {
        fpu_dit = "Coprocesseur 68k : absent, rien d'essayé.";
        t_ajout(t, "ABSENT (Gestalt 'fpu ' ");
        if (err != noErr) t_ajout(t, "inconnu"); else t_ajout(t, "= 0");
        t_ligne(t, ") ; rien d'essaye");
        return;
    }
    t_ajout(t, "annonce ("); t_ajout(t, v < 4 ? PUCE[v] : PUCE[0]); t_ajout(t, ", Gestalt 'fpu ' = "); t_entier(t, v); t_ajout(t, ") ; ");
    if (contient(sautes, ETAPE_FPU)) {
        fpu_dit = "Coprocesseur 68k : a planté la dernière fois, sauté.";
        t_ligne(t, "A PLANTE au lancement precedent ; rien d'essaye");
        return;
    }
    en_cours(ETAPE_FPU);
    s68_fpu = f68_utilisable();
    fpu_dit = s68_fpu ? "Coprocesseur 68k : présent, utilisable, essayé." : "Coprocesseur 68k : annoncé mais INUTILISABLE.";
    t_ligne(t, s68_fpu ? "UTILISABLE (2+2+2 = 6)" : "INUTILISABLE (exception, ou addition fausse : annonce a tort, ou emule par une extension) ; rien d'essaye");
}
static void fpu_mesurer(void) {
    const Vitesse *l;
    int n, i;
    Texte t;
    if (!s68_fpu) return;
    en_cours(ETAPE_FPU);
    n = f68_liste(&l);
    mesurer(l, n, " Mop/s");
    if (arrete) return;
    t_init(&t, 600);
    n = f68_bits();
    t_ajout(&t, "# FPU 68k precision : mantisse de "); t_entier(&t, n); t_ligne(&t, n == 64 ? " bits (juste)" : " bits (FAUX : 64 sur la vraie puce)");
    t_ajout(&t, "# FPU 68k fonctions en 0,75, erreur en derniers bits :");
    for (i = 0; i < f68_fonctions(); i++) {
        long m;
        const char *nom = f68_fonction(i, &m);
        t_ajout(&t, i ? ", " : " "); t_ajout(&t, nom); t_ajout(&t, " "); t_entier(&t, (m + 500) / 1000);
    }
    t_ligne(&t, "");
    mac9_journal_ajouter(t.b, t.n);
    pf_free(t.b);
}

/* ------------------------------------------------------------------ programme */
static void ligne_gestalt(Texte *t) {
    static const struct { long s; const char *nom; } S[] = {{0x70726F63, "proc"}, {0x63707574, "cput"}, {0x73797361, "sysa"}, {0x6D616368, "mach"},
        {0x73797376, "sysv"}, {0x66707520, "fpu"}, {0x6D6D7520, "mmu"}, {0x766D2020, "vm"}, {0x62626F78, "bbox"}};
    static const char h[] = "0123456789abcdef";
    int i, k;
    t_ajout(t, "# gestalt");
    for (i = 0; i < (int)(sizeof S / sizeof S[0]); i++) {
        long v = 0;
        char x[10];
        if (Gestalt(S[i].s, &v) != noErr) continue;
        t_ajout(t, " "); t_ajout(t, S[i].nom); t_ajout(t, "=");
        for (k = 0; k < 8; k++) x[k] = h[v >> (28 - 4 * k) & 15];
        x[8] = 0;
        t_ajout(t, x);
    }
    t_ligne(t, "");
}
static int fini(const char *a, const char *b) {                              /* un dernier mot, puis Quitter */
    mac9_effacer(ETAT);
    HideControl(bLancer);
    InvalRect(&((GrafPtr)w)->portRect);
    etat(a, b);
    while (evenement(30) != 2) ;
    return 0;
}

int main(void) {
    Rect r;
    Handle h;
    const S68Groupe *g;
    unsigned char *memoire;
    long v = 0, instables = 0, pileBasse;
    int k, i, e;
    char plante[60];
    Texte t;
    volatile long *StkLowPt = (volatile long *)0x110;
    __asm__ volatile ("" : "+a"(StkLowPt));
    mac9_demarrer();
    mac9_prefixe = "68k";              /* avant l'état : il fait partie du nom de la machine */
    etat_relire(plante, sizeof plante);
    en_cours("demarrage, la fenetre");
    SetRect(&r, 0, 0, LARG, HAUT);
    OffsetRect(&r, (short)((qd.screenBits.bounds.right - LARG) / 2), (short)((qd.screenBits.bounds.bottom - HAUT) / 3));
    w = NewWindow(0, &r, "\pSonde 68k " VERSION68, true, noGrowDocProc, (WindowPtr)-1L, true, 0);
    if (!w) return 1;
    SetPort((GrafPtr)w);
    SetRect(&r, LARG - 16 - 90, HAUT - 36, LARG - 16, HAUT - 16);
    bLancer = NewControl(w, &r, "\pLancer", true, 0, 0, 1, pushButProc, 1);
    SetRect(&r, LARG - 16 - 90 - 14 - 90, HAUT - 36, LARG - 16 - 90 - 14, HAUT - 16);
    bQuitter = NewControl(w, &r, "\pQuitter", true, 0, 0, 1, pushButProc, 2);
    InitCursor();
    if (Gestalt(0x70726F63 /* 'proc' */, &v) != noErr || v < 3) return fini("Il faut un processeur 68020 au moins.", 0);
    hwpriv = GetOSTrapAddress(0xA098) != GetToolTrapAddress(0xA89F);     /* A89F : « trap absent » */
    h = Get1Resource('GV68', 128);
    memoire = (unsigned char *)pf_alloc(S68_MEMOIRE);
    if (!h || !memoire) return fini("Pas assez de mémoire (il faut 1 500 Ko).", 0);
    HLock(h);
    total = s68_ouvrir((const u8 *)*h, GetHandleSize(h), memoire);
    if (total <= 0) return fini("Les cas d'essai de l'application sont abîmés.", "La copier de nouveau.");
    k = s68_groupes(&g);
    for (i = 0; i < k; i++) {                                             /* un groupe a planté : il sera sauté, avec les précédents */
        const char *a = g[i].nom, *b = plante;
        while (*a && *a == *b) { a++; b++; }
        if (!*a && !*b) sauter(plante);
    }
    if (plante[0] == ETAPE_FPU[0] && plante[1] == ETAPE_FPU[1] && plante[2] == ETAPE_FPU[2]) sauter(plante);
    t_init(&t, 1500);
    if (plante[0]) {
        t_ajout(&t, "La dernière fois : arrêt brutal pendant « "); t_ajout(&t, plante); t_ajout(&t, " ».");
        etat(t.b, sautes[0] ? "Ce qui a déjà planté sera sauté." : 0);
    } else etat("Le journal ira dans le dossier debug du volume Unix,", "ou à côté de l'application.");
    en_cours("demarrage, attente de Lancer");
    for (e = 0; !e; ) e = evenement(30);
    if (e == 2) { mac9_effacer(ETAT); return 0; }
    en_cours("debut du journal");
    HideControl(bLancer);
    SetControlTitle(bQuitter, "\pArr\x90ter");
    InvalRect(&((GrafPtr)w)->portRect);
    mac9_journal_nommer(0);
    t.n = 0;
    t_ligne(&t, "# ShapeShift Probe 68k " VERSION68 ".0");
    t_ligne(&t, "# Sonde 68k " VERSION68 " (Gaia " GV_VERSION "), Espace Lollini ; se compare avec compare.py (Portable/sonde68k)");
    mac9_entete(&t);
    ligne_gestalt(&t);
    fpu_chercher(&t);
    t_ajout(&t, "# caches : "); t_ligne(&t, hwpriv ? "FlushCodeCacheRange, sinon FlushCodeCache" : "FlushCodeCache");
    t_ajout(&t, "# start cases="); t_entier(&t, total); t_ajout(&t, " crc=");
    { char x[9]; u32 c = s68_crc(); for (i = 0; i < 8; i++) x[i] = "0123456789abcdef"[c >> (28 - 4 * i) & 15]; x[8] = 0; t_ajout(&t, x); }
    t_ajout(&t, " passages="); t_entier(&t, 2 + S68_CHAUD); t_ligne(&t, "");
    if (plante[0]) { t_ajout(&t, "# ARRET BRUTAL au lancement precedent, pendant : "); t_ligne(&t, plante); }
    if (sautes[0]) { t_ajout(&t, "# groupes sautes (ils ont plante) : "); t_ligne(&t, sautes); }
    mac9_journal_ajouter(t.b, t.n);
    en_cours("vitesses");
    vitesses();
    if (!arrete) fpu_mesurer();
    for (i = 0; i < k && !arrete; i++) {
        long x;
        if (contient(sautes, g[i].nom)) { faits += (long)g[i].nombre; continue; }
        nomGroupe = g[i].nom;
        etat("Les cas…", nomGroupe);
        en_cours(nomGroupe);
        /* pendant les cas, A7 est dans un bloc à nous : le système, qui 60 fois par seconde vérifie que la pile ne touche
           pas la zone d'application, y verrait un débordement ; StkLowPt = 0 l'en dispense (comme le Thread Manager) */
        pileBasse = *StkLowPt; *StkLowPt = 0;
        x = s68_groupe(i);
        *StkLowPt = pileBasse;
        if (x > 0) instables += x;
    }
    t.n = 0;
    t_ajout(&t, "# instables="); t_entier(&t, instables); t_ligne(&t, arrete ? " ; ARRETE par l'utilisateur" : "");
    t_ligne(&t, "# done");
    mac9_journal_ajouter(t.b, t.n);
    t.n = 0;
    t_ajout(&t, arrete ? "Arrêté. Journal : " : "Fini. Journal : "); t_ajout(&t, mac9_journal);
    SetControlTitle(bQuitter, "\pQuitter");
    fini(t.b, instables ? "Des cas donnent des résultats qui changent : voir le journal." : arrete ? "" : fpu_dit);
    return 0;
}
