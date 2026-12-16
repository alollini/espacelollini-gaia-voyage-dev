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

/* 0.13 : catalogue réduit rangé dans l'application. La ressource n'est pas chargée par le Resource Manager
   (SetResLoad false) : on la lit d'un coup dans un bloc à nous, que le banc rendra par pf_free. */
long pf_lire_integre(unsigned char **d) {
    Handle h;
    long n;
    SetResLoad(false);
    h = Get1Resource('GVdt', 128);
    SetResLoad(true);
    if (!h) return -1;
    n = GetResourceSizeOnDisk(h);
    if (n <= 0) { ReleaseResource(h); return -1; }
    *d = (unsigned char *)NewPtr(n);
    if (!*d) { ReleaseResource(h); return -1; }
    ReadPartialResource(h, 0, (Ptr)*d, n);
    if (ResError() != noErr) { DisposePtr((Ptr)*d); *d = 0; ReleaseResource(h); return -1; }
    ReleaseResource(h);
    return n;
}

int pf_ecrire(const char *nom, const char *t, long n) {        /* 0.13 : texte ASCII pur, retours CR */
    FSSpec s;
    Str255 pn;
    short ref;
    OSErr e;
    long k;
    char *b;
    pascal_mac(nom, pn);
    e = FSMakeFSSpec(volApp, dirApp, pn, &s);
    if (e == fnfErr) e = FSpCreate(&s, 'ttxt', 'TEXT', -1);
    if (e != noErr) return 1;
    if (FSpOpenDF(&s, fsRdWrPerm, &ref) != noErr) return 1;
    b = NewPtr(4 * n + 16);
    if (!b) { FSClose(ref); return 1; }
    k = vers_ascii(t, n, b, 1);
    SetEOF(ref, 0);
    SetFPos(ref, fsFromStart, 0);
    FSWrite(ref, &k, b);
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
