/* GaiaVoyage — sonde pour Mac OS 9 : banc graphique (0.21 ; demande d'Alex du 16 déc. 2026 ; ORCHESTRE 002, D1).
   Inclus par banc_sss.c : mêmes journal, fichier d'état, chien de garde et résumé que le banc.

   But : combien d'images par seconde, et combien de points, de triangles et de sprites par image, à chaque niveau
   graphique de Mac OS 9. Ici le niveau QuickDraw est mesuré ; DrawSprocket, RAVE, QuickDraw 3D, OpenGL et Glide sont
   seulement cherchés (présents ou non) : un niveau mesuré de plus par version, chacun après l'essai du précédent.

   Mesure : rien n'est bridé (plus de 60 images/s possibles). Trois tailles : 640 x 480, 960 x 540, tout l'écran.
   Scènes, chacune à plusieurs charges :
     recopie       le tampon (GWorld) recopié à l'écran par CopyBits, sans dessin : le plafond de l'affichage ;
                   deux tampons alternés, pour que toute l'image change à chaque fois
     points        le programme écrit lui-même ses points dans le tampon, puis recopie
     poly          triangles de QuickDraw (PaintPoly) dans le tampon, puis recopie
     textures      sprites de 64 x 64 par CopyBits (un sur deux agrandi à 128 x 128) dans le tampon, puis recopie
     direct.rect   PaintRect directement à l'écran (là où agissent les crochets de ShapeShiftShaver)
     direct.copie  CopyBits de l'écran vers l'écran, blocs de 128 x 128
   Empreinte de chaque palier : CRC de la zone de l'écran après une première image toujours la même, lu dans la
   mémoire vidéo sans passer par QuickDraw (octet inutilisé des pixels écarté) : égale avec et sans accélération si
   le dessin est exact. Le résumé compare au passage précédent (« GaiaVoyage graph resultats.txt »). */

#define GFX_PAS 1.5                           /* secondes par palier */
typedef struct { GWorldPtr g; PixMapHandle pm; unsigned char *base; long oct; } Tampon;
typedef void (*GfxScene)(long n, long image);
typedef struct { const char *scene, *unite; GfxScene f; int montrer; long paliers[3]; int np; } GfxEssai;

static WindowPtr gfx_fen;
static GDHandle gfx_gd;
static Rect gfx_ecran, gfx_zone, gfx_r;       /* l'écran ; la zone dessinée (dans la fenêtre) ; le tampon (0, 0, W, H) */
static int gfx_W, gfx_H, gfx_prof;            /* taille en cours ; profondeur des tampons (16 ou 32 bits) */
static Tampon gfx_a, gfx_b, gfx_tex;
static PolyHandle gfx_poly;
static ul32 gfx_graine;
static unsigned char gfx_rangee[4 * 4096 + 8];

static ul32 gfx_alea(void) { gfx_graine = gfx_graine * 1664525u + 1013904223u; return gfx_graine >> 8; }   /* 24 bits */
static int gfx_dans(ul32 a, int etendue) { return etendue > 0 ? (int)(((a & 0xFFFFu) * (ul32)etendue) >> 16) : 0; }

static int gfx_tampon(Tampon *t, int w, int h) {
    Rect r;
    SetRect(&r, 0, 0, (short)w, (short)h);
    t->g = 0;
    if (NewGWorld(&t->g, (short)gfx_prof, &r, 0, 0, 0) != noErr || !t->g) {
        t->g = 0;                                              /* sinon dans la mémoire temporaire */
        if (NewGWorld(&t->g, (short)gfx_prof, &r, 0, 0, useTempMem) != noErr || !t->g) { t->g = 0; return 0; }
    }
    t->pm = GetGWorldPixMap(t->g);
    LockPixels(t->pm);
    t->base = (unsigned char *)GetPixBaseAddr(t->pm);
    t->oct = (long)((**t->pm).rowBytes & 0x3FFF);
    return t->base != 0;
}
static void gfx_liberer(Tampon *t) { if (t->g) { UnlockPixels(t->pm); DisposeGWorld(t->g); t->g = 0; } }

static void gfx_ecrire(unsigned char *l, int x, ul32 rvb) {    /* un pixel 0x00RRVVBB dans une rangée du tampon */
    if (gfx_prof == 32) ((unsigned int *)l)[x] = (unsigned int)rvb;
    else ((unsigned short *)l)[x] = (unsigned short)(((rvb >> 9) & 0x7C00u) | ((rvb >> 6) & 0x03E0u) | ((rvb >> 3) & 0x1Fu));
}
static void gfx_motif(Tampon *t, int w, int h, int decale) {   /* dégradé et damier, toujours les mêmes */
    int x, y;
    for (y = 0; y < h; y++) {
        unsigned char *l = t->base + (long)y * t->oct;
        for (x = 0; x < w; x++)
            gfx_ecrire(l, x, ((ul32)((x + decale) & 255) << 16) | ((ul32)((y + decale) & 255) << 8)
                             | (ul32)((((x + decale) ^ y) & 16) ? 255 : 64));
    }
}
static void gfx_vers_ecran(void) { SetGWorld((CGrafPtr)gfx_fen, gfx_gd); }
static void gfx_montrer(Tampon *t) {
    gfx_vers_ecran();
    ForeColor(blackColor); BackColor(whiteColor);              /* sinon CopyBits teinte l'image */
    CopyBits((BitMap *)*t->pm, &((GrafPtr)gfx_fen)->portBits, &gfx_r, &gfx_zone, srcCopy, 0);
}
/* CRC de la zone, lu dans la mémoire vidéo (pas par QuickDraw : la lecture ne peut pas être accélérée elle-même) */
static ul32 gfx_crc_ecran(void) {
    PixMapHandle pm = (**gfx_gd).gdPMap;
    const unsigned char *base = (const unsigned char *)(**pm).baseAddr;
    long oct = (long)((**pm).rowBytes & 0x3FFF);
    int prof = (**pm).pixelSize, x, y, w = gfx_W > 4096 ? 4096 : gfx_W;
    long gauche = (long)gfx_ecran.left + gfx_zone.left - (**pm).bounds.left;
    long haut = (long)gfx_ecran.top + gfx_zone.top - (**pm).bounds.top;
    long n = ((long)w * prof + 7) / 8, i;
    ul32 c = 0;
    if (!base || gauche < 0 || haut < 0) return 0;
    for (y = 0; y < gfx_H; y++) {
        const unsigned char *l = base + (haut + y) * oct + gauche * prof / 8;
        if (prof == 32)
            for (x = 0; x < w; x++) {
                gfx_rangee[4 * x] = 0; gfx_rangee[4 * x + 1] = l[4 * x + 1];
                gfx_rangee[4 * x + 2] = l[4 * x + 2]; gfx_rangee[4 * x + 3] = l[4 * x + 3];
            }
        else if (prof == 16)
            for (x = 0; x < w; x++) { gfx_rangee[2 * x] = (unsigned char)(l[2 * x] & 0x7F); gfx_rangee[2 * x + 1] = l[2 * x + 1]; }
        else
            for (i = 0; i < n; i++) gfx_rangee[i] = l[i];
        c = ps_crc(gfx_rangee, n, c);
    }
    return c;
}

/* ------------------------------------------------------------------ les scènes (image 0 : toujours la même) */
static void sc_rien(long n, long image) { (void)n; (void)image; }

static void sc_points(long n, long image) {
    long k, i, mots = ((long)gfx_W * (gfx_prof / 8) + 3) / 4;
    int y;
    for (y = 0; y < gfx_H; y++) {                              /* fond noir */
        unsigned int *l = (unsigned int *)(gfx_a.base + (long)y * gfx_a.oct);
        for (i = 0; i < mots; i++) l[i] = 0;
    }
    gfx_graine = 12345u + (ul32)image * 7919u;
    for (k = 0; k < n; k++) {
        ul32 a = gfx_alea(), b = gfx_alea();
        gfx_ecrire(gfx_a.base + (long)gfx_dans(b, gfx_H) * gfx_a.oct, gfx_dans(a, gfx_W), (((a >> 4) ^ (b << 4)) & 0xFFFFFFu) | 0x303030u);
    }
}

static void gfx_couleur(ul32 a, ul32 b) {
    RGBColor c;
    c.red = (unsigned short)(a & 0xFFFFu); c.green = (unsigned short)(b & 0xFFFFu); c.blue = (unsigned short)((a ^ (b << 3)) & 0xFFFFu);
    RGBForeColor(&c);
}
static void sc_poly(long n, long image) {
    long k;
    int i, bw = gfx_W / 6, bh = gfx_H / 6;
    SetGWorld(gfx_a.g, 0);
    ForeColor(blackColor); PaintRect(&gfx_r);
    gfx_graine = 777u + (ul32)image * 104729u;
    for (k = 0; k < n; k++) {
        ul32 a = gfx_alea(), b = gfx_alea();
        int x0 = gfx_dans(a, gfx_W - bw), y0 = gfx_dans(b, gfx_H - bh);
        Polygon *p = *gfx_poly;                                /* (poignée verrouillée) */
        Rect bo;
        SetRect(&bo, 32767, 32767, -32767, -32767);
        for (i = 0; i < 3; i++) {
            ul32 e = gfx_alea();
            short px = (short)(x0 + (int)(((e & 0xFFFu) * (ul32)bw) >> 12));
            short py = (short)(y0 + (int)((((e >> 12) & 0xFFFu) * (ul32)bh) >> 12));
            p->polyPoints[i].h = px; p->polyPoints[i].v = py;
            if (px < bo.left) bo.left = px;
            if (px > bo.right) bo.right = px;
            if (py < bo.top) bo.top = py;
            if (py > bo.bottom) bo.bottom = py;
        }
        p->polyPoints[3] = p->polyPoints[0];
        p->polyBBox = bo;
        gfx_couleur(a, b);
        PaintPoly(gfx_poly);
    }
}

static void sc_textures(long n, long image) {
    long k;
    Rect s, d;
    SetGWorld(gfx_a.g, 0);
    ForeColor(blackColor); PaintRect(&gfx_r);
    BackColor(whiteColor);
    SetRect(&s, 0, 0, 64, 64);
    gfx_graine = 4242u + (ul32)image * 15485863u;
    for (k = 0; k < n; k++) {
        ul32 a = gfx_alea(), b = gfx_alea();
        int cote = (k & 1) ? 128 : 64;
        int x = gfx_dans(a, gfx_W - cote), y = gfx_dans(b, gfx_H - cote);
        SetRect(&d, (short)x, (short)y, (short)(x + cote), (short)(y + cote));
        CopyBits((BitMap *)*gfx_tex.pm, (BitMap *)*gfx_a.pm, &s, &d, srcCopy, 0);
    }
}

static void gfx_rectangles(long n) {                           /* n rectangles pleins, directement à l'écran */
    long k;
    Rect q;
    for (k = 0; k < n; k++) {
        ul32 a = gfx_alea(), b = gfx_alea();
        int w = 8 + (int)((((a >> 16) & 0xFFu) * (ul32)(gfx_W / 4)) >> 8), h = 8 + (int)((((b >> 16) & 0xFFu) * (ul32)(gfx_H / 4)) >> 8);
        int x = gfx_zone.left + gfx_dans(a, gfx_W - w), y = gfx_zone.top + gfx_dans(b, gfx_H - h);
        SetRect(&q, (short)x, (short)y, (short)(x + w), (short)(y + h));
        gfx_couleur(a, b);
        PaintRect(&q);
    }
}
static void sc_rect(long n, long image) {
    gfx_vers_ecran();
    if (image == 0) { ForeColor(blackColor); PaintRect(&gfx_zone); }
    gfx_graine = 99u + (ul32)image * 2654435u;
    gfx_rectangles(n);
}
static void sc_copie(long n, long image) {
    long k;
    Rect s, d;
    gfx_vers_ecran();
    if (image == 0) {                                          /* un décor, toujours le même */
        ForeColor(blackColor); PaintRect(&gfx_zone);
        gfx_graine = 31337u;
        gfx_rectangles(64);
    }
    ForeColor(blackColor); BackColor(whiteColor);
    gfx_graine = 555u + (ul32)image * 49979u;
    for (k = 0; k < n; k++) {
        ul32 a = gfx_alea(), b = gfx_alea(), c = gfx_alea(), e = gfx_alea();
        int x = gfx_zone.left + gfx_dans(a, gfx_W - 128), y = gfx_zone.top + gfx_dans(b, gfx_H - 128);
        int u = gfx_zone.left + gfx_dans(c, gfx_W - 128), v = gfx_zone.top + gfx_dans(e, gfx_H - 128);
        SetRect(&s, (short)x, (short)y, (short)(x + 128), (short)(y + 128));
        SetRect(&d, (short)u, (short)v, (short)(u + 128), (short)(v + 128));
        CopyBits(&((GrafPtr)gfx_fen)->portBits, &((GrafPtr)gfx_fen)->portBits, &s, &d, srcCopy, 0);
    }
}

/* ------------------------------------------------------------------ un palier, un groupe de paliers */
static double gfx_palier(const GfxEssai *e, long n, ul32 *crc, double *msDessin, double *msEcran, long *nImages) {
    long images = 0;
    double t0, t1, a, b, td = 0, te = 0;
    e->f(n, 0);                                                /* l'image 0, puis son empreinte */
    if (e->montrer) gfx_montrer(&gfx_a);
    *crc = gfx_crc_ecran();
    t0 = t1 = sec();
    while ((t1 - t0 < GFX_PAS || images < 2) && !abandon) {
        a = t1;
        e->f(n, ++images);
        b = sec(); td += b - a;
        if (e->montrer) gfx_montrer(e->montrer == 2 && (images & 1) ? &gfx_b : &gfx_a);
        t1 = sec(); te += t1 - b;
    }
    if (images < 1) images = 1;
    *msDessin = 1000.0 * td / (double)images; *msEcran = 1000.0 * te / (double)images; *nImages = images;
    return t1 > t0 ? (double)images / (t1 - t0) : 0;
}
static void gfx_groupe(const GfxEssai *e) {
    Texte t;
    char nom[56];
    double ms[3];
    long nn[3];
    int k, faits = 0;
    t_init(&t, 256);
    t_ajout(&t, "gfx.qd."); t_entier(&t, gfx_W); t_ajout(&t, "x"); t_entier(&t, gfx_H); t_ajout(&t, "."); t_ajout(&t, e->scene);
    copier(nom, t.b, 56);
    gfx_vers_ecran();
    if (!commencer(nom)) { pf_free(t.b); return; }
    for (k = 0; k < e->np && !abandon; k++) {
        ul32 crc = 0;
        double td, te, ips;
        long images;
        ips = gfx_palier(e, e->paliers[k], &crc, &td, &te, &images);
        if (ips <= 0) break;
        t.n = 0; t_ajout(&t, nom);
        if (e->np > 1) { t_ajout(&t, "."); t_entier(&t, e->paliers[k]); }
        resultat(t.b, ips, "images/s", crc, 1.0e9 / ips);
        t.n = 0;
        t_ajout(&t, "  ("); t_entier(&t, images); t_ajout(&t, " images ; par image : dessin "); t_reel(&t, td, 2);
        t_ajout(&t, " ms, ecran "); t_reel(&t, te, 2); t_ajout(&t, " ms)");
        j_ligne(t.b);
        ms[faits] = 1000.0 / ips; nn[faits] = e->paliers[k]; faits++;
        if (ips < 2.0 && k + 1 < e->np) { j_ligne("  (moins de 2 images/s : paliers suivants pas faits)"); break; }
    }
    if (faits >= 2) {                                          /* charge tenue à 60 et à 30 images/s : droite par les
                                                                  deux paliers extrêmes (temps fixe + temps par élément) */
        double pente = (ms[faits - 1] - ms[0]) / (double)(nn[faits - 1] - nn[0]), fixe = ms[0] - pente * (double)nn[0];
        static const int cibles[2] = {60, 30};
        int c;
        for (c = 0; c < 2; c++) {
            double v = pente > 1.0e-9 ? (1000.0 / cibles[c] - fixe) / pente : (double)nn[faits - 1];
            if (v < 0) v = 0;
            t.n = 0; t_ajout(&t, nom); t_ajout(&t, c ? ".a_30_images_s" : ".a_60_images_s");
            resultat(t.b, v, e->unite, 0, 0);
        }
        if (pente <= 1.0e-9) j_ligne("  (la charge ne ralentit pas : valeur = le plus grand palier, au moins)");
    }
    finir(nom);
    pf_free(t.b);
}

/* ------------------------------------------------------------------ les autres niveaux : présents ou non */
static Ptr gfx_symbole(ConstStr63Param bib, const char *nom) {
    Str255 n, err;
    Ptr adresse = 0, principal;
    SymClass classe;
    ConnectionID c = 0;
    pascal_mac(nom, n);
    if (GetSharedLibrary(bib, 'pwpc', 1 /* kReferenceCFrag */, &c, &principal, err) != noErr) return 0;
    if (FindSymbol(c, n, &adresse, &classe) != noErr) return 0;
    return adresse;
}
static void gfx_niveaux(void) {
    const char *nom = "gfx.niveaux";
    Texte t;
    long v;
    Ptr p;
    gfx_vers_ecran();
    if (!commencer(nom)) return;
    t_init(&t, 2048);
    t_ligne(&t, "--- niveaux graphiques de ce Mac OS (0.21 : QuickDraw mesure ; les autres : presents ou non)");
    p = gfx_symbole("\pDrawSprocketLib", "DSpStartup");
    t_ajout(&t, "NIVEAU DrawSprocket : "); t_ajout(&t, p ? "present" : "absent");
    if (Gestalt('dspv', &v) == noErr) { t_ajout(&t, " ; version (Gestalt 'dspv') "); t_hex8(&t, (ul32)v); }
    t_ligne(&t, "");
    p = gfx_symbole("\pQuickDraw\252 3D Accelerator", "QADrawContextNew");
    t_ajout(&t, "NIVEAU RAVE : "); t_ligne(&t, p ? "present" : "absent");
    t_ajout(&t, "NIVEAU QuickDraw 3D : ");
    if (Gestalt('qd3d', &v) == noErr && (v & 1)) {
        t_ajout(&t, "present");
        if (Gestalt('q3v ', &v) == noErr) { t_ajout(&t, " ; version (Gestalt 'q3v ') "); t_hex8(&t, (ul32)v); }
        t_ligne(&t, "");
    } else t_ligne(&t, "absent");
    p = gfx_symbole("\pOpenGLLibrary", "aglChoosePixelFormat");
    t_ajout(&t, "NIVEAU OpenGL : "); t_ajout(&t, p ? "present" : "absent");
    if (p) p = gfx_symbole("\pOpenGLLibrary", "aglGetVersion");
    if (p) {
        long majeur = 0, mineur = 0;
        ((void (*)(long *, long *))p)(&majeur, &mineur);
        t_ajout(&t, " ; AGL "); t_entier(&t, majeur); t_ajout(&t, "."); t_entier(&t, mineur);
    }
    t_ligne(&t, "");
    p = gfx_symbole("\pglide2x", "grGlideInit");
    if (!p) p = gfx_symbole("\pGlide2x", "grGlideInit");
    if (!p) p = gfx_symbole("\p3DfxGlideLib2x", "grGlideInit");
    t_ajout(&t, "NIVEAU Glide : "); t_ligne(&t, p ? "present" : "absent (aucune bibliotheque Glide 2.x trouvee)");
    j_texte(&t);
    pf_free(t.b);
    finir(nom);
}

/* ------------------------------------------------------------------ le banc graphique */
int banc_graph_lancer(WindowPtr fenetre) {
    static const GfxEssai essais[6] = {
        {"recopie", "", sc_rien, 2, {0, 0, 0}, 1},
        {"points", "points", sc_points, 1, {2000, 20000, 200000}, 3},
        {"poly", "triangles", sc_poly, 1, {100, 1000, 10000}, 3},
        {"textures", "sprites", sc_textures, 1, {50, 500, 5000}, 3},
        {"direct.rect", "rectangles", sc_rect, 0, {100, 1000, 0}, 2},
        {"direct.copie", "copies", sc_copie, 0, {100, 1000, 0}, 2}};
    int tailles[3][2], nt = 0, i, k, SW, SH, profEcran;
    CGrafPtr ancien;
    GDHandle ancienD;
    Texte t;
    graphique = 1; complet = 0; limite = 120;
    copier(journal_nom, "GaiaVoyage graph 1.txt", 40); journal_prefixe = 17;
    resultats_nom = "GaiaVoyage graph resultats.txt";
    etat_lire();
    j_ouvrir();
    etalonner();
    gfx_fen = fenetre;
    gfx_gd = GetMainDevice();
    gfx_ecran = (**gfx_gd).gdRect;
    SW = gfx_ecran.right - gfx_ecran.left; SH = gfx_ecran.bottom - gfx_ecran.top;
    profEcran = (**(**gfx_gd).gdPMap).pixelSize;
    gfx_prof = profEcran == 16 ? 16 : 32;
    if (SW > 640 && SH > 480) { tailles[nt][0] = 640; tailles[nt][1] = 480; nt++; }
    if (SW > 960 && SH > 540) { tailles[nt][0] = 960; tailles[nt][1] = 540; nt++; }
    tailles[nt][0] = SW; tailles[nt][1] = SH; nt++;
    t_init(&t, 4096);
    t_ajout(&t, "GaiaVoyage sonde " GV_VERSION " - banc graphique (choix 0) - passage "); t_entier(&t, journal_numero); t_ligne(&t, "");
    mac9_infos(&t);
    t_ajout(&t, "base de temps : "); t_reel(&t, tbHz / 1.0e6, 3); t_ligne(&t, " MHz (mftb, etalonnee sur Microseconds)");
    t_ligne(&t, "Format : TEST nom valeur unite CRC=empreinte NS=nanosecondes par image");
    t_ligne(&t, "Rien n'est bride : images/s aussi vite que possible, 1,5 s par palier. gfx.qd.<taille>.<scene>.<charge> ;");
    t_ligne(&t, "recopie : le tampon recopie a l'ecran, sans dessin (le plafond) ; points : ecrits par le programme ;");
    t_ligne(&t, "poly : triangles de QuickDraw ; textures : sprites par CopyBits ; direct : QuickDraw a l'ecran meme.");
    t_ligne(&t, "a_60_images_s, a_30_images_s : charge tenue a cette cadence (droite par les paliers extremes).");
    t_ligne(&t, "CRC : la zone de l'ecran apres une premiere image toujours la meme, lue dans la memoire video.");
    t_ajout(&t, "Tampons : "); t_entier(&t, gfx_prof); t_ajout(&t, " bits ; ecran : "); t_entier(&t, profEcran); t_ajout(&t, " bits");
    t_ligne(&t, profEcran < 16 ? " (CONSEIL : milliers ou millions de couleurs ; ici chaque recopie convertit)" : "");
    if (nsauter) { t_ajout(&t, "Sautes cette fois (plantes avant) : "); t_entier(&t, nsauter); t_ligne(&t, ""); }
    t_ligne(&t, "");
    j_texte(&t);
    pf_free(t.b);
    garde_poser();
    total = 1 + nt * 6;
    GetGWorld(&ancien, &ancienD);
    if (!pf_interrompu()) gfx_niveaux();
    gfx_vers_ecran();
    gfx_poly = OpenPoly();                                     /* un triangle (4 points), réécrit à chaque fois */
    MoveTo(0, 0); LineTo(10, 0); LineTo(10, 10); LineTo(0, 0);
    ClosePoly();
    if (gfx_poly) HLock((Handle)gfx_poly);
    gfx_W = 64; gfx_H = 64;
    if (gfx_tampon(&gfx_tex, 64, 64)) gfx_motif(&gfx_tex, 64, 64, 0);
    j_ligne("--- niveau QuickDraw");
    for (k = 0; k < nt && !pf_interrompu(); k++) {
        gfx_W = tailles[k][0]; gfx_H = tailles[k][1];
        SetRect(&gfx_r, 0, 0, (short)gfx_W, (short)gfx_H);
        gfx_zone = gfx_r;
        OffsetRect(&gfx_zone, (short)((SW - gfx_W) / 2), (short)((SH - gfx_H) / 2));
        gfx_vers_ecran();
        { Rect tout; SetRect(&tout, 0, 0, (short)SW, (short)SH); ForeColor(blackColor); PaintRect(&tout); }
        if (!gfx_tampon(&gfx_a, gfx_W, gfx_H) || !gfx_tampon(&gfx_b, gfx_W, gfx_H)) {
            rate("gfx.qd (une taille)", "NewGWorld refuse : pas assez de memoire pour deux tampons de cette taille");
            gfx_liberer(&gfx_a); gfx_liberer(&gfx_b);
            continue;
        }
        gfx_motif(&gfx_a, gfx_W, gfx_H, 0); gfx_motif(&gfx_b, gfx_W, gfx_H, 128);
        for (i = 0; i < 6 && !pf_interrompu(); i++) {
            if (essais[i].f == sc_poly && (!gfx_poly || (**gfx_poly).polySize != 26)) { rate("gfx.qd.poly", "polygone inattendu"); continue; }
            if (essais[i].f == sc_textures && !gfx_tex.g) { rate("gfx.qd.textures", "pas de texture (memoire)"); continue; }
            gfx_groupe(&essais[i]);
        }
        gfx_liberer(&gfx_a); gfx_liberer(&gfx_b);
    }
    gfx_vers_ecran();
    { Rect tout; SetRect(&tout, 0, 0, (short)SW, (short)SH); ForeColor(blackColor); PaintRect(&tout); }
    gfx_liberer(&gfx_tex);
    if (gfx_poly) { HUnlock((Handle)gfx_poly); KillPoly(gfx_poly); gfx_poly = 0; }
    SetGWorld(ancien, ancienD);
    j_ligne("(DrawSprocket, RAVE, QuickDraw 3D, OpenGL, Glide : mesures dans les versions suivantes)");
    garde_oter();
    resume();
    etat_ecrire("", 1);
    if (jref) { FSClose(jref); FlushVol(0, volApp); jref = 0; }
    return 0;
}
