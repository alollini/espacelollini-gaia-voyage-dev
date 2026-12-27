/* Gaia pour Mac OS 9 : le programme d'essai. r36 (Alex, 27 déc. 2026), l'ordre des choses : au lancement, une fenêtre ; puis, toujours en
   premier, la création du monde (essai_monde.c) ; puis les essais cochés. L'orbite, l'animation et le visuel de la fin dessinent tous les trois ce
   monde, par RAVE si un moteur marche, sinon par le processeur (visuel_rave.c). Chaque essai a son nom à l'écran ; un clic passe au suivant,
   Échap ou q arrête tout. Un seul journal par lancement ; « Gaia etat.txt » permet de reprendre après un gel ou un plantage.
   GaiaVoyage — sonde 0.13 (0.15 : au lancement, le choix entre l'animation et le banc pour ShapeShiftShaver, voir
   banc_sss.c), coque Mac OS 9 (demande d'Alex, 13 déc. 2026). Plein écran : barre des menus et curseur
   cachés, l'image animée au centre (960 × 540 au plus), le titre au-dessus, une ligne d'état dessous. Les deux images
   du noyau vivent dans deux GWorld 32 bits : le noyau dessine directement dedans (aucune recopie), CopyBits les montre.
   Essais propres au Mac, pendant l'animation : AltiVec (vmaddfp, flou 8 bits), code 68k par le Mixed Mode (CRC-32,
   aller-retour PowerPC -> 68k), QuickDraw (lignes, formes, texte, régions, CopyBits étiré, CopyBits tramé vers 8 bits,
   image PICT), chacun avec son empreinte. Empreintes propres : fres et frsqrte, AltiVec (estimations, entiers,
   dénormaux), CRC-32 du 68k = celui du PowerPC.
   Outils/essai_enchainement.py joue tout le programme sans Mac, dans un PowerPC simulé : à passer après toute retouche. */
#include "commun_mac9.h"

/* absents des en-têtes libres de Retro68 : MenusLib (Mac OS 8.5 et plus), cache du code 68k */
extern pascal void HideMenuBar(void);
extern pascal void ShowMenuBar(void);
extern pascal OSErr FlushCodeCacheRange(void *adresse, unsigned long n);

/* 0.15 : banc_sss.c (banc d'instructions et de robustesse demandé par le fil ShapeShiftShaver) */
int banc_sss_lancer(int complet, int altivec_present);
int banc_graph_lancer(WindowPtr fenetre);   /* 0.21 : banc graphique (choix 0) */
void banc_sss_nettoyer(void);
const char *banc_sss_journal(void);    /* 0.18 : « GaiaVoyage banc 3.txt » */

/* essais_altivec.c (compilé avec -maltivec) */
int av_preparer(void);
unsigned long av_fma(long n);
unsigned long av_flou(long n);
int av_nj(void);
unsigned long av_empreinte_estimations(void);
unsigned long av_empreinte_entiers(void);
unsigned long av_empreinte_denormaux(void);

#define OS_EVT 15                     /* osEvt ; message de suspension ou de reprise : octet fort = 1, bit 0 = reprise */
#define DITHER_COPY 64                /* mode de CopyBits : tramage vers moins de couleurs */
#define QUATRE 3                      /* kFourByteCode */
#define INFO_CRC (kCStackBased | (QUATRE << 4) | (QUATRE << 6) | (QUATRE << 8) | (QUATRE << 10) | (QUATRE << 12))
#define INFO_INC (kCStackBased | (QUATRE << 4) | (QUATRE << 6))

static WindowPtr fen = 0;
static Rect ecran, zone;              /* tout l'écran principal ; l'image, au centre */
static int SW = 640, SH = 480, IW = 0, IH = 0, profondeur = 0;
static GWorldPtr gwi[2] = {0, 0};     /* les deux images du noyau */
static unsigned int *base[2] = {0, 0};
static int dernier = -1, cache = 0;
static int quitter = 0;               /* r36 : 1 = un clic : à l'essai suivant ; 2 = Échap, q, Cmd-point : tout arrêter */
static long debut_tics = 0;           /* r36 : début de l'essai : un clic dans la première seconde (double-clic) ne compte pas */
static char titre_essai[80] = "";     /* r36 : l'essai en cours, sur la ligne du haut */
static int dessine = 0;               /* r36 : l'animation dessine : dire aussi par quoi */
static int plein = 0;                 /* r23 : « performance max » : l'image sur tout l'écran, aucun texte */
static int incruste = 0;              /* 0.14 : écran de 960 × 540 (ou trop bas) : l'image le remplit, la ligne d'état
                                         est dessinée dans l'image, en bas */
static Str255 ligne;                  /* ligne d'état (MacRoman) */

/* ------------------------------------------------------------------ écran */
static void masquer(int m) {          /* plein écran : barre des menus et curseur cachés (rendus à la fin) */
    if (m && !cache) { HideMenuBar(); HideCursor(); cache = 1; }
    else if (!m && cache) { ShowCursor(); ShowMenuBar(); cache = 0; }
}

static void texte(const unsigned char *s, int y) {   /* une ligne centrée, blanche sur noir */
    Rect r;
    SetPort((GrafPtr)fen);
    SetRect(&r, 0, y - 13, SW, y + 5);
    ForeColor(blackColor); PaintRect(&r);
    ForeColor(whiteColor); TextFont(0); TextSize(12); TextMode(srcOr);
    MoveTo((short)((SW - StringWidth(s)) / 2), (short)y);
    DrawString(s);
    ForeColor(blackColor);
}

static void titre(void) {
    Str255 p;
    Texte t;
    if (plein || incruste || zone.top < 24) return;
    t_init(&t, 200);
    t_ajout(&t, "Gaia " GV_VERSION); if (titre_essai[0]) { t_ajout(&t, " — "); t_ajout(&t, titre_essai); }
    if (dessine) t_ajout(&t, sonde_dessin ? ", par RAVE" : ", par le processeur");
    t_ajout(&t, " — un clic : essai suivant ; Échap ou q : tout arrêter");
    pascal_mac(t.b, p);
    pf_free(t.b);
    texte(p, zone.top - 10);
}

/* r25 : plein écran en 2 x 2. Les journaux du 19 déc. : CopyBits étiré = 10 ms par image sur le M4 et 29 ms sur le
   Mac Pro 2013 (la moitié de l'image), alors qu'un CopyBits sans étirement de tout l'écran y prend 4 et 14 ms.
   Seconde voie : on double nous-mêmes les points dans une image de la taille de l'écran, puis CopyBits sans
   étirement. Les deux voies sont chronométrées sur la première image (deux fois chacune) et la plus rapide est
   gardée : rien à régler, et le vrai G4 choisit pour lui-même. Le journal dit laquelle (pf_note_affichage). */
static GWorldPtr nouveau(int w, int h, int prof);
static GWorldPtr gwd = 0;             /* l'image doublée (taille de l'écran), si la mémoire le permet */
static int voie = 0;                  /* 0 : à choisir ; 1 : CopyBits étiré ; 2 : points doublés */
static double ms_voie[2] = {0.0, 0.0};
static char note_aff[120] = "";

static void etirer(int k) {
    Rect src;
    SetRect(&src, 0, 0, IW, IH);
    CopyBits(&((GrafPtr)gwi[k])->portBits, &((GrafPtr)fen)->portBits, &src, &zone, srcCopy, 0);
}

static void doubler(int k) {
    PixMapHandle ps = GetGWorldPixMap(gwi[k]), pd = GetGWorldPixMap(gwd);
    const unsigned char *s = (const unsigned char *)GetPixBaseAddr(ps);
    unsigned char *d = (unsigned char *)GetPixBaseAddr(pd);
    long rs = (**ps).rowBytes & 0x3FFF, rd = (**pd).rowBytes & 0x3FFF;
    Rect src;
    int x, y;
    for (y = 0; y < IH; y++) {
        const unsigned int *l = (const unsigned int *)(s + (long)y * rs);
        unsigned int *o = (unsigned int *)(d + 2L * y * rd);
        for (x = 0; x < IW; x++) { unsigned int v = l[x]; o[2 * x] = v; o[2 * x + 1] = v; }
        BlockMoveData(o, (unsigned char *)o + rd, (long)IW * 8);      /* la rangée du dessous : la même */
    }
    SetRect(&src, 0, 0, IW * 2, IH * 2);
    CopyBits(&((GrafPtr)gwd)->portBits, &((GrafPtr)fen)->portBits, &src, &zone, srcCopy, 0);
}

static double ms_maintenant(void) { return pf_secondes() * 1000.0; }

static char *note_mot(char *p, const char *m) { while (*m) *p++ = *m++; return p; }
static char *note_nombre(char *p, long v) {
    char c[12]; int n = 0;
    if (v < 0) v = 0;
    do { c[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
    while (n) *p++ = c[--n];
    return p;
}

static void montrer(int k) {
    if (k < 0 || !gwi[k]) return;
    SetPort((GrafPtr)fen);
    ForeColor(blackColor); BackColor(whiteColor);            /* sinon CopyBits teinte l'image */
    if (!plein || !gwd) { etirer(k); return; }
    if (voie == 0) {                                          /* première image : les deux voies, deux fois */
        int i;
        for (i = 0; i < 2; i++) {
            double t0 = ms_maintenant(), t1, t2;
            etirer(k); t1 = ms_maintenant();
            doubler(k); t2 = ms_maintenant();
            if (i == 0 || t1 - t0 < ms_voie[0]) ms_voie[0] = t1 - t0;
            if (i == 0 || t2 - t1 < ms_voie[1]) ms_voie[1] = t2 - t1;
        }
        voie = ms_voie[1] < ms_voie[0] ? 2 : 1;
        {
            char *p = note_mot(note_aff, "Affichage 2 x 2 : CopyBits etire ");
            p = note_nombre(p, (long)(ms_voie[0] + 0.5)); p = note_mot(p, " ms, points doubles puis CopyBits ");
            p = note_nombre(p, (long)(ms_voie[1] + 0.5)); p = note_mot(p, " ms ; garde : ");
            p = note_mot(p, voie == 2 ? "points doubles" : "CopyBits etire"); *p = 0;
        }
        return;
    }
    if (voie == 2) doubler(k); else etirer(k);
}

const char *pf_note_affichage(void) { return note_aff; }

/* 0.14 : ligne d'état dans l'image k (écran juste à la taille de l'image), avant de la montrer */
static void incruster(int k) {
    CGrafPtr p;
    GDHandle g;
    Rect r;
    if (!gwi[k] || !ligne[0]) return;
    GetGWorld(&p, &g);
    SetGWorld(gwi[k], 0);
    SetRect(&r, 0, (short)(IH - 18), (short)IW, (short)IH);
    ForeColor(blackColor); PaintRect(&r);
    ForeColor(whiteColor); TextFont(0); TextSize(12); TextMode(srcOr);
    MoveTo((short)((IW - StringWidth(ligne)) / 2), (short)(IH - 5));
    DrawString(ligne);
    ForeColor(blackColor); BackColor(whiteColor);
    SetGWorld(p, g);
}

static void tout_redessiner(void) {
    Rect r;
    SetPort((GrafPtr)fen);
    SetRect(&r, 0, 0, SW, SH);
    ForeColor(blackColor); PaintRect(&r);
    titre();
    montrer(dernier);
    if (ligne[0] && !plein && !incruste && SH - zone.bottom >= 24) texte(ligne, zone.bottom + 18);
}

void pf_ecran(int *w, int *h) {       /* 960 × 540 au plus, en 16/9, au centre (place pour deux lignes de texte) */
    int W = (SW < 960 ? SW : 960) & ~15, H = (W * 9 / 16) & ~1, k;
    /* r36 : on revient toujours du plein écran avec du texte et des images à la bonne taille. De la r33 à la r35, l'orbite du début
       laissait les siennes : plus un mot à l'écran ensuite, et l'animation écrivait hors d'une image trop petite (arrêt brutal). */
    for (k = 0; k < 2; k++) if (gwi[k]) { DisposeGWorld(gwi[k]); gwi[k] = 0; base[k] = 0; }
    if (gwd) { DisposeGWorld(gwd); gwd = 0; }
    dernier = -1; plein = 0; voie = 0; ligne[0] = 0;
    incruste = 0;
    if (H > SH - 48 && sonde_dessin) { H = (SH - 48) & ~1; W = (H * 16 / 9) & ~15; H = (W * 9 / 16) & ~1; }      /* r36, RAVE : le texte ne peut pas aller dans l'image */
    else if (H > SH - 48) {                 /* 0.14 : pas la place pour le texte autour : l'image prend tout, le texte
                                          va dedans (avant : 864 × 486 sur un écran de 960 × 540) */
        if (H > SH) { H = SH & ~1; W = (H * 16 / 9) & ~15; H = (W * 9 / 16) & ~1; }
        incruste = 1;
    }
    IW = W; IH = H;
    SetRect(&zone, (SW - W) / 2, (SH - H) / 2, (SW - W) / 2 + W, (SH - H) / 2 + H);
    *w = W; *h = H;
    if (fen) tout_redessiner();
}

/* r23 : « performance max » : tout l'écran, sans texte. Au-delà de 960 × 540, l'image calculée a la moitié de la
   taille de l'écran et CopyBits l'étire (2 × 2 points d'écran par point). Les images de l'animation sont rendues. */
void pf_ecran_plein(int *w, int *h, int *facteur) {
    int f = (SW > 960 || SH > 540) ? 2 : 1, W = (SW / f) & ~15, H = (SH / f) & ~1, k;
    for (k = 0; k < 2; k++) if (gwi[k]) { DisposeGWorld(gwi[k]); gwi[k] = 0; base[k] = 0; }
    if (gwd) { DisposeGWorld(gwd); gwd = 0; }
    dernier = -1; plein = 1; incruste = 0; ligne[0] = 0;
    IW = W; IH = H;
    voie = 0; note_aff[0] = 0;
    if (f == 2) gwd = nouveau(W * 2, H * 2, 32);              /* r25 : pas de mémoire : CopyBits étiré, comme avant */
    SetRect(&zone, (SW - W * f) / 2, (SH - H * f) / 2, (SW - W * f) / 2 + W * f, (SH - H * f) / 2 + H * f);
    tout_redessiner();                                         /* écran noir */
    *w = W; *h = H; *facteur = f;
}

static GWorldPtr nouveau(int w, int h, int prof) {
    GWorldPtr g = 0;
    Rect r;
    SetRect(&r, 0, 0, w, h);
    if (NewGWorld(&g, (short)prof, &r, 0, 0, 0) != noErr) return 0;
    if (!LockPixels(GetGWorldPixMap(g))) { DisposeGWorld(g); return 0; }    /* verrouillé jusqu'à la fin */
    return g;
}

unsigned int *pf_image(int w, int h, int k) {
    PixMapHandle pm;
    if (k < 0 || k > 1) return 0;
    if (!gwi[k] && !(gwi[k] = nouveau(w, h, 32))) return 0;
    pm = GetGWorldPixMap(gwi[k]);
    if (((**pm).rowBytes & 0x3FFF) != w * 4) return 0;      /* rangées complétées : le noyau garde ses tampons */
    base[k] = (unsigned int *)GetPixBaseAddr(pm);
    return base[k];
}

void pf_afficher(const unsigned int *image, int w, int h) {
    int k = image == base[0] ? 0 : (image == base[1] ? 1 : -1);
    if (k < 0) {                                               /* tampons du noyau : recopie dans le premier GWorld */
        PixMapHandle pm;
        unsigned char *b;
        long rb;
        int y, x;
        if (!gwi[0] && !(gwi[0] = nouveau(w, h, 32))) return;
        if (w != IW || h != IH) return;                        /* r36 : gwi a la taille IW × IH : jamais plus grand que lui */
        pm = GetGWorldPixMap(gwi[0]);
        b = (unsigned char *)GetPixBaseAddr(pm);
        rb = (**pm).rowBytes & 0x3FFF;
        for (y = 0; y < h; y++) {
            unsigned int *l = (unsigned int *)(b + (long)y * rb);
            const unsigned int *s = image + (long)y * w;
            for (x = 0; x < w; x++) l[x] = s[x];
        }
        k = 0;
    }
    dernier = k;
    if (incruste) incruster(k);
    montrer(k);
}

void pf_message(const char *s) {
    if (plein) return;                                         /* r23 : « performance max » : aucun texte */
    pascal_mac(s, ligne);
    if (fen && !incruste && SH - zone.bottom >= 24) texte(ligne, zone.bottom + 18);
    else if (fen && incruste && dernier < 0) texte(ligne, SH - 6);    /* avant la première image : à l'écran */
}

static void texte2(const char *s) {     /* r36 : une seconde ligne, sous la ligne d'état, si l'écran en a la place */
    Str255 p;
    if (plein || !fen || SH - zone.bottom < 44) return;
    pascal_mac(s, p);
    texte(p, zone.bottom + 36);
}

/* 0.14 : seconde horloge, indépendante de Microseconds : les tics (60,15 par seconde) */
double pf_secondes2(void) { return (double)TickCount() / 60.15; }
const char *pf_nom_horloge2(void) { return "TickCount"; }

int pf_interrompu(void) {
    EventRecord ev;
    while (WaitNextEvent(everyEvent, &ev, 0, 0)) {
        if (ev.what == mouseDown) { if (!quitter && (long)TickCount() - debut_tics > 60) quitter = 1; }
        else if (ev.what == keyDown || ev.what == autoKey) {
            char c = (char)(ev.message & charCodeMask);
            if (c == 0x1B || c == 'q' || c == 'Q' || ((ev.modifiers & cmdKey) && c == '.')) quitter = 2;   /* r23 : q seul aussi */
        } else if (ev.what == updateEvt) {
            WindowPtr w = (WindowPtr)ev.message;
            BeginUpdate(w);
            if (w == fen) tout_redessiner();
            EndUpdate(w);
        } else if (ev.what == OS_EVT && ((ev.message >> 24) & 0xFF) == 1) {
            if (ev.message & 1) { masquer(1); tout_redessiner(); }       /* reprise */
            else masquer(0);                                         /* une autre application passe devant */
        }
    }
    return quitter;
}
/* r36 : la création du monde ne se saute pas (tout s'en sert) : seuls Échap et q l'arrêtent */
int gaia_tout_arreter(void) { pf_interrompu(); if (quitter == 1) quitter = 0; return quitter; }

void pf_infos(void *tt) {
    Texte *t = (Texte *)tt;
    mac9_infos(t);
    t_ligne(t, "Plein écran : barre des menus et curseur cachés");
    if (profondeur != 32) t_ligne(t, "Conseil : écran en « Millions de couleurs » (32 bits) : recopie directe, sans conversion");
}

/* ------------------------------------------------------------------ hasard (le même partout : empreintes) */
static unsigned long hasard(unsigned long *g) { *g = *g * 1664525u + 1013904223u; return *g >> 8; }
static void couleur(unsigned long *g) {
    RGBColor c;
    unsigned long a = hasard(g);
    c.red = (unsigned short)((a & 0xFF) * 257); c.green = (unsigned short)(((a >> 8) & 0xFF) * 257);
    c.blue = (unsigned short)(((a >> 16) & 0xFF) * 257);
    RGBForeColor(&c);
}
static void rect_hasard(unsigned long *g, Rect *r, int max) {
    int x = (int)(hasard(g) % (unsigned long)max), y = (int)(hasard(g) % (unsigned long)max);
    int w = 6 + (int)(hasard(g) & 63), h = 6 + (int)(hasard(g) & 63);
    SetRect(r, (short)x, (short)y, (short)(x + w), (short)(y + h));
}
static void t_hex(Texte *t, unsigned long v) {
    char s[9];
    int i;
    for (i = 7; i >= 0; i--) { s[i] = "0123456789ABCDEF"[v & 15]; v >>= 4; }
    s[8] = 0;
    t_ajout(t, s);
}
static unsigned long melanger(unsigned long e, unsigned long v) { return (e ^ v) * 16777619u; }

/* ------------------------------------------------------------------ 68k par le Mixed Mode */
static UniversalProcPtr upp68[2] = {0, 0};
static unsigned long tableCRC[256];
static unsigned char *donnees = 0;                             /* 4 Ko */

static int preparer_68k(void) {
    static int fait = 0, bon = 0;
    unsigned long i, j, c;
    int k;
    if (fait) return bon;
    fait = 1;
    for (i = 0; i < 256; i++) { c = i; for (j = 0; j < 8; j++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; tableCRC[i] = c; }
    donnees = (unsigned char *)pf_alloc(4096);
    if (!donnees) return 0;
    for (i = 0; i < 4096; i++) donnees[i] = (unsigned char)((i * 131) ^ (i >> 5));
    for (k = 0; k < 2; k++) {                                  /* 'GV68' 128 : CRC-32 ; 129 : x + 1 */
        Handle h = Get1Resource('GV68', (short)(128 + k));
        if (!h) return 0;
        HNoPurge(h); MoveHHi(h); HLock(h);
        FlushCodeCacheRange(*h, (unsigned long)GetHandleSize(h));
        upp68[k] = NewRoutineDescriptor((ProcPtr)*h, k == 0 ? INFO_CRC : INFO_INC, kM68kISA);
        if (!upp68[k]) return 0;
    }
    bon = 1;
    return 1;
}
static unsigned long crc_ppc(const unsigned char *p, long n, unsigned long crc) {
    crc = ~crc;
    while (n-- > 0) crc = tableCRC[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}
static unsigned long e_crc_ppc(long n) {
    unsigned long c = 0;
    long i;
    for (i = 0; i < n; i++) c = crc_ppc(donnees, 4096, c);
    return c;
}
static unsigned long e_crc_68k(long n) {
    unsigned long c = 0;
    long i;
    for (i = 0; i < n; i++) c = (unsigned long)CallUniversalProc(upp68[0], INFO_CRC, donnees, 4096L, tableCRC, c);
    return c;
}
static unsigned long e_appels(long n) {
    long x = 0, i;
    for (i = 0; i < n; i++) x = CallUniversalProc(upp68[1], INFO_INC, x);
    return (unsigned long)x;
}

/* ------------------------------------------------------------------ QuickDraw (dans des GWorld, hors de l'écran) */
static GWorldPtr gqs = 0, gq = 0, gqg = 0, gq8 = 0;            /* source 256² ; dessin 256² ; étiré 384² ; 8 bits 256² */
static PicHandle pict = 0;
static RgnHandle rgA = 0, rgB = 0, rgC = 0;
static Rect r256, r384, r128;
static CGrafPtr qPort;
static GDHandle qDev;
static const unsigned char CHAINE[] = "\pGaia DR4 : 1 812 millions d'etoiles";

static void vers(GWorldPtr g) { GetGWorld(&qPort, &qDev); SetGWorld(g, 0); }
static void retour(void) { ForeColor(blackColor); BackColor(whiteColor); SetGWorld(qPort, qDev); }

static unsigned long qd_empreinte(GWorldPtr g, int w, int h, int octets) {   /* 1 pixel sur 64 */
    PixMapHandle pm = GetGWorldPixMap(g);
    const unsigned char *b = (const unsigned char *)GetPixBaseAddr(pm);
    long rb = (**pm).rowBytes & 0x3FFF;
    unsigned long e = 2166136261u;
    int x, y;
    for (y = 3; y < h; y += 8)
        for (x = 5; x < w; x += 8)
            e = melanger(e, octets == 4 ? *(const unsigned long *)(b + (long)y * rb + 4 * x) & 0xFFFFFFUL : b[(long)y * rb + x]);
    return e;
}

static void effacer(void) { BackColor(whiteColor); EraseRect(&r256); }

static unsigned long qd_lignes(long n) {
    unsigned long g = 1;
    long i;
    int k;
    vers(gq); PenNormal(); effacer();
    for (i = 0; i < n; i++)
        for (k = 0; k < 64; k++) {
            short x0, y0, x1, y1;
            couleur(&g);
            x0 = (short)(hasard(&g) & 255); y0 = (short)(hasard(&g) & 255);
            x1 = (short)(hasard(&g) & 255); y1 = (short)(hasard(&g) & 255);
            MoveTo(x0, y0); LineTo(x1, y1);
        }
    retour();
    return qd_empreinte(gq, 256, 256, 4);
}

static unsigned long qd_formes(long n) {
    unsigned long g = 2;
    long i;
    int k;
    Rect r;
    vers(gq); effacer();
    for (i = 0; i < n; i++)
        for (k = 0; k < 16; k++) {
            couleur(&g); rect_hasard(&g, &r, 220); PaintRect(&r);
            couleur(&g); rect_hasard(&g, &r, 220); PaintOval(&r);
        }
    retour();
    return qd_empreinte(gq, 256, 256, 4);
}

static unsigned long qd_texte(long n) {
    unsigned long g = 3;
    long i;
    int k;
    vers(gq); effacer(); TextMode(srcOr);
    for (i = 0; i < n; i++)
        for (k = 0; k < 2; k++) {
            short x, y;
            couleur(&g);
            TextFont(3); TextSize((short)(k ? 12 : 9));                /* Geneva */
            x = (short)(hasard(&g) & 63); y = (short)(12 + (hasard(&g) % 240));
            MoveTo(x, y); DrawString(CHAINE);
        }
    TextFont(0); TextSize(0);
    retour();
    return qd_empreinte(gq, 256, 256, 4);
}

static unsigned long qd_regions(long n) {
    unsigned long g = 4;
    long i;
    Rect a, b, c;
    vers(gq); effacer();
    for (i = 0; i < n; i++) {
        rect_hasard(&g, &a, 190); rect_hasard(&g, &b, 190); rect_hasard(&g, &c, 190);
        OpenRgn(); FrameOval(&a); FrameRoundRect(&b, 24, 24); CloseRgn(rgA);
        OpenRgn(); FrameOval(&c); CloseRgn(rgB);
        UnionRgn(rgA, rgB, rgC); couleur(&g); PaintRgn(rgC);
        DiffRgn(rgA, rgB, rgC); InvertRgn(rgC);
    }
    retour();
    return qd_empreinte(gq, 256, 256, 4);
}

static unsigned long qd_etire(long n) {
    long i;
    vers(gqg); ForeColor(blackColor); BackColor(whiteColor);
    for (i = 0; i < n; i++) CopyBits(&((GrafPtr)gqs)->portBits, &((GrafPtr)gqg)->portBits, &r256, &r384, srcCopy, 0);
    retour();
    return qd_empreinte(gqg, 384, 384, 4);
}

static unsigned long qd_tramage(long n) {
    long i;
    vers(gq8); ForeColor(blackColor); BackColor(whiteColor);
    for (i = 0; i < n; i++) CopyBits(&((GrafPtr)gqs)->portBits, &((GrafPtr)gq8)->portBits, &r256, &r256, DITHER_COPY, 0);
    retour();
    return qd_empreinte(gq8, 256, 256, 1);
}

static unsigned long qd_pict(long n) {
    long i;
    vers(gq); effacer();
    for (i = 0; i < n; i++) DrawPicture(pict, &r256);
    retour();
    return qd_empreinte(gq, 256, 224, 4);     /* 0.14 : sans les rangées du texte (polices : selon le système) */
}

static int qd_preparer(void) {
    int x, y, k;
    unsigned long g = 77;
    if (pict) return 1;                                        /* r29 : déjà fait (NIVEAU, puis l'animation) */
    SetRect(&r256, 0, 0, 256, 256); SetRect(&r384, 0, 0, 384, 384); SetRect(&r128, 64, 64, 192, 192);
    gqs = nouveau(256, 256, 32); gq = nouveau(256, 256, 32); gqg = nouveau(384, 384, 32); gq8 = nouveau(256, 256, 8);
    rgA = NewRgn(); rgB = NewRgn(); rgC = NewRgn();
    if (!gqs || !gq || !gqg || !gq8 || !rgA || !rgB || !rgC) return 0;
    {                                                          /* la source : dégradés et motif */
        PixMapHandle pm = GetGWorldPixMap(gqs);
        unsigned char *b = (unsigned char *)GetPixBaseAddr(pm);
        long rb = (**pm).rowBytes & 0x3FFF;
        for (y = 0; y < 256; y++) {
            unsigned long *l = (unsigned long *)(b + (long)y * rb);
            for (x = 0; x < 256; x++) l[x] = ((unsigned long)x << 16) | ((unsigned long)y << 8) | (unsigned long)((x ^ y) & 255);
        }
    }
    vers(gq);                                                  /* une image PICT : traits, formes, texte, pixels */
    ClipRect(&r256);
    effacer();
    {
        OpenCPicParams pp;
        pp.srcRect = r256; pp.hRes = 0x00480000L; pp.vRes = 0x00480000L; pp.version = -2; pp.reserved1 = 0; pp.reserved2 = 0;
        pict = OpenCPicture(&pp);
        if (pict) {
            Rect r;
            for (k = 0; k < 30; k++) {
                short x0, y0, x1, y1;
                couleur(&g);
                x0 = (short)(hasard(&g) & 255); y0 = (short)(hasard(&g) & 255);
                x1 = (short)(hasard(&g) & 255); y1 = (short)(hasard(&g) & 255);
                MoveTo(x0, y0); LineTo(x1, y1);
            }
            for (k = 0; k < 10; k++) { couleur(&g); rect_hasard(&g, &r, 200); PaintRect(&r); couleur(&g); rect_hasard(&g, &r, 200); PaintOval(&r); }
            ForeColor(blackColor); BackColor(whiteColor);
            CopyBits(&((GrafPtr)gqs)->portBits, &((GrafPtr)gq)->portBits, &r256, &r128, srcCopy, 0);
            TextFont(3); TextSize(12); MoveTo(8, 244); DrawString(CHAINE);
            TextFont(0); TextSize(0);
            ClosePicture();
        }
    }
    retour();
    return pict != 0;
}

/* ------------------------------------------------------------------ la liste des essais, les empreintes */
static Essai liste[16];
static int ok_altivec = 1, ok_68k = 1;          /* 0 : l'empreinte a planté au passage précédent : essais retirés */
static void ajouter(int *n, const char *nom, const char *unite, double par_tour, unsigned long (*f)(long)) {
    liste[*n].nom = nom; liste[*n].unite = unite; liste[*n].par_tour = par_tour; liste[*n].tranche = f;
    (*n)++;
}

int pf_essais(const Essai **l) {
    int n = 0;
    if (altivec && ok_altivec && av_preparer()) {
        ajouter(&n, "AltiVec : multiplication-addition", "M flop/s", 64.0e-6, av_fma);
        ajouter(&n, "AltiVec : flou 3 x 3 (8 bits)", "M pixels/s", 126.0 * 128.0 * 1.0e-6, av_flou);
    }
    if (ok_68k && preparer_68k()) {
        ajouter(&n, "PowerPC : CRC-32 (pour comparer)", "Mo/s", 4096.0e-6, e_crc_ppc);
        ajouter(&n, "68k (emulateur) : CRC-32", "Mo/s", 4096.0e-6, e_crc_68k);
        ajouter(&n, "Mixed Mode : aller-retour PPC -> 68k", "k appels/s", 1.0e-3, e_appels);
    }
    if (sonde_etape("preparation QuickDraw (GWorld, image PICT)") && qd_preparer()) {
        ajouter(&n, "QuickDraw : lignes en couleurs", "k lignes/s", 64.0e-3, qd_lignes);
        ajouter(&n, "QuickDraw : rectangles et ovales", "k formes/s", 32.0e-3, qd_formes);
        ajouter(&n, "QuickDraw : texte (Geneva 9 et 12)", "k car./s", 2.0 * (double)CHAINE[0] * 1.0e-3, qd_texte);
        ajouter(&n, "QuickDraw : regions", "k regions/s", 1.0e-3, qd_regions);
        ajouter(&n, "QuickDraw : CopyBits etire", "M pixels/s", 384.0 * 384.0 * 1.0e-6, qd_etire);
        ajouter(&n, "QuickDraw : CopyBits trame vers 8 bits", "M pixels/s", 256.0 * 256.0 * 1.0e-6, qd_tramage);
        ajouter(&n, "QuickDraw : image PICT (DrawPicture)", "k images/s", 1.0e-3, qd_pict);
    }
    *l = liste;
    return n;
}

/* r29 : les essais de l'animation que NIVEAU reprend tels quels (essai_niveau.c) */
int sonde_68k_pret(void) { return preparer_68k(); }
int sonde_qd_pret(void) { return qd_preparer(); }
unsigned long sonde_crc_68k(long n) { return e_crc_68k(n); }
unsigned long sonde_crc_ppc(long n) { return e_crc_ppc(n); }
unsigned long sonde_mixed_mode(long n) { return e_appels(n); }
unsigned long sonde_qd_texte(long n) { return qd_texte(n); }
double sonde_qd_texte_car(void) { return 2.0 * (double)CHAINE[0]; }

/* fres et frsqrte : estimations du processeur (absentes du 601) ; leur précision varie d'un modèle à l'autre */
unsigned long emp_fres(void) {               /* 0.18 : aussi appelée par le banc */
    unsigned long e = 2166136261u;
    int i;
    for (i = 0; i < 64; i++) {
        double x = 0.0137 + 2.371 * (double)i * (double)i, r, q;
        union { float f; unsigned long u; } a;
        union { double d; unsigned long u[2]; } b;
        __asm__ volatile ("fres %0,%1" : "=f"(r) : "f"(x));
        __asm__ volatile ("frsqrte %0,%1" : "=f"(q) : "f"(x));
        a.f = (float)r; b.d = q;
        e = melanger(e, a.u); e = melanger(e, b.u[0]); e = melanger(e, b.u[1]);
    }
    return e;
}

static void ligne_emp(Texte *t, const char *nom, unsigned long v, const char *note) {
    int n = 0;
    const char *p;
    t_ajout(t, "  "); t_ajout(t, nom);
    for (p = nom; *p; p++) if (((unsigned char)*p & 0xC0) != 0x80) n++;
    while (n++ < 39) t_ajout(t, " ");
    t_hex(t, v);
    if (note) { t_ajout(t, "  "); t_ajout(t, note); }
    t_ajout(t, "\n");
}

void pf_empreintes(void *tt) {        /* chaque partie annoncée sur le disque : si elle plante, sautée la fois suivante */
    Texte *t = (Texte *)tt;
    const char *saute = "sautee (plantage au passage precedent)";
    if (typeProcesseur != 0x101) {
        if (sonde_etape("empreintes : fres, frsqrte"))
            ligne_emp(t, "PowerPC fres, frsqrte (estimations)", emp_fres(), "propres au modele de processeur");
        else { t_ajout(t, "  PowerPC fres, frsqrte : "); t_ligne(t, saute); }
    }
    if (altivec) {
        if (sonde_etape("empreintes : AltiVec")) {
            int nj = av_nj();
            ligne_emp(t, "AltiVec vrefp, vrsqrte, vexpte, vloge", av_empreinte_estimations(), "estimations : propres au modele");
            ligne_emp(t, "AltiVec entiers (vperm, vmsum, satur.)", av_empreinte_entiers(), "exactes : identiques partout");
            ligne_emp(t, nj ? "AltiVec vmaddfp et denormaux (NJ = 1)" : "AltiVec vmaddfp et denormaux (NJ = 0)",
                      av_empreinte_denormaux(), "a comparer a NJ egal");
        } else { ok_altivec = 0; t_ajout(t, "  AltiVec : "); t_ligne(t, saute); }
    } else t_ligne(t, "  AltiVec : absent");
    if (!sonde_etape("empreintes : 68k par le Mixed Mode")) { ok_68k = 0; t_ajout(t, "  68k : "); t_ligne(t, saute); }
    else if (preparer_68k()) {
        unsigned long a = e_crc_68k(1), b = e_crc_ppc(1);
        ligne_emp(t, "68k (Mixed Mode) : CRC-32 de 4 Ko", a, 0);
        t_ajout(t, "  PowerPC : CRC-32 du meme bloc          "); t_hex(t, b);
        t_ligne(t, a == b ? "  identiques" : "  DIFFERENTS : erreur de l'emulateur 68k ou du Mixed Mode !");
    } else t_ligne(t, "  68k : code introuvable (ressource 'GV68')");
}

/* ------------------------------------------------------------------ programme */
static void attendre(void) {          /* après une erreur : le message reste jusqu'à un clic ou une touche */
    EventRecord ev;
    for (;;)
        if (WaitNextEvent(everyEvent, &ev, 30, 0) && (ev.what == mouseDown || ev.what == keyDown)) return;
}

/* 0.21 : « GaiaVoyage auto.txt » à côté de l'application (labo de ShapeShiftShaver, sans personne) : son premier mot
   choisit (banc, complet, graphique) ; la sonde fait ce choix sans rien demander et quitte seule à la fin */
static int lire_auto(void) {
    unsigned char *b = 0;
    long n = pf_lire("GaiaVoyage auto.txt", &b);
    int c = 0;
    if (n > 0 && b) {                                          /* r23 : « tout » : l'enchaînement, sans « performance max » */
        char m = (char)(b[0] | 0x20);
        c = m == 'g' ? 4 : (m == 'c' ? 3 : (m == 'b' ? 2 : (m == 't' ? 7 : 0)));
    }
    if (n >= 0 && b) pf_free(b);
    return c;
}

static int catalogue = 0;             /* 0 : TEST.dataset lisible ; sinon le code de pf_lire_integre (-1 à -4) */

/* 0.22 (demande 5 du fil SSS : un saut à une adresse nulle juste après « Fin normale », sous Windows) : chaque
   étape de la fin est notée dans « GaiaVoyage sortie.txt ». Une fois main terminé, la bibliothèque C appelle ses
   fonctions de fin par des pointeurs rangés à la fin des données du programme : listes de libgcc (__DTOR_LIST__,
   __CTOR_LIST__) et __stdio_exit_handler de newlib (dernier mot des données ; exit() l'appelle s'il n'est pas
   nul ; la sonde ne se sert pas de stdio : il doit rester nul). Un mot non nul y serait appelé comme une
   fonction : c'est le motif relevé par le fil SSS (deux lectures, puis un saut). On relève donc ces cinq mots au
   lancement et à chaque étape de la fin ; un mot non nul (écrit là par erreur : par la sonde ou par l'émulateur)
   est noté, puis remis à zéro pour finir proprement. */
static int journal_ferme = 0;         /* r27 : le visuel final a commencé */
extern void (*__DTOR_LIST__[2])(void);
extern void (*__CTOR_LIST__[2])(void);
extern void (*__stdio_exit_handler)(void);
static unsigned long fin_lancement[5];
static void fin_relever(unsigned long v[5]) {
    v[0] = (unsigned long)__DTOR_LIST__[0]; v[1] = (unsigned long)__DTOR_LIST__[1];
    v[2] = (unsigned long)__CTOR_LIST__[0]; v[3] = (unsigned long)__CTOR_LIST__[1];
    v[4] = (unsigned long)__stdio_exit_handler;
}
static void fin_hexa(Texte *t, const unsigned long v[5]) {
    static const char hexa[] = "0123456789abcdef";
    int i, k;
    for (i = 0; i < 5; i++) {
        char h[10];
        h[0] = ' ';
        for (k = 0; k < 8; k++) h[1 + k] = hexa[(v[i] >> (28 - 4 * k)) & 15];
        h[9] = 0;
        t_ajout(t, h);
    }
    t_ligne(t, "");
}
static void sortie(int etape, const char *quoi) {             /* r23 : à la fin du journal du lancement */
    unsigned long v[5];
    Texte t;
    fin_relever(v);
    t_init(&t, 700);
    if (etape == 1) {
        t_ligne(&t, "");
        t_ligne(&t, "==== Fin du programme (la derniere etape ecrite est la derniere faite) ====");
        t_ligne(&t, "pointeurs de fin de la bibliotheque C (DTOR 0 et 1, CTOR 0 et 1, stdio ; attendu : cinq zeros)");
        t_ajout(&t, "  au lancement :"); fin_hexa(&t, fin_lancement);
    }
    t_ajout(&t, "etape "); t_entier(&t, etape); t_ajout(&t, " sur 4 : "); t_ajout(&t, quoi); t_ajout(&t, " ;"); fin_hexa(&t, v);
    if (v[0] | v[1] | v[2] | v[3] | v[4]) {
        t_ligne(&t, "ANOMALIE : un pointeur de fin n'est pas nul (une valeur ecrite par erreur dans la memoire du programme) ;");
        t_ligne(&t, "remis a zero pour finir proprement. A signaler avec ce fichier.");
        __DTOR_LIST__[0] = 0; __DTOR_LIST__[1] = 0; __CTOR_LIST__[0] = 0; __CTOR_LIST__[1] = 0;
        __stdio_exit_handler = 0;
    }
    if (!journal_ferme) mac9_journal_ajouter(t.b, t.n);        /* r27 : après le visuel final, plus rien n'est écrit */
    pf_free(t.b);
}

/* r23 : une partie du journal du lancement commence : son titre */
static void partie(const char *titre) {
    Texte t;
    t_init(&t, 200);
    t_ligne(&t, "");
    t_ajout(&t, "==== "); t_ajout(&t, titre); t_ligne(&t, " ====");
    mac9_journal_ajouter(t.b, t.n);
    pf_free(t.b);
}
static void au_journal(const char *a, const char *b) { Texte t; t_init(&t, 300); t_ajout(&t, a); t_ligne(&t, b); mac9_journal_ajouter(t.b, t.n); pf_free(t.b); }

/* ------------------------------------------------------------------ r27 : un seul programme d'essai
   (décision d'Alex du 21 déc. 2026, demande 15 du fil SSS). Au lancement, une fenêtre : une case par essai, toutes
   cochées, bouton Lancer (Entrée). Les essais vont du plus court au plus long ; le dernier, le visuel, dure jusqu'au
   clic. Un seul journal (commun_mac9.c : S<révision><machine><mmjjhhmm>.txt), avec en tête un résumé d'une ligne par
   essai, récrite sur place quand l'essai finit.
   r30 (demande d'Alex du 25 déc.) : ne plus avoir à décocher un à un les essais qui ont planté.
   1. Un essai de RAVE, DrawSprocket ou OpenGL qui plante est rattrapé (essayer.c) : les suivants se font.
   2. Si le programme s'arrête quand même, « Gaia etat.txt » garde les essais faits, ceux qui ont planté et ceux qui
      restent : au lancement suivant, seuls ceux qui restent sont cochés ; Lancer continue, dans le même journal.
      « Tout recommencer » oublie tout cela. Le fichier d'une autre version ne sert qu'au journal.
   À la fin normale il ne reste que le journal. */
int monde_essai(char *verdict);                               /* essai_monde.c : r32, le monde calculé ; 0 : bien ; 4 : fait, mais une empreinte est fausse */
int niveau_essai(WindowPtr fenetre, char *verdict);          /* essai_niveau.c : r29, SSS et PP au même niveau */
int rave_essai(WindowPtr fenetre, Texte *t, char *verdict);   /* essai_rave.c */
int ravecheck_essai(WindowPtr fenetre, char *verdict);        /* essai_ravecheck.c : RaveCheck 3 du fil SSS */
long sonde_sss_essai(char *verdict);                          /* essai_sonde_sss.c : la Sonde 1.4 du fil SSS */
int banc_sss_rates(void);
double banc_sss_mhz(void);
#define BANC_ETAT "GaiaVoyage banc etat.txt"                  /* banc_sss.c : l'étape en cours, et celles qu'il saute */
enum { E_MONDE, E_ORBITE, E_NIVEAU, E_THEIERE, E_RAVECHECK, E_ANIM, E_BANC, E_GRAPH, E_SONDE, E_RAVEOGL, E_VISUEL, NESSAIS };
static const char *e_titre[NESSAIS] = {"MONDE", "ORBITE", "NIVEAU", "THEIERE", "RAVECHECK", "ANIMATION", "BANC COMPLET", "BANC GRAPHIQUE", "SONDE SSS", "RAVEOGL", "VISUEL"};
static const char *e_case[NESSAIS] = {
    "Création du monde",                                     /* r36 : toujours, en premier ; pas de case */
    "Orbite des Pléiades, par RAVE s'il marche",
    "Niveau : 30 mesures pour comparer deux machines",
    "Théière : les moteurs RAVE, images par seconde",
    "RaveCheck : 20 scènes par chaque moteur RAVE",
    "Animation, et 22 essais pendant l'animation",
    "Banc complet : processeur, système, robustesse",
    "Banc graphique : QuickDraw, DrawSprocket, OpenGL",
    "Sonde de SSS : 21 684 cas d'instructions",
    "RAVEOGL : le moteur RAVE de Classic",
    "À la fin : le visuel Gaia en plein écran, jusqu'au clic"};
static const char *e_duree[NESSAIS] = {"15 s", "10 s", "30 s", "10 s", "30 s", "3 min", "4 min", "5 min", "10 s", "10 s", ""};
static int e_coche[NESSAIS] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
static const char *e_manque[NESSAIS];                         /* r36 : sans quoi l'essai ne passera pas : décoché d'office ; 0 : rien ne manque */
static Texte manquants, inutiles, inutiles_noms;              /* r36 : le bilan du Dossier Système (composants.c) */
enum { A_FAIRE, FAIT, PLANTE };
static int e_statut[NESSAIS];
static int e_present[NESSAIS] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1};  /* RAVEOGL : seulement dans Classic */
#define GAIA_ETAT "Gaia etat.txt"

static void heure(Texte *t) {
    unsigned long sec;
    DateTimeRec d;
    GetDateTime(&sec); SecondsToDate(sec, &d);
    if (d.hour < 10) t_ajout(t, "0");
    t_entier(t, d.hour); t_ajout(t, d.minute < 10 ? ":0" : ":"); t_entier(t, d.minute);
    t_ajout(t, d.second < 10 ? ":0" : ":"); t_entier(t, d.second);
}
/* l'état : ce qui est en cours, sur le disque avant de commencer */
static int en_cours = -1;                                     /* l'essai */
static char etape[64] = "";                                   /* et ce qu'il fait */
static long resume_a = -1;                                    /* où commence le résumé dans le journal */
static void t_essais(Texte *t, const char *titre, int statut) {
    int e, premier = 1;
    t_ajout(t, titre);
    for (e = 0; e < NESSAIS; e++) {
        if (!e_present[e] || e_statut[e] != statut || (statut == A_FAIRE && (!e_coche[e] || e == en_cours))) continue;
        t_ajout(t, premier ? " : " : ", "); t_ajout(t, e_titre[e]); premier = 0;
    }
    t_ligne(t, premier ? " : (aucun)" : "");
}
static void etat_gaia(void) {
    Texte t;
    t_init(&t, 700);
    t_ligne(&t, "Gaia " GV_VERSION " - etat (essais en cours ; efface a la fin normale)");
    { char m[24]; mac9_machine(m); t_ajout(&t, "machine : "); t_ligne(&t, m); }
    t_ajout(&t, "journal : "); t_ligne(&t, mac9_journal);
    t_ajout(&t, "resume a : "); t_entier(&t, resume_a); t_ligne(&t, "");
    t_ajout(&t, "essai : "); t_ligne(&t, en_cours >= 0 ? e_titre[en_cours] : "(entre deux)");
    t_ajout(&t, "etape : "); t_ligne(&t, etape[0] ? etape : "(debut)");
    t_ajout(&t, "heure : "); heure(&t); t_ligne(&t, "");
    t_essais(&t, "faits", FAIT);
    t_essais(&t, "ont plante", PLANTE);
    t_essais(&t, "restent", A_FAIRE);
    pf_ecrire(GAIA_ETAT, t.b, t.n);
    pf_free(t.b);
}
void gaia_etape(const char *quoi) {
    int i;
    for (i = 0; i < 63 && quoi[i]; i++) etape[i] = quoi[i];
    etape[i] = 0;
    etat_gaia();
}
/* « cle : valeur » dans le fichier d'état ; rend 0 si la clé n'y est pas */
static int champ(const unsigned char *b, long n, const char *cle, char *v, int max) {
    long i = 0;
    v[0] = 0;
    while (i < n) {
        long j = 0;
        while (cle[j] && i + j < n && (char)b[i + j] == cle[j]) j++;
        if (!cle[j] && i + j + 2 < n && b[i + j] == ' ' && b[i + j + 1] == ':') {
            int k = 0;
            for (i += j + 3; i < n && b[i] >= 32 && k < max - 1; i++) v[k++] = (char)b[i];
            v[k] = 0;
            return 1;
        }
        while (i < n && b[i] >= 32) i++;
        while (i < n && b[i] < 32) i++;
    }
    return 0;
}
static int contient(const char *liste, const char *mot) {     /* « A, B, C » */
    while (*liste) {
        const char *q = mot;
        while (*q && *liste == *q) { liste++; q++; }
        if (!*q && (!*liste || *liste == ',')) return 1;
        while (*liste && *liste != ',') liste++;
        while (*liste == ',' || *liste == ' ') liste++;
    }
    return 0;
}
static int contient_debut(const char *l, const char *mot) {   /* « MOT », ou « MOT, … » */
    while (*mot && *l == *mot) { l++; mot++; }
    return !*mot && (!*l || *l == ',');
}
static char arret_ou[110] = "";                               /* l'essai et l'étape de l'arrêt brutal */
static char banc_plante[48] = "";                             /* l'étape du banc qui a planté : il la sautera */
/* Rend 0 : fin normale la dernière fois, ou (r31) l'état d'une autre machine, resté dans le même dossier partagé ; 1 : arrêt brutal de cette version (cases, statuts et journal repris) ;
   2 : arrêt brutal d'une autre version (on repart de zéro). */
static int etat_relire(void) {
    static const char version[] = "Gaia " GV_VERSION " - etat";
    unsigned char *b = 0;
    char v[200], nom[32];
    long n = pf_lire(GAIA_ETAT, &b), i;
    int e, faute = -1;
    Texte t;
    if (n <= 0 || !b) { if (b) pf_free(b); return 0; }
    mac9_machine(nom);
    if (champ(b, n, "machine", v, sizeof v) && !(contient_debut(v, nom))) { pf_free(b); return 0; }
    champ(b, n, "essai", v, sizeof v);
    for (e = 0; e < NESSAIS; e++) if (contient(v, e_titre[e])) faute = e;
    t_init(&t, 128);
    t_ajout(&t, v[0] ? v : "(essai inconnu)");
    if (champ(b, n, "etape", v, 60) && v[0] != '(') { t_ajout(&t, ", "); t_ajout(&t, v); }
    for (i = 0; i < 109 && i < t.n; i++) arret_ou[i] = t.b[i];
    arret_ou[i] = 0;
    pf_free(t.b);
    for (i = 0; version[i] && i < n && (char)b[i] == version[i]; i++) ;
    if (version[i]) { pf_free(b); return 2; }
    if (champ(b, n, "restent", v, sizeof v)) for (e = 0; e < NESSAIS; e++) e_coche[e] = contient(v, e_titre[e]);
    if (champ(b, n, "faits", v, sizeof v)) for (e = 0; e < NESSAIS; e++) if (contient(v, e_titre[e])) e_statut[e] = FAIT;
    if (champ(b, n, "ont plante", v, sizeof v)) for (e = 0; e < NESSAIS; e++) if (contient(v, e_titre[e])) e_statut[e] = PLANTE;
    if (faute >= 0) e_statut[faute] = PLANTE;
    if (e_statut[E_MONDE] == FAIT) e_statut[E_MONDE] = A_FAIRE;      /* r36 : il n'était qu'en mémoire */
    e_coche[E_MONDE] = e_statut[E_MONDE] != PLANTE;
    if (faute == E_BANC || faute == E_GRAPH) {                /* ces deux-là savent sauter l'étape fautive : on les refait */
        unsigned char *bb = 0;
        long nn = pf_lire(BANC_ETAT, &bb);
        if (nn > 0 && bb && champ(bb, nn, "en cours", banc_plante, sizeof banc_plante) && banc_plante[0]) { e_statut[faute] = A_FAIRE; e_coche[faute] = 1; }
        if (bb) pf_free(bb);
    }
    champ(b, n, "journal", nom, sizeof nom);                  /* le même journal, s'il est encore là */
    champ(b, n, "resume a", v, sizeof v);
    for (resume_a = 0, i = 0; v[i] >= '0' && v[i] <= '9'; i++) resume_a = resume_a * 10 + (v[i] - '0');
    if (nom[0] && resume_a > 0 && mac9_existe(nom)) {
        mac9_journal_nommer(nom);
        if (mac9_journal_taille() < resume_a + MAC9_RESUME) mac9_journal[0] = 0;
    }
    if (!mac9_journal[0]) resume_a = -1;
    pf_free(b);
    return 1;
}
/* un fichier d'état resté là : recopié au journal (au plus 900 caractères), en retrait */
static void recopier(Texte *t, const char *nom) {
    unsigned char *b = 0;
    long n = pf_lire(nom, &b), i;
    char c[2];
    if (n <= 0 || !b) { if (b) pf_free(b); return; }
    t_ajout(t, "  ["); t_ajout(t, nom); t_ligne(t, "]");
    t_ajout(t, "    ");
    c[1] = 0;
    for (i = 0; i < n && i < 900; i++) {
        if (b[i] == '\r' || b[i] == '\n') { if (i + 1 < n) { t_ligne(t, ""); t_ajout(t, "    "); } }
        else { c[0] = (b[i] >= 32 && b[i] < 127) ? (char)b[i] : '?'; t_ajout(t, c); }
    }
    t_ligne(t, "");
    pf_free(b);
}
/* La fenêtre du lancement. Rend 1 (Lancer), 0 (Quitter) ou 2 (Tout recommencer). Bouton par défaut à droite, l'autre à
   sa gauche ; à part, à gauche : « Niveau seul » (r29 : l'essai de 30 s sans avoir à décocher les autres), ou, après
   un arrêt brutal, « Tout recommencer ». */
#define CASES 58                      /* haut de la première case, sous le bilan */
#define PAS_CASES (SH < 600 ? 18 : 20)
/* r36 : du texte sur plusieurs lignes (max au plus, la dernière finit alors par « … ») ; rend leur nombre ; dessine s'il le faut */
static int paragraphe(const char *s, int y, int max, int dessiner) {
    char l[260];
    Str255 p;
    int k = 0, n = 0;
    while (*s && n < max) {
        int j = 0, i, trop;
        while (s[j] == ' ') j++;
        while (s[j] && s[j] != ' ') j++;                      /* un mot, et l'espace devant lui */
        if (j > 120) j = 120;
        for (i = 0; i < j; i++) l[k + i] = s[i];
        l[k + j] = 0;
        pascal_mac(l, p);
        trop = k > 0 && (StringWidth(p) > 438 - (n == max - 1 ? 10 : 0) || k + j > 240);
        if (!trop) { k += j; s += j; }
        if (trop || !*s) {
            if (trop && n == max - 1) { l[k] = (char)0xE2; l[k + 1] = (char)0x80; l[k + 2] = (char)0xA6; k += 3; }
            l[k] = 0; pascal_mac(l, p);
            if (dessiner) { MoveTo(16, (short)(y + 12 * n)); DrawString(p); }
            n++; k = 0;
            while (*s == ' ') s++;
        }
    }
    return n;
}
/* r36 (Alex) : au-dessus des cases, ce qui manque au Dossier Système et ce qui n'y sert à rien ; rend sa hauteur */
static int bilan(int dessiner) {
    int k, y = 18;
    Str255 p;
    TextFont(3); TextSize(9);
    for (k = 0; k < 2; k++) {
        TextFace(1);
        pascal_mac(k ? "Inutiles sur cette machine (pilotes d'un matériel absent) :" : "Manquants dans le Dossier Système :", p);
        if (dessiner) { MoveTo(16, (short)y); DrawString(p); }
        TextFace(0);
        y += 12 * (1 + paragraphe(k ? inutiles.b : manquants.b, y + 12, SH < 600 ? 2 : 3, dessiner)) + 5;
    }
    if (dessiner) { MoveTo(16, (short)(y - 7)); LineTo(454, (short)(y - 7)); }
    return y - 7;
}
static int cases(int reprise) {
    WindowPtr w;
    ControlHandle c[NESSAIS], lancer, sortir, gauche;
    Rect r;
    Str255 p;
    int i, n = 0, haut, reponse = -1, y0;
    for (i = 1; i < NESSAIS; i++) n += e_present[i];          /* 0 : le monde, sans case */
    SetRect(&r, 0, 0, 470, 100);
    w = NewCWindow(0, &r, "\pGaia " GV_VERSION, false, noGrowDocProc, (WindowPtr)-1L, true, 0);      /* montrée une fois mesurée */
    if (!w) return 1;                                         /* pas de fenêtre : tout, comme coché */
    SetPort((GrafPtr)w);
    y0 = bilan(0) + CASES;
    haut = y0 + n * PAS_CASES + (reprise ? 44 : 0) + 56;
    SizeWindow(w, 470, (short)haut, false);
    i = (SH - haut) / 3 + 20;
    if (i + haut > SH - 6) i = SH - 6 - haut;                 /* un petit écran : au plus haut, sous la barre des menus */
    MoveWindow(w, (short)((SW - 470) / 2), (short)(i < 40 ? 40 : i), false);
    c[E_MONDE] = 0;
    for (i = 1, n = 0; i < NESSAIS; i++) {
        Texte t;
        const char *fin = e_manque[i] ? e_manque[i] : e_statut[i] == FAIT ? "fait" : e_statut[i] == PLANTE ? "a planté" : e_duree[i];
        c[i] = 0;
        if (!e_present[i]) continue;
        t_init(&t, 200);
        t_ajout(&t, e_case[i]);
        if (fin[0]) { t_ajout(&t, " ("); t_ajout(&t, fin); t_ajout(&t, ")"); }
        pascal_mac(t.b, p);
        pf_free(t.b);
        SetRect(&r, 16, (short)(y0 + n * PAS_CASES), 454, (short)(y0 + n * PAS_CASES + 18));
        c[i] = NewControl(w, &r, p, true, (short)e_coche[i], 0, 1, checkBoxProc, i);
        n++;
    }
    SetRect(&r, 470 - 16 - 90, (short)(haut - 36), 470 - 16, (short)(haut - 16));
    lancer = NewControl(w, &r, "\pLancer", true, 0, 0, 1, pushButProc, 100);
    SetRect(&r, 470 - 16 - 90 - 14 - 90, (short)(haut - 36), 470 - 16 - 90 - 14, (short)(haut - 16));
    sortir = NewControl(w, &r, "\pQuitter", true, 0, 0, 1, pushButProc, 101);
    SetRect(&r, 16, (short)(haut - 36), 16 + 150, (short)(haut - 16));
    gauche = NewControl(w, &r, reprise == 1 ? "\pTout recommencer" : "\pNiveau seul (45 s)", true, 0, 0, 1, pushButProc, 102);
    ShowWindow(w);
    InitCursor();
    while (reponse < 0) {
        EventRecord ev;
        if (!WaitNextEvent(everyEvent, &ev, 30, 0)) continue;
        if (ev.what == updateEvt && (WindowPtr)ev.message == w) {
            Rect b;
            SetPort((GrafPtr)w);
            BeginUpdate(w);
            EraseRect(&((GrafPtr)w)->portRect);
            bilan(1);
            TextFont(0); TextSize(12); TextFace(0);
            MoveTo(16, (short)(y0 - 34));
            pascal_mac("Toujours d'abord : créer le monde (15 s). Puis, au choix :", p); DrawString(p);
            MoveTo(16, (short)(y0 - 16)); TextFont(3); TextSize(9); pascal_mac("Un clic : essai suivant ; Échap ou q : tout arrêter. Journal : Unix, dossier debug.", p); DrawString(p); TextFont(0); TextSize(12);
            if (reprise) {
                Texte m;
                t_init(&m, 200);
                t_ajout(&m, "Arrêt brutal pendant : "); t_ajout(&m, arret_ou);
                MoveTo(16, (short)(y0 + n * PAS_CASES + 20)); pascal_mac(m.b, p); while (StringWidth(p) > 438) p[0]--; DrawString(p);
                m.n = 0;
                if (reprise == 2) t_ajout(&m, "C'était une autre version : tout est à refaire.");
                else if (banc_plante[0]) { t_ajout(&m, "Coché : ce qui reste, sans "); t_ajout(&m, banc_plante); t_ajout(&m, "."); }
                else t_ajout(&m, "Coché : ce qui reste. Lancer continue, dans le même journal.");
                MoveTo(16, (short)(y0 + n * PAS_CASES + 36)); pascal_mac(m.b, p); while (StringWidth(p) > 438) p[0]--; DrawString(p);
                pf_free(m.b);
            }
            DrawControls(w);
            b = (**lancer).contrlRect;                        /* l'anneau du bouton par défaut */
            InsetRect(&b, -4, -4); PenSize(3, 3); FrameRoundRect(&b, 16, 16); PenNormal();
            EndUpdate(w);
        } else if (ev.what == updateEvt) { BeginUpdate((WindowPtr)ev.message); EndUpdate((WindowPtr)ev.message); }
        else if (ev.what == keyDown) {
            char k = (char)(ev.message & charCodeMask);
            if (k == 0x0D || k == 0x03) reponse = 1;
            else if (k == 0x1B || ((ev.modifiers & cmdKey) && (k == 'q' || k == 'Q' || k == 'w' || k == 'W' || k == '.'))) reponse = 0;
        } else if (ev.what == mouseDown) {
            WindowPtr ou;
            short part = FindWindow(ev.where, &ou);
            if (part == inSysWindow) SystemClick(&ev, ou);
            else if (ou != w) continue;
            else if (part == inDrag) DragWindow(w, ev.where, &qd.screenBits.bounds);
            else if (part == inGoAway) { if (TrackGoAway(w, ev.where)) reponse = 0; }
            else if (part == inContent) {
                ControlHandle touche = 0;
                Point pt = ev.where;
                SetPort((GrafPtr)w);
                GlobalToLocal(&pt);
                if (FindControl(pt, w, &touche) && touche && TrackControl(touche, pt, 0)) {
                    if (touche == lancer) reponse = 1;
                    else if (touche == sortir) reponse = 0;
                    else if (touche == gauche) {
                        for (i = 0; i < NESSAIS; i++) if (c[i]) SetControlValue(c[i], (short)(reprise == 1 || i == E_NIVEAU));
                        reponse = reprise == 1 ? 2 : 1;
                    }
                    else SetControlValue(touche, (short)!GetControlValue(touche));
                }
            }
        }
    }
    for (i = 1; i < NESSAIS; i++) e_coche[i] = c[i] && GetControlValue(c[i]) != 0;
    DisposeWindow(w);                                         /* et ses contrôles */
    return reponse;
}

/* r30 : les essais de RAVE, sous garde (essayer.c) */
typedef struct { int e; char verdict[100]; } Travail;
static void faire(void *p) {
    Travail *x = (Travail *)p;
    Texte t;
    t_init(&t, 6000);
    if (x->e == E_NIVEAU) niveau_essai(fen, x->verdict);
    else if (x->e == E_THEIERE) { rave_essai(fen, &t, x->verdict); mac9_journal_ajouter(t.b, t.n); }
    else if (x->e == E_RAVECHECK) ravecheck_essai(fen, x->verdict);
    else {                                                    /* RAVEOGL seul, d'abord la théière, puis RaveCheck contre le moteur d'Apple */
        char v[100];
        mac9_raveogl = 1;
        rave_essai(fen, &t, x->verdict);
        mac9_journal_ajouter(t.b, t.n);
        ravecheck_essai(fen, v);
        t.n = 0;
        t_ajout(&t, x->verdict); t_ajout(&t, " ; "); t_ajout(&t, v);
        { int i; for (i = 0; i < 99 && i < t.n; i++) x->verdict[i] = t.b[i]; x->verdict[i] = 0; }
        mac9_raveogl = 0;
    }
    pf_free(t.b);
}

static void ligne_resume(long position, int e, const char *suite) {
    Texte t;
    int k;
    t_init(&t, 200);
    t_ajout(&t, e_titre[e]);
    for (k = 0; e_titre[e][k]; k++) ;
    for (; k < 15; k++) t_ajout(&t, " ");
    t_ajout(&t, ": "); t_ajout(&t, suite);
    mac9_journal_ligne_a(position, t.b);
    pf_free(t.b);
}

static const char *resume_manque(int e) {                     /* r36 */
    static char s[60];
    int i, k = 0;
    for (i = 0; "decoche d'office : "[i]; i++) s[k++] = "decoche d'office : "[i];
    for (i = 0; e_manque[e][i] && k < 59; i++) s[k++] = e_manque[e][i];
    s[k] = 0;
    return s;
}
/* le début du journal : en-tête, circonstances d'un arrêt brutal, résumé réservé */
static void journal_commencer(long *pos, int reprise) {
    Texte t;
    char sssi[201];
    int e, premier, n = 0;
    mac9_journal_nommer(0);
    t_init(&t, 3000);
    t_ajout(&t, "Gaia " GV_VERSION " - journal "); t_ajout(&t, mac9_journal); t_ajout(&t, " - lance a "); heure(&t); t_ligne(&t, " ; programme construit le " __DATE__ " a " __TIME__);
    if (mac9_sssi(sssi, 201)) { t_ajout(&t, "SSSi : "); t_ligne(&t, sssi); }
    else if (mac9_identite(sssi, 201)) { t_ajout(&t, "Emulateur : "); t_ligne(&t, sssi); }
    else if (mac9_classic(sssi, 24)) { t_ajout(&t, "SSSi : absent ; Classic dans Mac OS X "); t_ligne(&t, sssi[0] ? sssi : "(version illisible)"); }
    else t_ligne(&t, "SSSi : absent (vrai Mac, ou autre emulateur)");
    t_ajout(&t, "Journal et etat : "); t_ligne(&t, mac9_sortie);
    t_ajout(&t, "Essais coches :");
    for (e = 0, premier = 1; e < NESSAIS; e++) if (e_coche[e]) { t_ajout(&t, premier ? " " : ", "); t_ajout(&t, e_titre[e]); premier = 0; }
    if (premier) t_ajout(&t, " aucun");
    t_ajout(&t, " ; decoches :");
    for (e = 0, premier = 1; e < NESSAIS; e++) if (e_present[e] && !e_coche[e]) { t_ajout(&t, premier ? " " : ", "); t_ajout(&t, e_titre[e]); premier = 0; }
    t_ligne(&t, premier ? " aucun" : "");
    t_ajout(&t, "Dossier Systeme, manquants : "); t_ligne(&t, manquants.b);      /* r36 */
    t_ajout(&t, "Dossier Systeme, inutiles sur cette machine : "); t_ligne(&t, inutiles.b);
    if (inutiles_noms.n) { t_ajout(&t, "  un par un : "); t_ligne(&t, inutiles_noms.b); }
    t_ligne(&t, "Pas encore dans ce programme : les essais du reseau.");
    t_ligne(&t, "Pour compare.py : la Sonde est la partie qui va de la ligne « # ShapeShift Probe » a la ligne « # done ».");
    if (catalogue != 0) t_ligne(&t, catalogue == -1 ? "Catalogue reduit : absent de l'application" : "Catalogue reduit : illisible");
    if (reprise) {
        t_ligne(&t, "ARRET BRUTAL au lancement precedent (son fichier d'etat etait encore la) ; ce qu'il disait :");
        recopier(&t, GAIA_ETAT);
        recopier(&t, BANC_ETAT);
        recopier(&t, "GaiaVoyage etat.txt");
    }
    t_ligne(&t, "RESUME : une ligne par essai, completee quand il finit (EN COURS qui reste = arret brutal pendant cet essai)");
    mac9_journal_ajouter(t.b, t.n);
    resume_a = mac9_journal_taille();
    t.n = 0;
    for (e = 0; e < NESSAIS; e++) {
        int k;
        if (!e_present[e]) continue;
        pos[e] = resume_a >= 0 ? resume_a + (long)n++ * (MAC9_RESUME + 1) : -1;
        for (k = 0; k < MAC9_RESUME; k++) t_ajout(&t, " ");
        t_ligne(&t, "");
    }
    mac9_journal_ajouter(t.b, t.n);
    pf_free(t.b);
    for (e = 0; e < NESSAIS; e++) if (e_present[e])
        ligne_resume(pos[e], e, e_statut[e] == FAIT ? "fait au lancement precedent (autre journal)" : e_statut[e] == PLANTE ? "PLANTE au lancement precedent"
            : e_coche[e] ? "en attente" : e_manque[e] ? resume_manque(e) : "decoche");
}
/* r30 : après un arrêt brutal, le même journal continue */
static void journal_reprendre(long *pos) {
    Texte t;
    int e, n = 0;
    t_init(&t, 2000);
    t_ligne(&t, "");
    t_ajout(&t, "==== REPRISE a "); heure(&t); t_ajout(&t, ", apres un ARRET BRUTAL pendant : "); t_ajout(&t, arret_ou); t_ligne(&t, " ====");
    recopier(&t, GAIA_ETAT);
    recopier(&t, BANC_ETAT);
    recopier(&t, "GaiaVoyage etat.txt");
    mac9_journal_ajouter(t.b, t.n);
    for (e = 0; e < NESSAIS; e++) {
        if (!e_present[e]) continue;
        pos[e] = resume_a + (long)n++ * (MAC9_RESUME + 1);
        if (contient_debut(arret_ou, e_titre[e])) {
            t.n = 0;
            t_ajout(&t, "PLANTE (arret brutal) ; "); t_ajout(&t, arret_ou);
            ligne_resume(pos[e], e, t.b);
        } else if (e_statut[e] == A_FAIRE && !e_coche[e]) ligne_resume(pos[e], e, "decoche");
    }
    pf_free(t.b);
}

int main(void) {
    GDHandle gd;
    int w, h, e, reprise, neuf, automatique, total, rang = 0, monde_pret = 0;
    long pos[NESSAIS];
    fin_relever(fin_lancement);           /* 0.22 : avant tout le reste */
    mac9_demarrer();
    gd = GetMainDevice();
    if (gd) { ecran = (**gd).gdRect; profondeur = (**(**gd).gdPMap).pixelSize; }
    else SetRect(&ecran, 0, 0, 640, 480);
    SW = ecran.right - ecran.left; SH = ecran.bottom - ecran.top;
    pf_ecran(&w, &h);
    {                                     /* le catalogue réduit, rangé dans l'application : lisible ? (contrôlé une fois ici) */
        unsigned char *b = 0;
        long n = pf_lire_integre(&b);
        catalogue = n > 0 ? 0 : (int)n;
        if (b) pf_free(b);
    }
    {
        char mosx[24];
        e_present[E_RAVEOGL] = mac9_classic(mosx, sizeof mosx) != 0;
        if (!e_present[E_RAVEOGL]) e_coche[E_RAVEOGL] = 0;
    }
    reprise = etat_relire();
    {                                     /* r36 (Alex) : ce qui manque au Dossier Système : les essais qui ne passeraient pas sont décochés d'office */
        int m;
        t_init(&manquants, 400); t_init(&inutiles, 400); t_init(&inutiles_noms, 1200);
        m = mac9_composants(&manquants, &inutiles, &inutiles_noms);
        if (m & 1) e_manque[E_THEIERE] = e_manque[E_RAVECHECK] = e_manque[E_RAVEOGL] = "il manque RAVE";
        else if (m & 2) e_manque[E_RAVEOGL] = "il manque OpenGL";
        for (e = 0; e < NESSAIS; e++) if (e_manque[e]) e_coche[e] = 0;
    }
    neuf = reprise != 1;                  /* une série neuve, ou la suite de celle qui s'est arrêtée */
    automatique = lire_auto() != 0;       /* « GaiaVoyage auto.txt » : tout, sans fenêtre ni visuel (personne pour l'arrêter) */
    if (automatique) e_coche[E_VISUEL] = 0;
    else {
        int reponse = cases(reprise);
        if (!reponse) return 0;
        if (reponse == 2) {               /* tout recommencer : un nouveau journal, et rien à sauter */
            for (e = 0; e < NESSAIS; e++) { e_statut[e] = A_FAIRE; e_coche[e] = e_present[e] && !e_manque[e]; }      /* le monde aussi */
            mac9_journal[0] = 0;
            neuf = 1;
        }
    }
    if (mac9_journal[0]) journal_reprendre(pos);
    else journal_commencer(pos, reprise);
    if (neuf) mac9_effacer(BANC_ETAT);    /* rien à sauter */
    if (!reprise) mac9_effacer("GaiaVoyage etat.txt");        /* r31 : s'il est là, il est à une autre machine */
    for (e = 0; e < NESSAIS; e++) if (e_coche[e]) e_statut[e] = A_FAIRE;       /* coché : à faire, même s'il avait planté */
    masquer(1);
    fen = NewCWindow(0, &ecran, "\pGaia", true, plainDBox, (WindowPtr)-1L, false, 0);
    if (!fen) { masquer(0); return 1; }
    SetPort((GrafPtr)fen);
    tout_redessiner();
    /* ---- le monde, puis les essais, du plus court au plus long ; le visuel à la fin */
    for (e = total = 0; e < NESSAIS; e++) total += e_coche[e];
    for (e = 0; e < NESSAIS; e++) {
        Texte v;
        double t0;
        int r = 0, exception = 0, affiche = e == E_ORBITE || e == E_ANIM || e == E_VISUEL;
        char par[120];
        if (!e_coche[e]) continue;
        rang++;
        if (quitter == 2) { ligne_resume(pos[e], e, "pas fait (tout arrete avant)"); continue; }
        if (affiche && !monde_pret) { ligne_resume(pos[e], e, "SAUTE : pas de monde a afficher (voir MONDE)"); continue; }
        en_cours = e;
        gaia_etape("");
        t_init(&v, 300);
        t_ajout(&v, "EN COURS depuis "); heure(&v);
        ligne_resume(pos[e], e, v.b);
        v.n = 0;
        partie(e_titre[e]);
        {                                 /* r36 : l'essai commence sur un écran propre, avec son nom ; les vieux clics sont oubliés */
            Texte t;
            int i;
            t_init(&t, 120);
            t_ajout(&t, e_titre[e]); t_ajout(&t, " ("); t_entier(&t, rang); t_ajout(&t, " sur "); t_entier(&t, total); t_ajout(&t, ")");
            for (i = 0; i < 79 && i < t.n; i++) titre_essai[i] = t.b[i];
            titre_essai[i] = 0;
            pf_free(t.b);
            pf_ecran(&w, &h);
            FlushEvents(mDownMask | keyDownMask | autoKeyMask, 0);
            quitter = 0; debut_tics = (long)TickCount();
        }
        if (affiche) {                    /* qui va dessiner : dit à l'écran avant, deux secondes et demie */
            Texte t;
            int rave = rave_prevoir(par);
            t_init(&t, 300);
            t_ajout(&t, e == E_ORBITE ? "Orbite des Pléiades" : e == E_ANIM ? "Animation et ses essais" : "Le visuel, jusqu'au clic");
            t_ajout(&t, " ; dessin : "); t_ajout(&t, par);
            pf_message(t.b);
            if (!rave) texte2("Sans RAVE : moins d'étoiles, un ciel moins lisse dans les virages, pas de nébulosités.");
            pf_free(t.b);
            t0 = pf_secondes();
            while (pf_secondes() - t0 < 2.5 && !pf_interrompu()) { LONGINT x; Delay(3, &x); }
            if (quitter == 1 && e == E_VISUEL) quitter = 0;
        }
        t0 = pf_secondes();
        if (quitter) ;                    /* un clic pendant l'annonce : essai suivant */
        else if (e == E_MONDE) {
            char verdict[100];
            r = monde_essai(verdict);
            monde_pret = r == 0 || r == 4;
            t_ajout(&v, verdict);
        } else if (e == E_ORBITE) {       /* r33 (Alex) : dix secondes autour des Pléiades, tout de suite */
            Texte t;
            sonde_orbite = 10.0; sonde_ips = 0.0; sonde_bilan[0] = 0;
            rave_dessiner(sonde_performance, par);
            sonde_orbite = 0.0;
            t_init(&t, 600);
            t_ajout(&t, "Dessin : "); t_ligne(&t, par);
            t_ajout(&t, "Orbite des Pleiades : "); t_ligne(&t, sonde_bilan);
            if (!quitter) { t_ajout(&t, "NIVEAU monde.orbite "); t_reel(&t, sonde_ips, 1); t_ligne(&t, " images/s"); }      /* sautée : pas une mesure */
            if (sonde_reduites) { t_ajout(&t, "# monde.orbite : "); t_entier(&t, sonde_reduites); t_ajout(&t, " etoiles lues au lieu de 30000, "); t_entier(&t, (long)(100.0f * sonde_gaz + 0.5f)); t_ligne(&t, " % du gaz, pour tenir 15 images/s : ce n'est plus le meme travail"); }
            mac9_journal_ajouter(t.b, t.n);
            pf_free(t.b);
            t_reel(&v, sonde_ips, 1); t_ajout(&v, " images/s ; "); t_ajout(&v, par);
        } else if (e == E_NIVEAU || e == E_THEIERE || e == E_RAVECHECK || e == E_RAVEOGL) {
            static Travail x;
            char mots[100];
            Texte t;
            long erreur = 0;
            if (e == E_RAVEOGL && !mac9_opengl(&erreur)) {     /* r36 : la cause du plantage est connue : inutile de le refaire */
                t_ajout(&v, "pas essaye : OpenGL pour Mac OS 9 absent (OpenGLLibrary : erreur "); t_entier(&v, erreur); t_ajout(&v, ")");
                au_journal("RAVEOGL dessine par OpenGL, absent de ce Dossier Systeme : il appellerait une fonction absente. ", v.b);
            } else {
                if (e != E_NIVEAU) pf_message(e == E_THEIERE ? "Théière : les moteurs RAVE, une seconde par mesure…" :
                    e == E_RAVECHECK ? "RaveCheck : les mêmes scènes par chaque moteur RAVE…" : "RAVEOGL, le moteur RAVE de Classic : théière, puis RaveCheck…");
                x.e = e; x.verdict[0] = 0;
                t_init(&t, 1200);
                exception = mac9_essayer(faire, &x, mots, &t);
                mac9_raveogl = 0;
                if (exception) {
                    Texte m;
                    t_init(&m, 1400);
                    t_ajout(&m, "PLANTE, rattrape (les essais suivants se font), pendant : "); t_ligne(&m, etape);
                    t_ajout(&m, t.b);
                    mac9_journal_ajouter(m.b, m.n);
                    pf_free(m.b);
                    t_ajout(&v, "PLANTE : "); t_ajout(&v, etape); t_ajout(&v, " ; "); t_ajout(&v, mots);
                } else t_ajout(&v, x.verdict);
                pf_free(t.b);
            }
        } else if (e == E_SONDE) {
            char verdict[100];
            pf_message("Sonde de SSS : 21 684 cas d'instructions, une dizaine de secondes…");
            sonde_sss_essai(verdict);
            t_ajout(&v, verdict);
        } else if (e == E_BANC) {
            banc_sss_lancer(1, altivec);
            t_ajout(&v, "frequence equivalente "); t_reel(&v, banc_sss_mhz(), 0); t_ajout(&v, " MHz ; essais sautes ou rates : ");
            t_entier(&v, banc_sss_rates());
        } else if (e == E_GRAPH) {
            banc_graph_lancer(fen);
            t_ajout(&v, "essais sautes ou rates : "); t_entier(&v, banc_sss_rates());
        } else if (e == E_ANIM) {
            sonde_passes_max = 1; sonde_ips = 0.0; dessine = 1;
            r = rave_dessiner(sonde_lancer, par);
            sonde_passes_max = 0; dessine = 0;
            if (r) { t_ajout(&v, "ARRET, code "); t_entier(&v, r); }
            else {
                t_reel(&v, sonde_ips, 1); t_ajout(&v, " images/s (15 tenu a "); t_reel(&v, sonde_tenue, 0); t_ajout(&v, " %), "); t_entier(&v, (long)sonde_etoiles);
                t_ajout(&v, " etoiles ; "); t_ajout(&v, par);
            }
        } else {                          /* le visuel : le résumé est écrit AVANT ; ensuite le journal ne bouge plus */
            t_ajout(&v, "lance a "); heure(&v); t_ajout(&v, " ; "); t_ajout(&v, par); t_ajout(&v, " ; une ligne au journal, puis plus rien");
            ligne_resume(pos[e], e, v.b);
            sonde_visuel = 1;
            journal_ferme = 1;
            rave_dessiner(sonde_performance, par);
            sonde_visuel = 0;
            pf_free(v.b);
            break;
        }
        {
            Texte l;
            t_init(&l, 400);
            if (!exception) { t_ajout(&l, quitter == 1 ? "SAUTE par un clic apres " : quitter ? "ARRETE par l'utilisateur apres " : "fait en "); t_reel(&l, pf_secondes() - t0, 1); t_ajout(&l, " s"); if (v.n) t_ajout(&l, " ; "); }
            t_ajout(&l, v.b);
            ligne_resume(pos[e], e, l.b);
            pf_free(l.b);
        }
        pf_free(v.b);
        e_statut[e] = exception ? PLANTE : FAIT;
        en_cours = -1;
    }
    titre_essai[0] = 0;
    pf_ecran(&w, &h);
    mac9_effacer(GAIA_ETAT);              /* fin normale : il ne reste que le journal */
    mac9_effacer(BANC_ETAT);
    if (!e_coche[E_VISUEL] && !automatique && quitter != 2) {      /* r29 : sans le visuel, le programme se fermait sans un mot */
        Texte t;
        t_init(&t, 200);
        t_ajout(&t, "Fini. Journal : "); t_ajout(&t, mac9_journal); t_ajout(&t, "   (un clic, ou la touche q, pour quitter)");
        pf_message(t.b);
        pf_free(t.b);
        FlushEvents(mDownMask | keyDownMask | autoKeyMask, 0); quitter = 0; debut_tics = 0;
        while (!pf_interrompu()) { LONGINT x; Delay(6, &x); }
    }
    sortie(1, "essais finis, avant le nettoyage");
    banc_sss_nettoyer();                  /* tâches, FPSCR, VSCR, fichiers temporaires : rendus quoi qu'il arrive */
    sortie(2, "nettoyage fait (taches, FPSCR, VSCR, fichiers temporaires)");
    masquer(0);
    DisposeWindow(fen);
    sortie(3, "barre des menus et fenetre rendues");
    sortie(4, "fin de main : la suite est la sortie de la bibliotheque C, puis ExitToShell");
    return 0;
}
