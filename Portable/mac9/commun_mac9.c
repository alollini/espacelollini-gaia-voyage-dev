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
short volSortie = 0;
long dirSortie = 0;
const char *mac9_sortie = "a cote de l'application";
static short volUnix = 0;              /* r29 : le volume « Unix » de l'émulateur (0 : aucun) */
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
    volSortie = volApp; dirSortie = dirApp;
    {                                                         /* r27 : le dossier « debug » du volume « Unix » de l'émulateur */
        HParamBlockRec pb;
        Str255 nomv;
        short i;
        for (i = 1; i < 40; i++) {
            pb.volumeParam.ioCompletion = 0; pb.volumeParam.ioNamePtr = nomv; pb.volumeParam.ioVRefNum = 0;
            pb.volumeParam.ioVolIndex = i;
            if (PBHGetVInfoSync(&pb) != noErr) break;
            if (nomv[0] == 4 && (nomv[1] | 32) == 'u' && (nomv[2] | 32) == 'n' && (nomv[3] | 32) == 'i' && (nomv[4] | 32) == 'x') {
                short vol = pb.volumeParam.ioVRefNum;
                HParamBlockRec d;
                volUnix = vol;
                CInfoPBRec c;
                Str255 nd;
                long dir = 0;
                pascal_mac("debug", nd);
                d.fileParam.ioCompletion = 0; d.fileParam.ioNamePtr = nd; d.fileParam.ioVRefNum = vol; d.fileParam.ioDirID = 2;
                if (PBDirCreateSync(&d) == noErr) dir = d.fileParam.ioDirID;
                else {
                    c.dirInfo.ioCompletion = 0; c.dirInfo.ioNamePtr = nd; c.dirInfo.ioVRefNum = vol;
                    c.dirInfo.ioDrDirID = 2; c.dirInfo.ioFDirIndex = 0;
                    if (PBGetCatInfoSync(&c) == noErr && (c.dirInfo.ioFlAttrib & 0x10)) dir = c.dirInfo.ioDrDirID;
                }
                if (dir) { volSortie = vol; dirSortie = dir; mac9_sortie = "dossier debug du volume Unix (dossier partage de l'emulateur)"; }
                break;
            }
        }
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
#ifdef __m68k__                                                 /* r29 : Sonde 68k : le trap lui-même (A0 : poids fort, D0 : poids faible) */
static void Microseconds(Micro64 *t) {
    register unsigned long bas __asm__("d0"), haut __asm__("a0");
    __asm__ volatile (".short 0xA193" : "=d"(bas), "=a"(haut) : : "d1", "d2", "a1", "cc", "memory");
    t->hi = haut; t->lo = bas;
}
#else
extern pascal void Microseconds(Micro64 *t);
#endif
unsigned long mac9_us(void) { Micro64 t; Microseconds(&t); return (unsigned long)t.lo; }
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
    if (FSMakeFSSpec(volSortie, dirSortie, pn, &s) != noErr) return -1;
    if (FSpOpenDF(&s, fsRdPerm, &ref) != noErr) return -1;
    GetEOF(ref, &n);
    *d = (unsigned char *)NewPtr(n);
    if (!*d) { FSClose(ref); return -1; }
    e = FSRead(ref, &n, (Ptr)*d);
    FSClose(ref);
    return e == noErr ? n : -1;
}

/* r27 : un seul fichier à livrer : le catalogue réduit revient dans l'application (ressource 'GVdt' 128, comme de la
   0.13 à la r22 ; c'est l'entrée « petit » de TEST.dataset, octet pour octet). La ressource n'est pas chargée par le
   Resource Manager (SetResLoad false) : on la lit d'un coup dans un bloc à nous, rendu par pf_free.
   Rend la taille, ou -1 (ressource absente ou illisible), -4 (mémoire insuffisante). */
long pf_lire_integre(unsigned char **d) {
    Handle h;
    long n;
    *d = 0;
    SetResLoad(false);
    h = Get1Resource('GVdt', 128);
    SetResLoad(true);
    if (!h) return -1;
    n = GetResourceSizeOnDisk(h);
    if (n <= 0) { ReleaseResource(h); return -1; }
    *d = (unsigned char *)NewPtr(n);
    if (!*d) { ReleaseResource(h); return -4; }
    ReadPartialResource(h, 0, (Ptr)*d, n);
    if (ResError() != noErr) { DisposePtr((Ptr)*d); *d = 0; ReleaseResource(h); return -1; }
    ReleaseResource(h);
    return n;
}
void pf_effacer(const char *nom) { mac9_effacer(nom); }
void mac9_effacer(const char *nom) {
    FSSpec s;
    Str255 pn;
    pascal_mac(nom, pn);
    if (FSMakeFSSpec(volSortie, dirSortie, pn, &s) == noErr) FSpDelete(&s);
}

/* la ligne par laquelle l'émulateur se présente (Gestalt 'SSSi' : adresse d'une chaîne ASCII) ; 0 sur un vrai Mac */
int mac9_sssi(char *e, int max) {
    long v = 0;
    const unsigned char *c;
    int k;
    e[0] = 0;
    if (Gestalt(0x53535369 /* 'SSSi' */, &v) != noErr || v == 0) return 0;
    c = (const unsigned char *)v;
    for (k = 0; k < max - 1 && c[k]; k++) e[k] = (char)(c[k] >= 32 && c[k] < 127 ? c[k] : '?');
    e[k] = 0;
    return k > 0;
}

/* r29 : le début d'un fichier (au plus max - 1 octets, terminé par un nul) ; 0 s'il n'existe pas */
static int lire_debut(short vol, ConstStr255Param nom, char *d, long max) {
    FSSpec s;
    short ref;
    long n = max - 1;
    OSErr e;
    d[0] = 0;
    if (FSMakeFSSpec(vol, 2 /* la racine */, nom, &s) != noErr || FSpOpenDF(&s, fsRdPerm, &ref) != noErr) return 0;
    e = FSRead(ref, &n, d);
    FSClose(ref);
    if ((e != noErr && e != eofErr) || n < 0) n = 0;
    d[n] = 0;
    return n > 0;
}
/* r29 : Classic (Mac OS 9 dans Mac OS X) : Gestalt 'bbox', bit 0. La version de Mac OS X : SystemVersion.plist, que
   Classic voit sur le disque de démarrage de Mac OS X. */
int mac9_classic(char *macosx, int max) {
    long v = 0;
    short i;
    int k = 0;
    macosx[0] = 0;
    if (Gestalt(0x62626F78 /* 'bbox' */, &v) != noErr || !(v & 1)) return 0;
    for (i = 1; i < 40 && !k; i++) {
        HParamBlockRec pb;
        Str255 nomv;
        static char t[1024];
        const char *p;
        pb.volumeParam.ioCompletion = 0; pb.volumeParam.ioNamePtr = nomv; pb.volumeParam.ioVRefNum = 0; pb.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&pb) != noErr) break;
        if (!lire_debut(pb.volumeParam.ioVRefNum, "\p:System:Library:CoreServices:SystemVersion.plist", t, sizeof t)) continue;
        for (p = t; *p; p++) {
            static const char cle[] = "ProductVersion</key>";
            int j = 0;
            while (cle[j] && p[j] == cle[j]) j++;
            if (cle[j]) continue;
            for (p += j; *p && !(*p >= '0' && *p <= '9'); p++) ;
            while (k < max - 1 && ((*p >= '0' && *p <= '9') || *p == '.')) macosx[k++] = *p++;
            break;
        }
        macosx[k] = 0;
    }
    return 1;
}
int mac9_identite(char *e, int max) {
    static char t[256];
    int k = 0;
    if (mac9_sssi(e, max)) return 1;
    e[0] = 0;
    if (!volUnix || !lire_debut(volUnix, "\p:Ptolemy-Ports.txt", t, sizeof t)) return 0;
    if (t[0] != 'P' || t[1] != 't' || t[2] != 'o') return 0;      /* autre chose sous ce nom */
    while (k < max - 1 && t[k] && t[k] != '\r' && t[k] != '\n') { e[k] = (t[k] >= 32 && t[k] < 127) ? t[k] : '?'; k++; }
    e[k] = 0;
    return k > 0;
}

/* r29 : la machine, le système, l'émulateur et l'écran, une ligne « # » chacun (essai NIVEAU, Sonde 68k) */
static void entete_hexa(Texte *t, unsigned long v) {
    char s[9];
    int i;
    for (i = 7; i >= 0; i--) { s[i] = "0123456789abcdef"[v & 15]; v >>= 4; }
    s[8] = 0;
    t_ajout(t, s);
}
void mac9_entete(Texte *t) {
    long v = 0;
    char e[201], x[24];
    Str255 s;
    GDHandle gd;
    int k;
    t_ajout(t, "# machine : ");
    if (Gestalt(0x6D616368 /* 'mach' */, &v) == noErr) {
        GetIndString(s, -16395, (short)v);
        for (k = 0; k < s[0] && k < 60; k++) e[k] = (s[k + 1] >= 32 && s[k + 1] < 127) ? (char)s[k + 1] : '?';
        e[k] = 0;
        t_ajout(t, k ? e : "?"); t_ajout(t, " (type "); t_entier(t, v); t_ajout(t, ")");
    }
    if (Gestalt(0x63707574 /* 'cput' */, &v) == noErr) { t_ajout(t, ", processeur 0x"); entete_hexa(t, (unsigned long)v); }
    if (Gestalt(0x70636C6B /* 'pclk' */, &v) == noErr) { t_ajout(t, ", "); t_entier(t, v / 1000000L); t_ajout(t, " MHz"); }
    if (Gestalt(0x72616D20 /* 'ram ' */, &v) == noErr) { t_ajout(t, ", "); t_entier(t, v / 1048576L); t_ajout(t, " Mo"); }
    t_ligne(t, "");
    t_ajout(t, "# systeme : Mac OS ");
    if (Gestalt(0x73797376 /* 'sysv' */, &v) == noErr) { t_entier(t, ((v >> 12) & 15) * 10 + ((v >> 8) & 15)); t_ajout(t, "."); t_entier(t, (v >> 4) & 15); t_ajout(t, "."); t_entier(t, v & 15); }
    if (mac9_classic(x, sizeof x)) { t_ajout(t, " dans Classic, Mac OS X "); t_ajout(t, x[0] ? x : "(version illisible)"); }
    t_ligne(t, "");
    t_ajout(t, "# emulateur : ");
    if (mac9_identite(e, 201)) t_ligne(t, e);
    else t_ligne(t, mac9_classic(x, sizeof x) ? "ne se nomme pas (Classic : Ptolemy, Ptolemy-Ports, ou un vrai G4)" : "aucun ne se nomme (vrai Mac, Basilisk II ?)");
    if (Gestalt(0x71642020 /* 'qd  ' */, &v) == noErr && v >= 0x100 && (gd = GetMainDevice()) != 0) {      /* Color QuickDraw */
        t_ajout(t, "# ecran : "); t_entier(t, (**gd).gdRect.right - (**gd).gdRect.left); t_ajout(t, " x ");
        t_entier(t, (**gd).gdRect.bottom - (**gd).gdRect.top); t_ajout(t, ", "); t_entier(t, (**(**gd).gdPMap).pixelSize); t_ligne(t, " bits");
    }
}

/* ------------------------------------------------------------------ r23 : le journal du lancement
   « Gaia-r23-AAMMJJHHMMSS.txt » (demande d'Alex : un seul journal, tous les essais à la suite). */
char mac9_journal[32] = "";
static long section_debut = -1;       /* où commence la partie que pf_ecrire récrit en entier (-1 : à la fin du fichier) */
static int memes(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
/* r27 : S<revision><machine><mmjjhhmm>.txt (demande du fil Coordination), 31 caractères au plus, ASCII pur.
   <revision> : le mot qui suit « ShapeShiftShaver » dans la ligne 'SSSi' (r73) ; <machine> : ce qui suit
   « machine » en fin de ligne (depuis la r73 de SSS). Hors SSS : « G4 ». */
static int mot(const char *e, const char *avant, char *d, int max) {      /* le mot (lettres, chiffres) qui suit « avant » */
    int i, j, k = 0;
    for (i = 0; e[i]; i++) {
        for (j = 0; avant[j] && e[i + j] == avant[j]; j++) ;
        if (avant[j]) continue;
        i += j;
        while (e[i] == ' ') i++;
        while (k < max && ((e[i] >= '0' && e[i] <= '9') || ((e[i] | 32) >= 'a' && (e[i] | 32) <= 'z'))) d[k++] = e[i++];
        break;
    }
    d[k] = 0;
    return k;
}
int mac9_eclat3d(void) {                                       /* « ... ; 3D brightness 145 % » (SSS r82) */
    char e[401], n[4];
    int i, v = 0;
    if (mac9_sssi(e, 401)) { mot(e, "3D brightness", n, 3); for (i = 0; n[i] >= '0' && n[i] <= '9'; i++) v = v * 10 + n[i] - '0'; }
    return v > 100 && v <= 400 ? v : 0;
}
const char *mac9_prefixe = "";                                /* r29 : « 68k » pour la Sonde 68k : 68kSr79M4GG12251530.txt */
/* r31 : la machine en un mot de 23 caractères au plus (Sr79pro13tde, Classic, 68kMac...) : le début du nom du journal, et ce qui
   dit à qui est un fichier d'état (deux émulateurs peuvent avoir le même dossier partagé). Rend sa longueur. */
int mac9_machine(char *m) {
    char e[201], rev[8], nom[12];
    long arch = 0;
    const char *p;
    int k = 0, sss = mac9_sssi(e, 201), bii = sss && e[0] == 'B';
    for (p = mac9_prefixe; *p; p++) m[k++] = *p;
    if (sss || mac9_identite(e, 201)) {               /* S<révision><machine>, ou (r29) Ptolemy-Ports : P<révision><machine> */
        m[k++] = bii ? 'B' : sss ? 'S' : 'P';             /* r32 : B, « Basilisk II r80 » (68k) */
        mot(e, bii ? "Basilisk II" : sss ? "ShapeShiftShaver" : "Ptolemy-Ports", rev, 6);
        mot(e, "; machine", nom, 11 - k + 1);
        for (p = rev; *p; p++) m[k++] = *p;
        for (p = nom; *p; p++) m[k++] = *p;
    } else {
        Gestalt(0x73797361 /* 'sysa' : 1 = 680x0 */, &arch);
        for (p = mac9_classic(e, 20) ? "Classic" : arch == 1 ? "Mac" : "SG4"; *p; p++) m[k++] = *p;
    }
    m[k] = 0;
    return k;
}
void mac9_journal_nommer(const char *repris) {
    int k = 0;
    if (repris && repris[0]) { while (repris[k] && k < 31) { mac9_journal[k] = repris[k]; k++; } }
    else {
        unsigned long sec;
        DateTimeRec dt;
        int v[4], i;
        k = mac9_machine(mac9_journal);
        GetDateTime(&sec);
        SecondsToDate(sec, &dt);
        v[0] = dt.month; v[1] = dt.day; v[2] = dt.hour; v[3] = dt.minute;
        for (i = 0; i < 4; i++) { mac9_journal[k++] = (char)('0' + (v[i] / 10) % 10); mac9_journal[k++] = (char)('0' + v[i] % 10); }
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
    e = FSMakeFSSpec(volSortie, dirSortie, pn, &s);
    if (e == fnfErr) e = FSpCreate(&s, 'ttxt', 'TEXT', -1);
    if (e != noErr) return e;
    return FSpOpenDF(&s, fsRdWrPerm, ref);
}
/* r27 : le résumé du début du journal. Chaque ligne est réservée (MAC9_RESUME caractères + retour) puis récrite sur
   place quand son essai finit : le fichier ne bouge pas, et après une panne ce qui était fini s'y lit. */
long mac9_journal_taille(void) {
    short ref;
    long n = 0;
    if (!mac9_journal[0] || journal_ouvrir(&ref) != noErr) return -1;
    GetEOF(ref, &n);
    FSClose(ref);
    return n;
}
void mac9_journal_ligne_a(long position, const char *t) {
    short ref;
    char l[MAC9_RESUME + 1];
    long k = 0, n = MAC9_RESUME + 1;
    if (position < 0 || !mac9_journal[0] || journal_ouvrir(&ref) != noErr) return;
    while (k < MAC9_RESUME && t[k]) { l[k] = (t[k] >= 32 && t[k] < 127) ? t[k] : '?'; k++; }
    while (k < MAC9_RESUME) l[k++] = ' ';
    l[MAC9_RESUME] = '\r';
    if (SetFPos(ref, fsFromStart, position) == noErr) FSWrite(ref, &n, l);
    FSClose(ref);
    FlushVol(0, volSortie);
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
    FlushVol(0, volSortie);
}

int mac9_existe(const char *nom) {
    FSSpec s;
    Str255 pn;
    pascal_mac(nom, pn);
    return FSMakeFSSpec(volSortie, dirSortie, pn, &s) == noErr;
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
        e = FSMakeFSSpec(volSortie, dirSortie, pn, &s);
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
    FlushVol(0, volSortie);                          /* sur le disque tout de suite : si la machine plante ensuite */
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
    {
        char e[201];
        if (mac9_sssi(e, 201)) { t_ajout(t, "Émulateur (Gestalt 'SSSi') : "); t_ligne(t, e); }
    }
}
