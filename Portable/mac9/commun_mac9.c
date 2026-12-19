/* GaiaVoyage — Mac OS 9 : ce que le banc d'essai et la sonde partagent (voir commun_mac9.h). */
#include "commun_mac9.h"

#define SEL_PCLK 0x70636C6BL      /* 'pclk' : fréquence du processeur (Hz) */
#define SEL_PPCF 0x70706366L      /* 'ppcf' : particularités du PowerPC ; bit 4 = AltiVec */
#define SEL_CPUT 0x63707574L      /* 'cput' : type de processeur */
#define SEL_RAM  0x72616D20L      /* 'ram ' : mémoire physique */
#define SEL_SYSV 0x73797376L      /* 'sysv' : version du système */
#define SEL_MACH 0x6D616368L      /* 'mach' : type de machine */
#define NOMS_MACHINES (-16395)    /* liste des noms de machines (ressource du système) */

/* ------------------------------------------------------------------ démarrage */
short volApp = 0;
long dirApp = 0;
int altivec = 0;
long typeProcesseur = 0;

void mac9_demarrer(void) {
    long v;
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0);
    InitCursor();
    MaxApplZone();
    {                                                         /* où est l'application : le journal ira à côté */
        ProcessSerialNumber psn;
        ProcessInfoRec pi;
        FSSpec app;
        psn.highLongOfPSN = 0; psn.lowLongOfPSN = kCurrentProcess;
        pi.processInfoLength = sizeof(pi); pi.processName = 0; pi.processAppSpec = &app;
        if (GetProcessInformation(&psn, &pi) == noErr) { volApp = app.vRefNum; dirApp = app.parID; }
    }
    if (Gestalt(SEL_PPCF, &v) == noErr) altivec = (int)((v >> 4) & 1);
    if (Gestalt(SEL_CPUT, &v) == noErr) typeProcesseur = v;
}

const char *pf_nom(void) { return "Mac OS 9 (PowerPC)"; }

/* ------------------------------------------------------------------ UTF-8 -> MacRoman */
static unsigned char macroman(unsigned long c) {
    static const unsigned short de[] = { 0xE9, 0xE8, 0xEA, 0xEB, 0xE0, 0xE2, 0xE4, 0xEE, 0xEF, 0xF4, 0xF6, 0xF9,
        0xFB, 0xFC, 0xE7, 0xC9, 0xC8, 0xCA, 0xC0, 0xC2, 0xC7, 0xCE, 0xD4, 0xDB, 0x153, 0x152, 0xAB, 0xBB, 0x2014,
        0x2013, 0x2026, 0x2019, 0x2018, 0x201C, 0x201D, 0xB0, 0xB7, 0xB5, 0xB1, 0x2264, 0x2265, 0xA0, 0xD7, 0xB2, 0xB3 };
    static const unsigned char vers[] = { 0x8E, 0x8F, 0x90, 0x91, 0x88, 0x89, 0x8A, 0x94, 0x95, 0x99, 0x9A, 0x9D,
        0x9E, 0x9F, 0x8D, 0x83, 0xE9, 0xE6, 0xCB, 0xE5, 0x82, 0xEB, 0xEF, 0xF3, 0xCF, 0xCE, 0xC7, 0xC8, 0xD1,
        0xD0, 0xC9, 0xD5, 0xD4, 0xD2, 0xD3, 0xA1, 0xE1, 0xB5, 0xB1, 0xB2, 0xB3, 0xCA, 'x', '2', '3' };
    int i;
    if (c < 0x80) return (unsigned char)c;
    for (i = 0; i < (int)sizeof(vers); i++) if (de[i] == c) return vers[i];
    return '?';
}
/* convertit n octets UTF-8 ; fins de ligne \n -> \r si cr ; renvoie la longueur écrite */
static long vers_mac(const char *s, long n, char *d, int cr) {
    long i = 0, k = 0;
    while (i < n) {
        unsigned long c = (unsigned char)s[i];
        int l = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (l == 2 && i + 1 < n) c = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
        else if (l == 3 && i + 2 < n) c = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
        else if (l == 4) c = '?';
        i += l;
        d[k++] = (char)(cr && c == '\n' ? '\r' : macroman(c));
    }
    return k;
}
/* 0.13 : UTF-8 -> ASCII pur, pour le journal (aucun conflit d'encodage, où qu'on le lise) : lettres sans accent,
   guillemets droits, tiret simple ; fins de ligne \n -> \r si cr ; renvoie la longueur écrite (au plus 4 n) */
static const char *ascii_de(unsigned long c) {
    switch (c) {
    case 0xE0: case 0xE1: case 0xE2: case 0xE4: return "a";
    case 0xE8: case 0xE9: case 0xEA: case 0xEB: return "e";
    case 0xEC: case 0xED: case 0xEE: case 0xEF: return "i";
    case 0xF2: case 0xF3: case 0xF4: case 0xF6: return "o";
    case 0xF9: case 0xFA: case 0xFB: case 0xFC: return "u";
    case 0xE7: return "c";
    case 0xC0: case 0xC1: case 0xC2: case 0xC4: return "A";
    case 0xC8: case 0xC9: case 0xCA: case 0xCB: return "E";
    case 0xCE: case 0xCF: return "I";
    case 0xD4: case 0xD6: return "O";
    case 0xD9: case 0xDB: case 0xDC: return "U";
    case 0xC7: return "C";
    case 0x153: return "oe";
    case 0x152: return "OE";
    case 0xAB: case 0xBB: case 0x201C: case 0x201D: return "\"";
    case 0x2018: case 0x2019: return "'";
    case 0x2013: case 0x2014: return "-";
    case 0x2026: return "...";
    case 0xA0: case 0x202F: case 0x2009: return " ";
    case 0xD7: return "x";
    case 0xB0: return " deg";
    case 0xB7: return ".";
    case 0xB5: return "u";
    case 0xB1: return "+/-";
    case 0x2264: return "<=";
    case 0x2265: return ">=";
    case 0xB2: return "2";
    case 0xB3: return "3";
    }
    return "?";
}
static long vers_ascii(const char *s, long n, char *d, int cr) {
    long i = 0, k = 0;
    int ouvert = 0;                                           /* « suivi d'une espace : "texte" sans les espaces */
    while (i < n) {
        unsigned long c = (unsigned char)s[i];
        int l = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (l == 2 && i + 1 < n) c = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
        else if (l == 3 && i + 2 < n) c = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
        else if (l == 4) c = 0x3F;
        i += l;
        if (ouvert && (c == ' ' || c == 0xA0 || c == 0x202F)) { ouvert = 0; continue; }
        ouvert = 0;
        if (c == 0xBB && k > 0 && d[k - 1] == ' ') k--;
        if (c < 0x80) d[k++] = (char)(cr && c == '\n' ? '\r' : c);
        else { const char *a = ascii_de(c); while (*a) d[k++] = *a++; }
        if (c == 0xAB) ouvert = 1;
    }
    return k;
}
long pf_ascii(const char *s, long n, char *d) { return vers_ascii(s, n, d, 1); }   /* 0.17 : pour le banc */
void pascal_mac(const char *s, Str255 p) {              /* UTF-8 -> chaîne Pascal MacRoman */
    long n = 0;
    while (s[n] && n < 250) n++;
    p[0] = (unsigned char)vers_mac(s, n, (char *)p + 1, 0);
}

/* ------------------------------------------------------------------ mémoire, horloge, fichiers */
void *pf_alloc(unsigned long n) { return (void *)NewPtr((Size)n); }
void pf_free(void *p) { if (p) DisposePtr((Ptr)p); }
/* horloge : Microseconds (InterfaceLib), déclarée ici : les en-têtes libres de Retro68 ne l'ont pas */
typedef struct { unsigned long hi, lo; } Micro64;
extern pascal void Microseconds(Micro64 *t);
double pf_secondes(void) {
    Micro64 w;
    Microseconds(&w);
    return ((double)w.hi * 4294967296.0 + (double)w.lo) * 1.0e-6;
}

long pf_lire(const char *nom, unsigned char **d) {
    FSSpec s;
    Str255 pn;
    short ref;
    long n;
    OSErr e;
    pascal_mac(nom, pn);
    if (FSMakeFSSpec(volApp, dirApp, pn, &s) != noErr) return -1;
    if (FSpOpenDF(&s, fsRdPerm, &ref) != noErr) return -1;
    GetEOF(ref, &n);
    *d = (unsigned char *)NewPtr(n);
    if (!*d) { FSClose(ref); return -1; }
    e = FSRead(ref, &n, (Ptr)*d);
    FSClose(ref);
    return e == noErr ? n : -1;
}

/* r23 : le catalogue réduit n'est plus dans l'application : c'est l'entrée « petit » (format petit-1) du jeu de
   données TEST.dataset, posé à côté d'elle (conteneur GVDS, disposition en tête de Outils/faire_dataset.py :
   petit-boutiste, lu ici octet par octet). L'en-tête, la table et l'entrée sont contrôlés par leur CRC-32, et la
   taille du fichier par celle que dit l'en-tête (téléchargement incomplet).
   Rend la taille, ou : -1 fichier absent ; -2 pas un jeu de données, abîmé ou incomplet ; -3 pas d'entrée « petit » ;
   -4 mémoire insuffisante. */
static unsigned long le32(const unsigned char *b) {
    return (unsigned long)b[0] | ((unsigned long)b[1] << 8) | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
}
static unsigned long crc32_suite(unsigned long c, const unsigned char *p, long n) {
    static unsigned long table[256];
    if (!table[1]) {
        unsigned long i, v;
        int k;
        for (i = 0; i < 256; i++) {
            v = i;
            for (k = 0; k < 8; k++) v = (v & 1) ? 0xEDB88320UL ^ (v >> 1) : v >> 1;
            table[i] = v;
        }
    }
    c = ~c & 0xFFFFFFFFUL;
    while (n-- > 0) c = table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return ~c & 0xFFFFFFFFUL;
}
static int nom_est(const unsigned char *b, const char *s) {       /* champ ASCII complété par des zéros */
    while (*s) if (*b++ != (unsigned char)*s++) return 0;
    return *b == 0;
}
long pf_lire_integre(unsigned char **d) {
    FSSpec s;
    Str255 pn;
    short ref;
    unsigned char e[64], *t = 0;
    long n, fin = 0, taille = -3;
    unsigned long nb, crc, i;
    *d = 0;
    pascal_mac("TEST.dataset", pn);
    if (FSMakeFSSpec(volApp, dirApp, pn, &s) != noErr) return -1;
    if (FSpOpenDF(&s, fsRdPerm, &ref) != noErr) return -1;
    GetEOF(ref, &fin);
    n = 64;
    if (FSRead(ref, &n, (Ptr)e) != noErr || n != 64 || e[0] != 'G' || e[1] != 'V' || e[2] != 'D' || e[3] != 'S'
        || le32(e + 4) != 1) { FSClose(ref); return -2; }
    nb = le32(e + 8);
    if (nb == 0 || nb > 64 || le32(e + 52) != 0 || le32(e + 48) != (unsigned long)fin) { FSClose(ref); return -2; }
    t = (unsigned char *)NewPtr((Size)(64 * nb));
    if (!t) { FSClose(ref); return -4; }
    n = (long)(64 * nb);
    crc = le32(e + 56);
    e[56] = e[57] = e[58] = e[59] = 0;
    if (FSRead(ref, &n, (Ptr)t) != noErr || n != (long)(64 * nb)
        || crc32_suite(crc32_suite(0, e, 64), t, (long)(64 * nb)) != crc) { DisposePtr((Ptr)t); FSClose(ref); return -2; }
    for (i = 0; i < nb; i++) {
        const unsigned char *x = t + 64 * i;
        unsigned long pos, tl;
        if (!nom_est(x, "petit") || !nom_est(x + 24, "petit-1")) continue;
        pos = le32(x + 40); tl = le32(x + 48);
        if (le32(x + 44) != 0 || le32(x + 52) != 0 || tl == 0 || pos > (unsigned long)fin || tl > (unsigned long)fin - pos) { taille = -2; break; }
        *d = (unsigned char *)NewPtr((Size)tl);
        if (!*d) { taille = -4; break; }
        n = (long)tl;
        if (SetFPos(ref, fsFromStart, (long)pos) != noErr || FSRead(ref, &n, (Ptr)*d) != noErr || n != (long)tl
            || crc32_suite(0, *d, (long)tl) != le32(x + 56)) { DisposePtr((Ptr)*d); *d = 0; taille = -2; }
        else taille = (long)tl;
        break;
    }
    DisposePtr((Ptr)t);
    FSClose(ref);
    return taille;
}

/* ------------------------------------------------------------------ r23 : le journal du lancement
   « Gaia-r23-AAMMJJHHMMSS.txt » (demande d'Alex : un seul journal, tous les essais à la suite). */
char mac9_journal[32] = "";
static long section_debut = -1;       /* où commence la partie que pf_ecrire récrit en entier (-1 : à la fin du fichier) */
static int memes(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
void mac9_journal_nommer(const char *repris) {
    int k = 0;
    if (repris && repris[0]) { while (repris[k] && k < 31) { mac9_journal[k] = repris[k]; k++; } }
    else {
        static const char debut[] = "Gaia-" GV_VERSION "-";
        unsigned long sec;
        DateTimeRec dt;
        int v[6], i;
        GetDateTime(&sec);
        SecondsToDate(sec, &dt);
        v[0] = dt.year % 100; v[1] = dt.month; v[2] = dt.day; v[3] = dt.hour; v[4] = dt.minute; v[5] = dt.second;
        while (debut[k]) { mac9_journal[k] = debut[k]; k++; }
        for (i = 0; i < 6; i++) { mac9_journal[k++] = (char)('0' + (v[i] / 10) % 10); mac9_journal[k++] = (char)('0' + v[i] % 10); }
        mac9_journal[k++] = '.'; mac9_journal[k++] = 't'; mac9_journal[k++] = 'x'; mac9_journal[k++] = 't';
    }
    mac9_journal[k] = 0;
    section_debut = -1;
}
static OSErr journal_ouvrir(short *ref) {                     /* créé s'il n'existe pas */
    FSSpec s;
    Str255 pn;
    OSErr e;
    pascal_mac(mac9_journal, pn);
    e = FSMakeFSSpec(volApp, dirApp, pn, &s);
    if (e == fnfErr) e = FSpCreate(&s, 'ttxt', 'TEXT', -1);
    if (e != noErr) return e;
    return FSpOpenDF(&s, fsRdWrPerm, ref);
}
void mac9_journal_ajouter(const char *t, long n) {
    short ref;
    char *b;
    long k;
    if (!mac9_journal[0] || journal_ouvrir(&ref) != noErr) return;
    b = NewPtr(4 * n + 16);
    if (b) {
        k = vers_ascii(t, n, b, 1);
        SetFPos(ref, fsFromLEOF, 0);
        FSWrite(ref, &k, b);
        DisposePtr(b);
    }
    section_debut = -1;                                       /* la partie suivante commencera à la fin du fichier */
    FSClose(ref);
    FlushVol(0, volApp);
}

int pf_ecrire(const char *nom, const char *t, long n) {        /* 0.13 : texte ASCII pur, retours CR */
    FSSpec s;
    Str255 pn;
    short ref;
    OSErr e;
    long k;
    char *b;
    /* r23 : le journal de l'animation et de « performance max » est une partie du journal du lancement : récrite
       en entier à chaque fois, à partir de l'endroit où elle commence */
    int partie = mac9_journal[0] && memes(nom, "GaiaVoyage journal.txt");
    if (partie) {
        if (journal_ouvrir(&ref) != noErr) return 1;
        if (section_debut < 0) GetEOF(ref, &section_debut);
    } else {
        pascal_mac(nom, pn);
        e = FSMakeFSSpec(volApp, dirApp, pn, &s);
        if (e == fnfErr) e = FSpCreate(&s, 'ttxt', 'TEXT', -1);
        if (e != noErr) return 1;
        if (FSpOpenDF(&s, fsRdWrPerm, &ref) != noErr) return 1;
    }
    b = NewPtr(4 * n + 16);
    if (!b) { FSClose(ref); return 1; }
    k = vers_ascii(t, n, b, 1);
    if (partie) {
        SetFPos(ref, fsFromStart, section_debut);
        FSWrite(ref, &k, b);
        SetEOF(ref, section_debut + k);
    } else {
        SetEOF(ref, 0);
        SetFPos(ref, fsFromStart, 0);
        FSWrite(ref, &k, b);
    }
    FSClose(ref);
    DisposePtr(b);
    FlushVol(0, volApp);                          /* sur le disque tout de suite : si la machine plante ensuite */
    return 0;
}

/* ------------------------------------------------------------------ description de la machine */
static void t_pascal(Texte *t, const unsigned char *p) {     /* chaîne Pascal MacRoman (ASCII seulement) */
    char s[256];
    int i, n = p[0];
    for (i = 0; i < n; i++) s[i] = (char)(p[i + 1] < 0x80 ? p[i + 1] : '?');
    s[n] = 0;
    t_ajout(t, s);
}
void mac9_infos(Texte *t) {
    long v;
    Str255 s;
    GDHandle gd;
    if (Gestalt(SEL_SYSV, &v) == noErr) {
        t_ajout(t, "Système : Mac OS "); t_entier(t, (v >> 8) & 0xFF); t_ajout(t, ".");
        t_entier(t, (v >> 4) & 0xF); t_ajout(t, "."); t_entier(t, v & 0xF); t_ajout(t, "\n");
    }
    if (Gestalt(SEL_MACH, &v) == noErr) {
        GetIndString(s, NOMS_MACHINES, (short)v);
        t_ajout(t, "Machine : ");
        if (s[0]) t_pascal(t, s); else t_ajout(t, "?");
        t_ajout(t, " (type "); t_entier(t, v); t_ligne(t, ")");
    }
    if (Gestalt(SEL_CPUT, &v) == noErr) {
        const char *n = "PowerPC";
        switch (v) {
            case 0x101: n = "PowerPC 601"; break;        case 0x103: n = "PowerPC 603"; break;
            case 0x104: n = "PowerPC 604"; break;        case 0x106: n = "PowerPC 603e"; break;
            case 0x107: n = "PowerPC 603ev"; break;      case 0x108: n = "PowerPC 750 (G3)"; break;
            case 0x109: n = "PowerPC 604e"; break;       case 0x10A: n = "PowerPC 604ev"; break;
            case 0x10C: n = "PowerPC 7400 (G4)"; break;  case 0x10D: n = "PowerPC 7410 (G4)"; break;
            case 0x110: n = "PowerPC 7450 (G4)"; break;  case 0x111: n = "PowerPC 7455 (G4)"; break;
            case 0x112: n = "PowerPC 7447 (G4)"; break;  case 0x139: n = "PowerPC 970 (G5)"; break;
            case 0x113: n = "PowerPC 7447A (G4)"; break;   /* 0.14 : code lu sur le Mac mini G4 1,5 GHz d'Alex */
        }
        t_ajout(t, "Processeur : "); t_ajout(t, n); t_ajout(t, " (code 0x");
        { char h[8]; int k; for (k = 0; k < 3; k++) h[k] = "0123456789ABCDEF"[(v >> (8 - 4 * k)) & 15]; h[3] = 0; t_ajout(t, h); }
        t_ligne(t, ")");
    }
    if (Gestalt(SEL_PCLK, &v) == noErr) { t_ajout(t, "Fréquence : "); t_entier(t, v / 1000000L); t_ligne(t, " MHz"); }
    if (Gestalt(0x62636C6B /* 'bclk' */, &v) == noErr) { t_ajout(t, "Bus : "); t_entier(t, v / 1000000L); t_ligne(t, " MHz"); }
    {                                                         /* 0.22 : nombre de processeurs (Power Mac biprocesseur) */
        Str255 err;
        Ptr adresse = 0, principal;
        SymClass classe;
        ConnectionID c = 0;
        if (GetSharedLibrary("\pMPLibrary", 'pwpc', 1 /* kReferenceCFrag */, &c, &principal, err) == noErr
            && FindSymbol(c, "\pMPProcessors", &adresse, &classe) == noErr && adresse) {
            t_ajout(t, "Processeurs : "); t_entier(t, (long)((unsigned long (*)(void))adresse)());
            t_ligne(t, " (MPProcessors)");
        }
    }
    t_ajout(t, "AltiVec : "); t_ligne(t, altivec ? "oui" : "non");
    if (Gestalt(SEL_RAM, &v) == noErr) { t_ajout(t, "Mémoire : "); t_entier(t, v / 1048576L); t_ligne(t, " Mo"); }
    t_ajout(t, "Mémoire libre pour l'application : "); t_entier(t, (long)(FreeMem() / 1048576L)); t_ligne(t, " Mo");
    gd = GetMainDevice();
    if (gd) {
        Rect r = (**gd).gdRect;
        t_ajout(t, "Écran : "); t_entier(t, r.right - r.left); t_ajout(t, " × "); t_entier(t, r.bottom - r.top);
        t_ajout(t, ", "); t_entier(t, (**(**gd).gdPMap).pixelSize); t_ligne(t, " bits");
    }
    t_ligne(t, "3D : pas utilisée par l'animation (le banc graphique, choix 0, mesure DrawSprocket et OpenGL)");
    /* 0.19 : un émulateur qui se présente (proposé au fil ShapeShiftShaver : Gestalt 'SSSi' = adresse d'une
       chaîne ASCII terminée par un nul : version, hôte, moteur). Absent sur un vrai Mac : rien n'est écrit. */
    if (Gestalt(0x53535369 /* 'SSSi' */, &v) == noErr && v != 0) {
        const unsigned char *c = (const unsigned char *)v;
        char e[201];
        int k;
        for (k = 0; k < 200 && c[k]; k++) e[k] = (char)(c[k] >= 32 && c[k] < 127 ? c[k] : '?');
        e[k] = 0;
        t_ajout(t, "Émulateur (Gestalt 'SSSi') : "); t_ligne(t, e);
    }
}
