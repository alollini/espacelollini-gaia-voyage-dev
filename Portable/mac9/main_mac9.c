/* GaiaVoyage — coque Mac OS 9 du noyau portable (0.13) : une fenêtre, le banc d'essai, le journal à côté de
   l'application (« GaiaVoyage journal.txt » : ASCII pur, retours CR, pour SimpleText comme pour un Mac récent).
   0.13 : le catalogue réduit est rangé dans l'application (ressource 'GVdt' 128, lue par morceau dans un bloc
   à nous : pas de double occupation de la mémoire) ; GaiaPetit.dat à côté reste possible. Pas de 3D : en Classic
   (Tiger) et dans SheepShaver ou ShapeShiftShaver, Mac OS 9 n'a pas d'accélération 3D ; tout est rendu par le
   processeur et recopié (CopyBits). Le commun avec la sonde : commun_mac9.c.
   Arrêt : Cmd-Q, Cmd-point, Échap ou la case de fermeture. */
#include "commun_mac9.h"

#define BANDE 20                  /* bande d'état en bas de la fenêtre */

static WindowPtr fen;
static GWorldPtr gw = 0;
static int gww = 0, gwh = 0, largeur = 640, hauteur = 480, quitter = 0;
static Str255 etat;

/* ------------------------------------------------------------------ fenêtre */
static void zone_image(Rect *r, int w, int h) {               /* image centrée, réduite si la fenêtre est petite */
    int hl = hauteur - BANDE, iw = w, ih = h;
    if (iw > largeur) { ih = ih * largeur / iw; iw = largeur; }
    if (ih > hl) { iw = iw * hl / ih; ih = hl; }
    SetRect(r, (largeur - iw) / 2, (hl - ih) / 2, (largeur - iw) / 2 + iw, (hl - ih) / 2 + ih);
}

static void dessiner_etat(void) {
    Rect r;
    SetPort((GrafPtr)fen);
    SetRect(&r, 0, hauteur - BANDE, largeur, hauteur);
    ForeColor(blackColor);
    PaintRect(&r);
    ForeColor(whiteColor);
    TextFont(0); TextSize(12);
    MoveTo(6, hauteur - 6);
    DrawString(etat);
    ForeColor(blackColor);
}

static void recopier(void) {                                  /* la dernière image (gardée dans le GWorld) */
    Rect src, dst;
    PixMapHandle pm;
    if (!gw) return;
    pm = GetGWorldPixMap(gw);
    if (!LockPixels(pm)) return;
    SetPort((GrafPtr)fen);
    ForeColor(blackColor); BackColor(whiteColor);           /* sinon CopyBits teinte l'image */
    SetRect(&src, 0, 0, gww, gwh);
    zone_image(&dst, gww, gwh);
    CopyBits(&((GrafPtr)gw)->portBits, &((GrafPtr)fen)->portBits, &src, &dst, srcCopy, 0);
    UnlockPixels(pm);
}

void pf_afficher(const unsigned int *image, int w, int h) {
    PixMapHandle pm;
    unsigned char *base;
    long rb;
    int y, x;
    if (!gw || gww != w || gwh != h) {
        Rect r;
        Rect plein;
        if (gw) DisposeGWorld(gw);
        gw = 0;
        SetRect(&r, 0, 0, w, h);
        if (NewGWorld(&gw, 32, &r, 0, 0, 0) != noErr) {
            if (NewGWorld(&gw, 32, &r, 0, 0, useTempMem) != noErr) { gw = 0; return; }   /* mémoire temporaire */
        }
        gww = w; gwh = h;
        SetPort((GrafPtr)fen);
        SetRect(&plein, 0, 0, largeur, hauteur - BANDE);
        ForeColor(blackColor); PaintRect(&plein);           /* fond noir autour d'une image plus petite */
    }
    pm = GetGWorldPixMap(gw);
    if (!LockPixels(pm)) return;
    base = (unsigned char *)GetPixBaseAddr(pm);
    rb = (**pm).rowBytes & 0x3FFF;
    for (y = 0; y < h; y++) {                                /* même format : 0x00RRGGBB, gros-boutiste */
        unsigned int *l = (unsigned int *)(base + (long)y * rb);
        const unsigned int *s = image + (long)y * w;
        for (x = 0; x < w; x++) l[x] = s[x];
    }
    UnlockPixels(pm);
    recopier();
}

void pf_message(const char *t) { pascal_mac(t, etat); dessiner_etat(); }

int pf_interrompu(void) {
    EventRecord ev;
    WindowPtr w;
    short part;
    while (WaitNextEvent(everyEvent, &ev, 0, 0)) {
        if (ev.what == mouseDown) {
            part = FindWindow(ev.where, &w);
            if (part == inGoAway && w == fen && TrackGoAway(w, ev.where)) quitter = 1;
            else if (part == inDrag && w == fen) DragWindow(w, ev.where, &qd.screenBits.bounds);
            else if (part == inSysWindow) SystemClick(&ev, w);
        } else if (ev.what == keyDown || ev.what == autoKey) {
            char c = (char)(ev.message & charCodeMask);
            if (c == 0x1B || ((ev.modifiers & cmdKey) && (c == 'q' || c == 'Q' || c == '.'))) quitter = 1;
        } else if (ev.what == updateEvt) {
            w = (WindowPtr)ev.message;
            BeginUpdate(w);
            if (w == fen) { recopier(); dessiner_etat(); }
            EndUpdate(w);
        }
    }
    return quitter;
}

void pf_infos(void *t) { mac9_infos((Texte *)t); }

#ifdef AVEC_ALTIVEC
double vecteurs_altivec(long n);                  /* vecteurs_altivec.c, compilé avec -maltivec */
#endif
double pf_vecteurs(long n) {
#ifdef AVEC_ALTIVEC
    if (altivec) return vecteurs_altivec(n);
#endif
    (void)n;
    return 0.0;
}
/* ------------------------------------------------------------------ programme */
int main(void) {
    Rect r;
    GDHandle gd;
    EventRecord ev;
    mac9_demarrer();
    gd = GetMainDevice();
    if (gd) {
        Rect e = (**gd).gdRect;
        largeur = e.right - e.left - 16; hauteur = e.bottom - e.top - 60;
        if (largeur > 1024) largeur = 1024;
        if (hauteur > 768 + BANDE) hauteur = 768 + BANDE;
    }
    SetRect(&r, 8, 48, 8 + largeur, 48 + hauteur);
    fen = NewCWindow(0, &r, "\pGaiaVoyage 0.14 - banc d'essai", true, documentProc, (WindowPtr)-1L, true, 0);
    SetPort((GrafPtr)fen);
    { Rect p; SetRect(&p, 0, 0, largeur, hauteur); ForeColor(blackColor); PaintRect(&p); }
    pf_message("Banc d'essai : Cmd-Q, Échap ou la case de fermeture pour arrêter.");
    banc_lancer();
    while (!quitter) {                                       /* la fenêtre reste ouverte : dernière image */
        if (WaitNextEvent(everyEvent, &ev, 30, 0)) {
            if (ev.what == mouseDown) {
                WindowPtr w;
                short part = FindWindow(ev.where, &w);
                if (part == inGoAway && w == fen && TrackGoAway(w, ev.where)) quitter = 1;
                else if (part == inDrag && w == fen) DragWindow(w, ev.where, &qd.screenBits.bounds);
                else if (part == inSysWindow) SystemClick(&ev, w);
            } else if (ev.what == keyDown) {
                char c = (char)(ev.message & charCodeMask);
                if (c == 0x1B || ((ev.modifiers & cmdKey) && (c == 'q' || c == 'Q' || c == '.'))) quitter = 1;
            } else if (ev.what == updateEvt) {
                WindowPtr w = (WindowPtr)ev.message;
                BeginUpdate(w);
                if (w == fen) { recopier(); dessiner_etat(); }
                EndUpdate(w);
            }
        }
    }
    return 0;
}
