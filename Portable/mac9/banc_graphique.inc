/* GaiaVoyage — sonde pour Mac OS 9 : banc graphique (0.21, 0.22 ; demande d'Alex du 16 déc. 2026 ; ORCHESTRE 002).
   Inclus par banc_sss.c : mêmes journal, fichier d'état, chien de garde et résumé que le banc.

   But : combien d'images par seconde, et combien de points, de triangles et de sprites par image, à chaque niveau
   graphique de Mac OS 9. Niveaux mesurés : QuickDraw (0.21), DrawSprocket et OpenGL (0.22 : premiers programmes
   d'essai des étapes D2 et D4 d'ORCHESTRE 002 ; la référence est le Power Mac G4 d'Alex démarré en Mac OS 9).
   RAVE : moteurs énumérés ; QuickDraw 3D et Glide : seulement cherchés.

   Mesure : rien n'est bridé (plus de 60 images/s possibles). Tailles : 640 x 480, 960 x 540, tout l'écran.
   Scènes, chacune à plusieurs charges :
     recopie       le tampon (GWorld) recopié à l'écran par CopyBits, sans dessin : le plafond de l'affichage ;
                   deux tampons alternés, pour que toute l'image change à chaque fois
     echange       DrawSprocket, OpenGL : l'échange des tampons seul (et « echange.vbl » : calé sur l'écran)
     points        QuickDraw, DrawSprocket : le programme écrit lui-même ses points ; OpenGL : GL_POINTS
     poly          triangles (PaintPoly ; OpenGL : GL_TRIANGLES, tableaux de sommets)
     textures      sprites de 64 x 64, un sur deux agrandi à 128 x 128 (CopyBits ; OpenGL : GL_QUADS texturés)
     direct.rect   PaintRect directement à l'écran (là où agissent les crochets de ShapeShiftShaver)
     direct.copie  CopyBits de l'écran vers l'écran, blocs de 128 x 128
   Tous les niveaux dessinent les mêmes points, triangles et sprites (mêmes tirages) ; à partir de l'image 1,
   OpenGL fait tourner la scène (les tableaux sont renvoyés à chaque image).
   Empreinte de chaque palier : CRC d'une première image toujours la même. QuickDraw : la zone de l'écran, lue
   dans la mémoire vidéo ; DrawSprocket : le tampon arrière ; OpenGL : glReadPixels du tampon arrière. Égale avec
   et sans accélération si le dessin est exact (OpenGL : entre deux moteurs de rendu, seulement s'ils suivent
   les mêmes règles de tracé). Le résumé compare au passage précédent (« GaiaVoyage graph resultats.txt »).

   Tout ce qui est appelé dans DrawSprocketLib et OpenGLLibrary est cherché à l'exécution (pas d'en-têtes ni de
   bibliothèques d'import pour eux dans Retro68) ; chaque ouverture est un essai à part : si elle plante, elle
   est sautée la fois suivante. */

#define GFX_PAS 1.5                           /* secondes par palier */
typedef struct { GWorldPtr g; PixMapHandle pm; unsigned char *base; long oct; } Tampon;
typedef void (*GfxScene)(long n, long image);
typedef struct { const char *scene, *unite; GfxScene f; int montrer; long paliers[3]; int np; } GfxEssai;
typedef struct {                              /* un niveau graphique mesuré */
    const char *nom;                          /* qd, dsp, gl */
    void (*debut)(void);                      /* avant le dessin d'une image */
    void (*montrer)(const GfxEssai *e, long image);     /* l'image à l'écran */
    ul32 (*image0)(const GfxEssai *e);        /* l'image 0 à l'écran, et son empreinte */
} GfxNiveau;
static const GfxNiveau *gfx_n;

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
/* CRC de gfx_W x gfx_H pixels à partir de (gauche, haut) ; l'octet ou le bit inutilisé des pixels est écarté */
static ul32 gfx_crc_pixels(const unsigned char *base, long oct, int prof, long gauche, long haut) {
    int x, y, w = gfx_W > 4096 ? 4096 : gfx_W;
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
/* la zone de l'écran, lue dans la mémoire vidéo (pas par QuickDraw : la lecture ne peut pas être accélérée
   elle-même). 0.22 : un GetCPixel d'abord, pour qu'une carte qui dessine en différé ait fini (vrai Mac) */
static ul32 gfx_crc_ecran(void) {
    PixMapHandle pm = (**gfx_gd).gdPMap;
    RGBColor c;
    gfx_vers_ecran();
    GetCPixel(gfx_zone.left, gfx_zone.top, &c);
    return gfx_crc_pixels((const unsigned char *)(**pm).baseAddr, (long)((**pm).rowBytes & 0x3FFF), (**pm).pixelSize,
                          (long)gfx_ecran.left + gfx_zone.left - (**pm).bounds.left,
                          (long)gfx_ecran.top + gfx_zone.top - (**pm).bounds.top);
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
    SetGWorld(gfx_a.g, gfx_gd);                                /* (l'appareil ne sert que si le tampon n'est pas un GWorld : celui de DrawSprocket) */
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
    SetGWorld(gfx_a.g, gfx_gd);                                /* (l'appareil ne sert que si le tampon n'est pas un GWorld : celui de DrawSprocket) */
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

/* ------------------------------------------------------------------ niveau QuickDraw : ses crochets */
static void qd_debut(void) { }
static void qd_montrer(const GfxEssai *e, long image) {
    if (e->montrer) gfx_montrer(e->montrer == 2 && (image & 1) ? &gfx_b : &gfx_a);
}
static ul32 qd_image0(const GfxEssai *e) { qd_montrer(e, 0); return gfx_crc_ecran(); }
static const GfxNiveau niveau_qd = {"qd", qd_debut, qd_montrer, qd_image0};

/* ------------------------------------------------------------------ un palier, un groupe de paliers */
static double gfx_palier(const GfxEssai *e, long n, ul32 *crc, double *msDessin, double *msEcran, long *nImages) {
    long images = 0;
    double t0, t1, a, b, td = 0, te = 0;
    gfx_n->debut();
    e->f(n, 0);                                                /* l'image 0, à l'écran, et son empreinte */
    *crc = gfx_n->image0(e);
    t0 = t1 = sec();
    while ((t1 - t0 < GFX_PAS || images < 2) && !abandon) {
        a = t1;
        gfx_n->debut();
        e->f(n, ++images);
        b = sec(); td += b - a;
        gfx_n->montrer(e, images);
        t1 = sec(); te += t1 - b;
    }
    if (images < 1) images = 1;
    *msDessin = 1000.0 * td / (double)images; *msEcran = 1000.0 * te / (double)images; *nImages = images;
    return t1 > t0 ? (double)images / (t1 - t0) : 0;
}
static void gfx_nom_taille(char *nom, const char *niveau, const char *quoi);
static void gfx_calcul(void) {                                 /* r38 : le processeur seul, ni mémoire ni dessin. Sur le Pi 5 (SSS r84), les mêmes dessins
                                                                  allaient 3 fois moins vite pendant un contexte DrawSprocket : lui, ou sa mémoire ? */
    char nom[48];
    ul32 e = 0, crc = 0;
    long n = 0, k;
    double t0, t;
    gfx_nom_taille(nom, gfx_n->nom, "calcul");
    if (!commencer(nom)) return;
    gfx_graine = 1;
    t0 = sec();
    do {
        for (k = 0; k < 100000; k++) e ^= gfx_alea();
        if (n++ == 0) crc = e;
    } while ((t = sec() - t0) < 0.5);
    gfx_graine ^= e;                                           /* (le calcul sert : le compilateur le garde) */
    resultat(nom, (double)n * 0.1 / t, "M tirages/s", crc, t * 1.0e4 / (double)n);
    finir(nom);
}
static void gfx_groupe(const GfxEssai *e) {
    Texte t;
    char nom[56];
    double ms[3];
    long nn[3];
    int k, faits = 0;
    t_init(&t, 256);
    t_ajout(&t, "gfx."); t_ajout(&t, gfx_n->nom); t_ajout(&t, "."); t_entier(&t, gfx_W); t_ajout(&t, "x"); t_entier(&t, gfx_H); t_ajout(&t, "."); t_ajout(&t, e->scene);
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
static void gfx_ascii(Texte *t, const unsigned char *s, long max) {       /* un texte venu d'une bibliothèque */
    long i;
    char c[2];
    c[1] = 0;
    if (!s) { t_ajout(t, "(rien)"); return; }
    for (i = 0; i < max && s[i]; i++) { c[0] = (s[i] >= 32 && s[i] < 127) ? (char)s[i] : '?'; t_ajout(t, c); }
}

static OSErr gfx_faute = 0;               /* r31 : pourquoi le dernier manque : -2804, pas de bibliothèque ; -2802, pas de symbole */
static Ptr gfx_symbole(ConstStr63Param bib, const char *nom) {
    Str255 n, err;
    Ptr adresse = 0, principal;
    SymClass classe;
    ConnectionID c = 0;
    pascal_mac(nom, n);
    gfx_faute = GetSharedLibrary(bib, 'pwpc', 1 /* kReferenceCFrag */, &c, &principal, err);
    if (gfx_faute == noErr) gfx_faute = FindSymbol(c, n, &adresse, &classe);
    return gfx_faute == noErr ? adresse : 0;
}
static void gfx_niveaux(void) {
    const char *nom = "gfx.niveaux";
    Texte t;
    long v;
    Ptr p;
    gfx_vers_ecran();
    if (!commencer(nom)) return;
    t_init(&t, 2048);
    t_ligne(&t, "--- niveaux graphiques de ce Mac OS (QuickDraw, DrawSprocket, OpenGL : mesures plus bas ; RAVE : ses moteurs)");
    p = gfx_symbole("\pDrawSprocketLib", "DSpStartup");
    t_ajout(&t, "NIVEAU DrawSprocket : "); t_ajout(&t, p ? "present" : "absent");
    if (Gestalt('dspv', &v) == noErr) { t_ajout(&t, " ; version (Gestalt 'dspv') "); t_hex8(&t, (ul32)v); }
    t_ligne(&t, "");
    p = gfx_symbole("\pQuickDraw\252 3D Accelerator", "QADrawContextNew");
    t_ajout(&t, "NIVEAU RAVE : "); t_ligne(&t, p ? "present" : "absent");
    if (p && !a_sauter("gfx.rave.moteurs")) {                  /* 0.22 : les moteurs qui savent dessiner sur cet écran */
        void *(*premier)(const void *) = (void *(*)(const void *))gfx_symbole("\pQuickDraw\252 3D Accelerator", "QADeviceGetFirstEngine");
        void *(*suivant)(const void *, const void *) = (void *(*)(const void *, const void *))gfx_symbole("\pQuickDraw\252 3D Accelerator", "QADeviceGetNextEngine");
        long (*gestalt)(const void *, long, void *) = (long (*)(const void *, long, void *))gfx_symbole("\pQuickDraw\252 3D Accelerator", "QAEngineGestalt");
        struct { long type; GDHandle gd; long reste[4]; } cible;       /* TQADevice : 1 = kQADeviceGDevice */
        cible.type = 1; cible.gd = gfx_gd; cible.reste[0] = cible.reste[1] = cible.reste[2] = cible.reste[3] = 0;
        if (premier && suivant && gestalt) {
            void *m;
            int k = 0;
            j_texte(&t);
            j_ligne("en cours : gfx.rave.moteurs");
            etat_ecrire("gfx.rave.moteurs", 0);
            m = premier(&cible);
            while (m && k < 8) {
                static unsigned char nomMoteur[260];
                long vendeur = -1, moteur = -1, revision = -1, longueur = 0, options = 0, rapides = 0, textures = 0;
                nomMoteur[0] = 0;
                gestalt(m, 2, &vendeur); gestalt(m, 3, &moteur); gestalt(m, 4, &revision);
                gestalt(m, 0, &options); gestalt(m, 1, &rapides);
                if (gestalt(m, 5, &longueur) == 0 && longueur > 0 && longueur < 250) gestalt(m, 6, nomMoteur);
                nomMoteur[259] = 0;
                if (!mac9_est_raveogl((const char *)nomMoteur)) gestalt(m, 7, &textures);      /* r30 : sur ce moteur, cet appel ferme l'application */
                t_ajout(&t, "MOTEUR RAVE "); t_entier(&t, ++k); t_ajout(&t, " : "); gfx_ascii(&t, nomMoteur, 250);
                t_ajout(&t, " ; vendeur "); t_entier(&t, vendeur); t_ajout(&t, ", moteur "); t_entier(&t, moteur);
                t_ajout(&t, ", revision "); t_entier(&t, revision); t_ajout(&t, " ; options "); t_hex8(&t, (ul32)options);
                t_ajout(&t, ", rapides "); t_hex8(&t, (ul32)rapides); t_ajout(&t, " ; memoire de textures ");
                t_entier(&t, textures / 1024); t_ligne(&t, " ko");
                m = suivant(&cible, m);
            }
            if (!k) t_ligne(&t, "MOTEUR RAVE : aucun pour cet ecran");
            j_texte(&t);
            j_ligne("fini : gfx.rave.moteurs");
            etat_ecrire(nom, 0);
        }
    } else if (p) t_ligne(&t, "MOTEUR RAVE : pas enumeres (plantage au passage precedent)");
    t_ajout(&t, "NIVEAU QuickDraw 3D : ");
    if (Gestalt('qd3d', &v) == noErr && (v & 1)) {
        t_ajout(&t, "present");
        if (Gestalt('q3v ', &v) == noErr) { t_ajout(&t, " ; version (Gestalt 'q3v ') "); t_hex8(&t, (ul32)v); }
        t_ligne(&t, "");
    } else t_ligne(&t, "absent");
    p = gfx_symbole("\pOpenGLLibrary", "aglChoosePixelFormat");
    t_ajout(&t, "NIVEAU OpenGL : "); t_ajout(&t, p ? "present" : "absent");
    if (!p) { t_ajout(&t, " (OpenGLLibrary : erreur "); t_entier(&t, gfx_faute); t_ajout(&t, ")"); }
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

/* ------------------------------------------------------------------ outils des niveaux DrawSprocket et OpenGL */
static void gfx_echec(const char *nom, const char *quoi, long code) {     /* au journal tout de suite, et au résumé */
    Texte t;
    t_init(&t, 200);
    t_ajout(&t, quoi); t_ajout(&t, " : erreur "); t_entier(&t, code);
    rate(nom, t.b);
    t.n = 0; t_ajout(&t, "  ECHEC "); t_ajout(&t, nom); t_ajout(&t, " : "); t_ajout(&t, quoi); t_ajout(&t, " : erreur "); t_entier(&t, code);
    j_ligne(t.b);
    pf_free(t.b);
}
static void gfx_nom_taille(char *nom, const char *niveau, const char *suite) {   /* gfx.<niveau>.<W>x<H>.<suite> */
    Texte t;
    t_init(&t, 64);
    t_ajout(&t, "gfx."); t_ajout(&t, niveau); t_ajout(&t, "."); t_entier(&t, gfx_W); t_ajout(&t, "x"); t_entier(&t, gfx_H);
    t_ajout(&t, "."); t_ajout(&t, suite);
    copier(nom, t.b, 48);
    pf_free(t.b);
}
/* ------------------------------------------------------------------ niveau DrawSprocket (0.22 ; ORCHESTRE 002, D2)
   Le programme demande un contexte (taille, profondeur), l'active (l'écran change de mode s'il le faut), dessine
   dans le tampon arrière avec les mêmes scènes que le niveau QuickDraw, et échange. */
typedef struct {                              /* DSpContextAttributes (DrawSprocket 1.7), alignement PowerPC */
    long frequence;                           /* (Fixed) */
    unsigned long largeur, hauteur, reserve1, reserve2, couleurs;
    void *table;
    unsigned long options, masqueTampon, masqueEcran, profTampon, profEcran, pages;
    char rempl[3];
    unsigned char confirmer;
    unsigned long reserve3[4];
    unsigned long marge[14];                  /* (si la structure était plus longue qu'attendu : des zéros) */
} DSpAttr;
#if defined(__ppc__) || defined(__powerpc__) || defined(__POWERPC__)    /* la disposition de l'en-tête d'Apple */
typedef char dsp_verif[(sizeof(DSpAttr) == 128 && __builtin_offsetof(DSpAttr, couleurs) == 20
                        && __builtin_offsetof(DSpAttr, options) == 28 && __builtin_offsetof(DSpAttr, pages) == 48
                        && __builtin_offsetof(DSpAttr, confirmer) == 55 && __builtin_offsetof(DSpAttr, reserve3) == 56) ? 1 : -1];
#endif
#define DSP_N 9
static union {
    struct {
        long (*Startup)(void);
        long (*Shutdown)(void);
        long (*FindBestContext)(DSpAttr *a, void **c);
        long (*Reserve)(void *c, DSpAttr *a);
        long (*Release)(void *c);
        long (*SetState)(void *c, unsigned long etat);                  /* 0 : actif ; 2 : inactif */
        long (*GetBackBuffer)(void *c, unsigned long sorte, CGrafPtr *p);
        long (*SwapBuffers)(void *c, void *occupe, void *ref);
        long (*GetMonitorFrequency)(void *c, long *f);
    } f;
    Ptr p[DSP_N];
} dsp;
static const char *const dsp_noms[DSP_N] = {"DSpStartup", "DSpShutdown", "DSpFindBestContext", "DSpContext_Reserve",
    "DSpContext_Release", "DSpContext_SetState", "DSpContext_GetBackBuffer", "DSpContext_SwapBuffers",
    "DSpContext_GetMonitorFrequency"};
static void *dsp_c;

static void dsp_debut(void) {                                  /* le tampon arrière de cette image, dans gfx_a */
    CGrafPtr p = 0;
    PixMapHandle pm;
    unsigned char *base;
    if (dsp.f.GetBackBuffer(dsp_c, 0, &p) != 0 || !p) { abandon = 1; return; }     /* (gfx_a reste le précédent) */
    pm = GetGWorldPixMap((GWorldPtr)p);
    base = pm ? (unsigned char *)GetPixBaseAddr(pm) : 0;
    if (!base) { abandon = 1; return; }
    gfx_a.g = (GWorldPtr)p; gfx_a.pm = pm; gfx_a.base = base; gfx_a.oct = (long)((**pm).rowBytes & 0x3FFF);
}
static void dsp_montrer(const GfxEssai *e, long image) { (void)e; (void)image; dsp.f.SwapBuffers(dsp_c, 0, 0); }
static ul32 dsp_image0(const GfxEssai *e) {
    ul32 c = gfx_crc_pixels(gfx_a.base, gfx_a.oct, gfx_prof, 0, 0);
    dsp_montrer(e, 0);
    return c;
}
static const GfxNiveau niveau_dsp = {"dsp", dsp_debut, dsp_montrer, dsp_image0};

static void dsp_fermer(void) {
    if (!dsp_c) return;
    dsp.f.SetState(dsp_c, 2);
    dsp.f.Release(dsp_c);
    dsp_c = 0;
    gfx_a.g = 0; gfx_a.base = 0;                               /* (le tampon était celui de DrawSprocket) */
    gfx_vers_ecran();
}
static int dsp_ouvrir(const char *nom, int synchro) {
    DSpAttr a;
    unsigned char *z = (unsigned char *)&a;
    long e, f = 0, i;
    Texte t;
    Rect b;
    for (i = 0; i < (long)sizeof a; i++) z[i] = 0;
    a.largeur = (unsigned long)gfx_W; a.hauteur = (unsigned long)gfx_H;
    a.couleurs = 2;                                            /* kDSpColorNeeds_Require */
    a.masqueTampon = a.masqueEcran = (unsigned long)gfx_prof;  /* masque de 16 bits = 16, de 32 bits = 32 */
    a.profTampon = a.profEcran = (unsigned long)gfx_prof;
    a.pages = 1;                                               /* un tampon arrière en mémoire, recopié à l'échange */
    a.options = 0;                                             /* r37 : une option à la recherche fait répondre -30446 partout (lu par SSS dans DrawSprocket) */
    dsp_c = 0;
    e = dsp.f.FindBestContext(&a, &dsp_c);
    if (e || !dsp_c) { dsp_c = 0; gfx_echec(nom, e == -30446 ? "DSpFindBestContext, aucun mode d'ecran ne convient" : "DSpFindBestContext", e); return 0; }
    a.options = synchro ? 0 : 4;                               /* 4 : kDSpContextOption_DontSyncVBL, à la réservation ; refusée : calé sur l'écran */
    e = dsp.f.Reserve(dsp_c, &a);
    if (e && a.options) { a.options = 0; synchro = 1; e = dsp.f.Reserve(dsp_c, &a); }
    if (e) { dsp_c = 0; gfx_echec(nom, "DSpContext_Reserve", e); return 0; }
    e = dsp.f.SetState(dsp_c, 0);
    if (e == -30448) e = 0;                                    /* kDSpConfirmSwitchWarning : actif, mais cette taille n'est pas marquée sûre */
    if (e) { dsp.f.SetState(dsp_c, 2); dsp.f.Release(dsp_c); dsp_c = 0; gfx_echec(nom, "DSpContext_SetState (actif)", e); return 0; }
    gfx_a.g = 0; gfx_a.base = 0;
    abandon = 0;
    dsp_debut();
    if (!gfx_a.base) { dsp_fermer(); gfx_echec(nom, "DSpContext_GetBackBuffer", -1); return 0; }
    b = (**gfx_a.pm).bounds;
    if ((**gfx_a.pm).pixelSize != gfx_prof || b.right - b.left < gfx_W || b.bottom - b.top < gfx_H) {
        long prof = (**gfx_a.pm).pixelSize;
        dsp_fermer();
        gfx_echec(nom, "tampon arriere inattendu (profondeur ou taille)", prof);
        return 0;
    }
    dsp.f.GetMonitorFrequency(dsp_c, &f);
    t_init(&t, 200);
    t_ajout(&t, "  contexte "); t_entier(&t, gfx_W); t_ajout(&t, " x "); t_entier(&t, gfx_H); t_ajout(&t, ", ");
    t_entier(&t, gfx_prof); t_ajout(&t, " bits ; tampon arriere : "); t_entier(&t, b.right - b.left); t_ajout(&t, " x ");
    t_entier(&t, b.bottom - b.top); t_ajout(&t, ", "); t_entier(&t, gfx_a.oct); t_ajout(&t, " octets par rangee ; ecran : ");
    t_reel(&t, (double)f / 65536.0, 2); t_ajout(&t, " Hz ; echange ");
    t_ajout(&t, synchro ? "cale sur l'ecran" : "sans attendre l'ecran");
    j_ligne(t.b);
    pf_free(t.b);
    gfx_motif(&gfx_a, gfx_W, gfx_H, 0);                        /* une première image, toujours la même */
    dsp.f.SwapBuffers(dsp_c, 0, 0);
    return 1;
}
static void gfx_dsp(int SW, int SH) {
    static const GfxEssai essais[4] = {
        {"echange", "", sc_rien, 1, {0, 0, 0}, 1},
        {"points", "points", sc_points, 1, {2000, 20000, 200000}, 3},
        {"poly", "triangles", sc_poly, 1, {100, 1000, 10000}, 3},
        {"textures", "sprites", sc_textures, 1, {50, 500, 5000}, 3}};
    static const GfxEssai vbl = {"echange.vbl", "", sc_rien, 1, {0, 0, 0}, 1};
    const char *dem = "gfx.dsp.demarrage";
    int tailles[2][2], nt = 0, i, k, manque = -1;
    char nom[48];
    long e;
    j_ligne("--- niveau DrawSprocket (le tampon arriere est dessine comme au niveau QuickDraw, puis echange)");
    if (!commencer(dem)) return;
    for (i = 0; i < DSP_N; i++) {
        dsp.p[i] = gfx_symbole("\pDrawSprocketLib", dsp_noms[i]);
        if (!dsp.p[i] && manque < 0) manque = i;
    }
    if (manque >= 0) {
        Texte t;
        t_init(&t, 160);
        t_ajout(&t, "DrawSprocketLib absente ou incomplete (introuvable : "); t_ajout(&t, dsp_noms[manque]); t_ajout(&t, ")");
        rate(dem, t.b);
        pf_free(t.b);
        finir(dem);
        return;
    }
    e = dsp.f.Startup();
    finir(dem);
    if (e) { gfx_echec(dem, "DSpStartup", e); return; }
    if (SW > 640 && SH > 480) { tailles[nt][0] = 640; tailles[nt][1] = 480; nt++; }
    tailles[nt][0] = SW; tailles[nt][1] = SH; nt++;
    gfx_n = &niveau_dsp;
    for (k = 0; k < nt && !pf_interrompu(); k++) {
        int ok;
        gfx_W = tailles[k][0]; gfx_H = tailles[k][1];
        SetRect(&gfx_r, 0, 0, (short)gfx_W, (short)gfx_H);
        gfx_nom_taille(nom, "dsp", "ouverture");
        if (!commencer(nom)) continue;
        ok = dsp_ouvrir(nom, 0);
        finir(nom);
        if (!ok) continue;
        silence = 1;                                           /* (pas de ligne d'état QuickDraw sur cet écran) */
        for (i = 0; i < (k == 0 ? 4 : 1) && !pf_interrompu(); i++) {   /* r37 : 640 x 480, la taille des jeux, en entier ; l'écran entier : l'échange seul */
            if (essais[i].f == sc_poly && (!gfx_poly || (**gfx_poly).polySize != 26)) continue;
            if (essais[i].f == sc_textures && !gfx_tex.g) continue;
            gfx_groupe(&essais[i]);
        }
        if (k == 0 && !pf_interrompu()) gfx_calcul();
        dsp_fermer();
        silence = 0;
        if (pf_interrompu()) break;
        gfx_nom_taille(nom, "dsp", "ouverture.vbl");           /* le même contexte, échange calé sur l'écran */
        if (!commencer(nom)) continue;
        ok = dsp_ouvrir(nom, 1);
        finir(nom);
        if (!ok) continue;
        silence = 1;
        gfx_groupe(&vbl);
        dsp_fermer();
        silence = 0;
    }
    dsp.f.Shutdown();
    gfx_vers_ecran();
}

/* ------------------------------------------------------------------ niveau OpenGL (0.22 ; ORCHESTRE 002, D4)
   Appels d'OpenGL 1.1 seulement (tableaux de sommets), par AGL, dans une fenêtre de la taille essayée. */
#define GL_N 35
static union {
    struct {
        void *(*aChoosePixelFormat)(const void *ecrans, long n, const long *attributs);
        void (*aDestroyPixelFormat)(void *format);
        void *(*aCreateContext)(void *format, void *partage);
        unsigned char (*aDestroyContext)(void *c);
        unsigned char (*aSetCurrentContext)(void *c);
        unsigned char (*aSetDrawable)(void *c, CGrafPtr port);
        void (*aSwapBuffers)(void *c);
        unsigned char (*aSetInteger)(void *c, unsigned long nom, const long *valeur);
        void (*Viewport)(long x, long y, long w, long h);
        void (*MatrixMode)(unsigned long mode);
        void (*LoadIdentity)(void);
        void (*Ortho)(double g, double d, double b, double h, double pres, double loin);
        void (*Translatef)(float x, float y, float z);
        void (*Rotatef)(float angle, float x, float y, float z);
        void (*ClearColor)(float r, float v, float b, float a);
        void (*Clear)(unsigned long masque);
        void (*Enable)(unsigned long quoi);
        void (*Disable)(unsigned long quoi);
        void (*EnableClientState)(unsigned long tableau);
        void (*DisableClientState)(unsigned long tableau);
        void (*VertexPointer)(long taille, unsigned long type, long pas, const void *p);
        void (*ColorPointer)(long taille, unsigned long type, long pas, const void *p);
        void (*TexCoordPointer)(long taille, unsigned long type, long pas, const void *p);
        void (*DrawArrays)(unsigned long mode, long premier, long nombre);
        void (*TexImage2D)(unsigned long cible, long niveau, long interne, long w, long h, long bord,
                           unsigned long format, unsigned long type, const void *pixels);
        void (*TexParameteri)(unsigned long cible, unsigned long nom, long valeur);
        void (*TexEnvi)(unsigned long cible, unsigned long nom, long valeur);
        void (*PixelStorei)(unsigned long nom, long valeur);
        void (*ReadPixels)(long x, long y, long w, long h, unsigned long format, unsigned long type, void *pixels);
        void (*Finish)(void);
        const unsigned char *(*GetString)(unsigned long nom);
        unsigned long (*GetError)(void);
        void (*ShadeModel)(unsigned long mode);
        void (*Color3f)(float r, float v, float b);
        void (*GetIntegerv)(unsigned long nom, long *valeur);
    } f;
    Ptr p[GL_N];
} gl;
static const char *const gl_noms[GL_N] = {"aglChoosePixelFormat", "aglDestroyPixelFormat", "aglCreateContext",
    "aglDestroyContext", "aglSetCurrentContext", "aglSetDrawable", "aglSwapBuffers", "aglSetInteger",
    "glViewport", "glMatrixMode", "glLoadIdentity", "glOrtho", "glTranslatef", "glRotatef", "glClearColor", "glClear",
    "glEnable", "glDisable", "glEnableClientState", "glDisableClientState", "glVertexPointer", "glColorPointer",
    "glTexCoordPointer", "glDrawArrays", "glTexImage2D", "glTexParameteri", "glTexEnvi", "glPixelStorei",
    "glReadPixels", "glFinish", "glGetString", "glGetError", "glShadeModel", "glColor3f", "glGetIntegerv"};
#define GL_SOMMETS 300000L                    /* 100 000 triangles */
#define GL_QUADS_MAX 5000L
static WindowPtr gl_fen;
static void *gl_ctx;
static float *gl_xy, *gl_uv;                  /* sommets (x, y) ; coordonnées de texture */
static unsigned char *gl_coul;                /* couleurs (r, v, b, a) */
static long gl_erreurs;
static unsigned long gl_derniere;

static void gl_image(long image) {                             /* fond noir ; la scène tourne à partir de l'image 1 */
    gl.f.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    gl.f.Clear(0x4000);                                        /* GL_COLOR_BUFFER_BIT */
    gl.f.LoadIdentity();
    if (image > 0) {
        gl.f.Translatef(0.5f * (float)gfx_W, 0.5f * (float)gfx_H, 0.0f);
        gl.f.Rotatef(0.5f * (float)(image % 720), 0.0f, 0.0f, 1.0f);
        gl.f.Translatef(-0.5f * (float)gfx_W, -0.5f * (float)gfx_H, 0.0f);
    }
}
static void gl_tracer(unsigned long mode, long n) {            /* par paquets de 3 000 sommets (multiple de 3 et de 4) */
    long i;
    for (i = 0; i < n; i += 3000) gl.f.DrawArrays(mode, i, n - i < 3000 ? n - i : 3000);
}
static void sg_rien(long n, long image) {                      /* toute l'image change à chaque fois */
    (void)n;
    if (image & 1) gl.f.ClearColor(0.25f, 0.10f, 0.05f, 1.0f); else gl.f.ClearColor(0.05f, 0.10f, 0.30f, 1.0f);
    gl.f.Clear(0x4000);
}
static void sg_points(long n, long image) {                    /* les mêmes points que sc_points */
    long k;
    if (image == 0) {
        gfx_graine = 12345u;
        for (k = 0; k < n; k++) {
            ul32 a = gfx_alea(), b = gfx_alea(), c = (((a >> 4) ^ (b << 4)) & 0xFFFFFFu) | 0x303030u;
            gl_xy[2 * k] = (float)gfx_dans(a, gfx_W) + 0.5f; gl_xy[2 * k + 1] = (float)gfx_dans(b, gfx_H) + 0.5f;
            gl_coul[4 * k] = (unsigned char)(c >> 16); gl_coul[4 * k + 1] = (unsigned char)(c >> 8);
            gl_coul[4 * k + 2] = (unsigned char)c; gl_coul[4 * k + 3] = 255;
        }
    }
    gl_image(image);
    gl.f.Disable(0x0DE1);                                      /* GL_TEXTURE_2D */
    gl.f.EnableClientState(0x8076); gl.f.DisableClientState(0x8078);      /* couleurs oui, textures non */
    gl.f.VertexPointer(2, 0x1406, 0, gl_xy); gl.f.ColorPointer(4, 0x1401, 0, gl_coul);
    gl_tracer(0x0000, n);                                      /* GL_POINTS */
}
static void sg_poly(long n, long image) {                      /* les mêmes triangles que sc_poly, couleur unie */
    long k;
    int i, bw = gfx_W / 6, bh = gfx_H / 6;
    if (image == 0) {
        gfx_graine = 777u;
        for (k = 0; k < n; k++) {
            ul32 a = gfx_alea(), b = gfx_alea();
            int x0 = gfx_dans(a, gfx_W - bw), y0 = gfx_dans(b, gfx_H - bh);
            for (i = 0; i < 3; i++) {
                ul32 e = gfx_alea();
                long s = 3 * k + i;
                gl_xy[2 * s] = (float)(x0 + (int)(((e & 0xFFFu) * (ul32)bw) >> 12));
                gl_xy[2 * s + 1] = (float)(y0 + (int)((((e >> 12) & 0xFFFu) * (ul32)bh) >> 12));
                gl_coul[4 * s] = (unsigned char)(a >> 8); gl_coul[4 * s + 1] = (unsigned char)(b >> 8);
                gl_coul[4 * s + 2] = (unsigned char)((a ^ (b << 3)) >> 8); gl_coul[4 * s + 3] = 255;
            }
        }
    }
    gl_image(image);
    gl.f.Disable(0x0DE1);
    gl.f.EnableClientState(0x8076); gl.f.DisableClientState(0x8078);
    gl.f.VertexPointer(2, 0x1406, 0, gl_xy); gl.f.ColorPointer(4, 0x1401, 0, gl_coul);
    gl_tracer(0x0004, 3 * n);                                  /* GL_TRIANGLES */
}
static void sg_textures(long n, long image) {                  /* les mêmes sprites que sc_textures */
    static const float coin[4][2] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
    long k;
    int i;
    if (n > GL_QUADS_MAX) n = GL_QUADS_MAX;
    if (image == 0) {
        gfx_graine = 4242u;
        for (k = 0; k < n; k++) {
            ul32 a = gfx_alea(), b = gfx_alea();
            int cote = (k & 1) ? 128 : 64;
            int x = gfx_dans(a, gfx_W - cote), y = gfx_dans(b, gfx_H - cote);
            for (i = 0; i < 4; i++) {
                long s = 4 * k + i;
                gl_xy[2 * s] = (float)x + coin[i][0] * (float)cote; gl_xy[2 * s + 1] = (float)y + coin[i][1] * (float)cote;
                gl_uv[2 * s] = coin[i][0]; gl_uv[2 * s + 1] = coin[i][1];
            }
        }
    }
    gl_image(image);
    gl.f.Enable(0x0DE1);
    gl.f.DisableClientState(0x8076); gl.f.EnableClientState(0x8078);      /* couleurs non, textures oui */
    gl.f.Color3f(1.0f, 1.0f, 1.0f);
    gl.f.VertexPointer(2, 0x1406, 0, gl_xy); gl.f.TexCoordPointer(2, 0x1406, 0, gl_uv);
    gl_tracer(0x0007, 4 * n);                                  /* GL_QUADS */
}

static void gl_debut(void) { }
static void gl_montrer(const GfxEssai *e, long image) { (void)e; (void)image; gl.f.aSwapBuffers(gl_ctx); }
static ul32 gl_image0(const GfxEssai *e) {                     /* le tampon arrière, rangée par rangée, de haut en bas */
    int x, y, w = gfx_W > 4096 ? 4096 : gfx_W;
    unsigned long err;
    ul32 c = 0;
    gl.f.Finish();
    for (y = 0; y < gfx_H; y++) {
        gl.f.ReadPixels(0, gfx_H - 1 - y, w, 1, 0x1908, 0x1401, gfx_rangee);         /* GL_RGBA, GL_UNSIGNED_BYTE */
        for (x = 0; x < w; x++) gfx_rangee[4 * x + 3] = 0;     /* (alpha : écarté) */
        c = ps_crc(gfx_rangee, 4L * w, c);
    }
    err = gl.f.GetError();
    if (err) { gl_erreurs++; gl_derniere = err; }
    gl_montrer(e, 0);
    return c;
}
static const GfxNiveau niveau_gl = {"gl", gl_debut, gl_montrer, gl_image0};

static void gl_fermer(void) {
    if (gl_ctx) { gl.f.aSetCurrentContext(0); gl.f.aSetDrawable(gl_ctx, 0); gl.f.aDestroyContext(gl_ctx); gl_ctx = 0; }
    gfx_vers_ecran();                                          /* (avant de détruire la fenêtre : plus le port courant) */
    if (gl_fen) { DisposeWindow(gl_fen); gl_fen = 0; }
}
static void gl_longue(const char *titre, const unsigned char *s) {     /* un long texte, par lignes de 100 caractères */
    Texte t;
    long i = 0, n = 0;
    if (!s) return;
    while (s[n] && n < 6000) n++;
    t_init(&t, 160);
    while (i < n) {
        long f = i + 100 < n ? i + 100 : n;
        if (f < n) { long k = f; while (k > i && s[k] != ' ') k--; if (k > i) f = k; }
        t.n = 0; t_ajout(&t, titre); gfx_ascii(&t, s + i, f - i);
        j_ligne(t.b);
        i = f;
        while (i < n && s[i] == ' ') i++;
    }
    pf_free(t.b);
}
static int gl_ouvrir(const char *nom, int SW, int SH) {
    static const long avec[5] = {4, 5, 73, 72, 0};     /* AGL_RGBA, AGL_DOUBLEBUFFER, AGL_ACCELERATED, AGL_NO_RECOVERY */
    static const long sans[3] = {4, 5, 0};             /* sinon : n'importe quel moteur (rendu par le processeur) */
    Rect r;
    void *format;
    int accelere = 1, x, y;
    long zero = 0, v = 0;
    Texte t;
    SetRect(&r, 0, 0, (short)gfx_W, (short)gfx_H);
    OffsetRect(&r, (short)(gfx_ecran.left + (SW - gfx_W) / 2), (short)(gfx_ecran.top + (SH - gfx_H) / 2));
    gl_ctx = 0;
    gl_fen = NewCWindow(0, &r, "\p", true, plainDBox, (WindowPtr)-1, false, 0);
    if (!gl_fen) { gfx_echec(nom, "NewCWindow", MemError()); return 0; }
    format = gl.f.aChoosePixelFormat(0, 0, avec);
    if (!format) { accelere = 0; format = gl.f.aChoosePixelFormat(0, 0, sans); }
    if (!format) { gl_fermer(); gfx_echec(nom, "aglChoosePixelFormat (aucun format)", 0); return 0; }
    gl_ctx = gl.f.aCreateContext(format, 0);
    gl.f.aDestroyPixelFormat(format);
    if (!gl_ctx) { gl_fermer(); gfx_echec(nom, "aglCreateContext", 0); return 0; }
    if (!gl.f.aSetDrawable(gl_ctx, (CGrafPtr)gl_fen)) { gl_fermer(); gfx_echec(nom, "aglSetDrawable", 0); return 0; }
    if (!gl.f.aSetCurrentContext(gl_ctx)) { gl_fermer(); gfx_echec(nom, "aglSetCurrentContext", 0); return 0; }
    gl.f.aSetInteger(gl_ctx, 222, &zero);                      /* AGL_SWAP_INTERVAL 0 : sans attendre l'écran */
    gl.f.Viewport(0, 0, gfx_W, gfx_H);
    gl.f.MatrixMode(0x1701); gl.f.LoadIdentity();              /* projection : pixels, y vers le bas (comme QuickDraw) */
    gl.f.Ortho(0.0, (double)gfx_W, (double)gfx_H, 0.0, -1.0, 1.0);
    gl.f.MatrixMode(0x1700); gl.f.LoadIdentity();
    gl.f.Disable(0x0BD0);                                      /* GL_DITHER */
    gl.f.ShadeModel(0x1D00);                                   /* GL_FLAT */
    gl.f.PixelStorei(0x0CF5, 1); gl.f.PixelStorei(0x0D05, 1);  /* rangées sans alignement, envoi et lecture */
    for (y = 0; y < 64; y++)                                   /* la texture : le motif du niveau QuickDraw */
        for (x = 0; x < 64; x++) {
            unsigned char *q = gfx_rangee + 4 * (64 * y + x);
            q[0] = (unsigned char)x; q[1] = (unsigned char)y; q[2] = (unsigned char)(((x ^ y) & 16) ? 255 : 64); q[3] = 255;
        }
    gl.f.TexImage2D(0x0DE1, 0, 0x1908, 64, 64, 0, 0x1908, 0x1401, gfx_rangee);
    gl.f.TexParameteri(0x0DE1, 0x2801, 0x2600); gl.f.TexParameteri(0x0DE1, 0x2800, 0x2600);      /* au plus proche */
    gl.f.TexEnvi(0x2300, 0x2200, 0x1E01);                      /* GL_REPLACE : la texture telle quelle */
    gl.f.EnableClientState(0x8074);                            /* GL_VERTEX_ARRAY */
    gl.f.GetIntegerv(0x0D33, &v);                              /* GL_MAX_TEXTURE_SIZE */
    t_init(&t, 600);
    t_ajout(&t, "  OpenGL : "); t_ajout(&t, accelere ? "accelere par la carte" : "PAS accelere (rendu par le processeur)");
    t_ajout(&t, " ; GL_VERSION "); gfx_ascii(&t, gl.f.GetString(0x1F02), 80);
    t_ajout(&t, " ; texture au plus "); t_entier(&t, v); t_ligne(&t, "");
    t_ajout(&t, "  GL_VENDOR "); gfx_ascii(&t, gl.f.GetString(0x1F00), 80);
    t_ajout(&t, " ; GL_RENDERER "); gfx_ascii(&t, gl.f.GetString(0x1F01), 120); t_ligne(&t, "");
    j_texte(&t);
    pf_free(t.b);
    return 1;
}
static void gfx_gl(int tailles[][2], int nt, int SW, int SH) {
    static const GfxEssai essais[4] = {
        {"echange", "", sg_rien, 1, {0, 0, 0}, 1},
        {"points", "points", sg_points, 1, {2000, 20000, 200000}, 3},
        {"poly", "triangles", sg_poly, 1, {1000, 10000, 100000}, 3},
        {"textures", "sprites", sg_textures, 1, {50, 500, 5000}, 3}};
    static const GfxEssai vbl = {"echange.vbl", "", sg_rien, 1, {0, 0, 0}, 1};
    const char *dem = "gfx.gl.demarrage";
    int i, k, manque = -1, extensions = 0;
    char nom[48];
    j_ligne("--- niveau OpenGL (appels d'OpenGL 1.1, tableaux de sommets ; une fenetre de la taille essayee)");
    if (!commencer(dem)) return;
    for (i = 0; i < GL_N; i++) {
        gl.p[i] = gfx_symbole("\pOpenGLLibrary", gl_noms[i]);
        if (!gl.p[i] && gl_noms[i][0] == 'a') gl.p[i] = gfx_symbole("\pAGL", gl_noms[i]);       /* (AGL à part ?) */
        if (!gl.p[i] && manque < 0) manque = i;
    }
    gl_xy = (float *)NewPtr(GL_SOMMETS * 2 * (long)sizeof(float));
    gl_coul = (unsigned char *)NewPtr(GL_SOMMETS * 4);
    gl_uv = (float *)NewPtr(GL_QUADS_MAX * 4 * 2 * (long)sizeof(float));
    if (manque >= 0) {
        Texte t;
        t_init(&t, 160);
        t_ajout(&t, "OpenGLLibrary absente ou incomplete (introuvable : "); t_ajout(&t, gl_noms[manque]); t_ajout(&t, ")");
        rate(dem, t.b);
        pf_free(t.b);
    } else if (!gl_xy || !gl_coul || !gl_uv) rate(dem, "memoire insuffisante pour les tableaux de sommets (4 Mo)");
    finir(dem);
    gl_erreurs = 0; gl_derniere = 0;
    gfx_n = &niveau_gl;
    for (k = 0; manque < 0 && gl_xy && gl_coul && gl_uv && k < nt && !pf_interrompu(); k++) {
        long un = 1;
        int ok;
        gfx_W = tailles[k][0]; gfx_H = tailles[k][1];
        SetRect(&gfx_r, 0, 0, (short)gfx_W, (short)gfx_H);
        gfx_nom_taille(nom, "gl", "ouverture");
        if (!commencer(nom)) continue;
        ok = gl_ouvrir(nom, SW, SH);
        if (ok && !extensions) { gl_longue("  GL_EXTENSIONS ", gl.f.GetString(0x1F03)); extensions = 1; }
        finir(nom);
        if (!ok) continue;
        for (i = 0; i < 4 && !pf_interrompu(); i++) gfx_groupe(&essais[i]);
        if (!pf_interrompu()) {
            gl.f.aSetInteger(gl_ctx, 222, &un);                /* un échange par balayage de l'écran */
            gfx_groupe(&vbl);
        }
        gl_fermer();
    }
    if (gl_erreurs) {
        Texte t;
        t_init(&t, 160);
        t_ajout(&t, "glGetError a signale "); t_entier(&t, gl_erreurs); t_ajout(&t, " fois une erreur ; la derniere : 0x");
        t_hex8(&t, (ul32)gl_derniere);
        rate("gfx.gl", t.b);
        pf_free(t.b);
    }
    if (gl_xy) DisposePtr((Ptr)gl_xy);
    if (gl_coul) DisposePtr((Ptr)gl_coul);
    if (gl_uv) DisposePtr((Ptr)gl_uv);
    gl_xy = 0; gl_uv = 0; gl_coul = 0;
    gfx_vers_ecran();
}

/* ------------------------------------------------------------------ r30 : un niveau qui plante est rattrapé (essayer.c)
   Noté raté avec l'exception, refermé si c'est encore possible, et le niveau suivant se fait. */
static int gfx_t[3][2], gfx_nt, gfx_ew, gfx_eh;                /* les tailles essayées ; l'écran */
static void lancer_niveaux(void *p) { (void)p; gfx_niveaux(); }
static void lancer_dsp(void *p) { (void)p; gfx_dsp(gfx_ew, gfx_eh); }
static void lancer_gl(void *p) { (void)p; gfx_gl(gfx_t, gfx_nt, gfx_ew, gfx_eh); }
static void refermer(void *p) { (void)p; dsp_fermer(); gl_fermer(); }
static void gfx_sous_garde(void (*f)(void *)) {
    char mots[100];
    Texte t;
    t_init(&t, 1200);
    if (mac9_essayer(f, 0, mots, &t)) {
        Texte r;
        silence = 0;
        t_init(&r, 200);
        t_ajout(&r, "PLANTE, rattrape ; "); t_ajout(&r, mots);
        rate(essai_nom, r.b);
        r.n = 0;
        t_ajout(&r, "  PLANTE, rattrape (le niveau suivant se fait), pendant "); t_ajout(&r, essai_nom);
        j_ligne(r.b);
        j_texte(&t);
        if (mac9_essayer(refermer, 0, mots, 0)) {
            j_ligne("  (le refermer plante aussi : laisse ouvert)");
            dsp_c = 0; gl_ctx = 0;
            gfx_vers_ecran();
        }
        gfx_a.g = 0; gfx_a.base = 0;                           /* (peut-être le tampon de DrawSprocket) */
        pf_free(r.b);
    }
    pf_free(t.b);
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
    repartir();                                                /* r23 : après un autre banc, dans le même lancement */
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
    t_ajout(&t, "Gaia " GV_VERSION " - banc graphique (choix 0) - passage "); t_entier(&t, journal_numero); t_ligne(&t, "");
    mac9_infos(&t);
    t_ajout(&t, "base de temps : "); t_reel(&t, tbHz / 1.0e6, 3); t_ligne(&t, " MHz (mftb, etalonnee sur Microseconds)");
    t_ligne(&t, "Format : TEST nom valeur unite CRC=empreinte NS=nanosecondes par image");
    t_ligne(&t, "Rien n'est bride : images/s aussi vite que possible, 1,5 s par palier.");
    t_ligne(&t, "Noms : gfx.<niveau>.<taille>.<scene>.<charge> ; niveaux : qd (QuickDraw), dsp (DrawSprocket), gl (OpenGL).");
    t_ligne(&t, "recopie : le tampon recopie a l'ecran, sans dessin (le plafond) ; echange : l'echange des tampons seul ;");
    t_ligne(&t, "echange.vbl : cale sur l'ecran ; points ; poly : triangles ; textures : sprites de 64 et 128 points ;");
    t_ligne(&t, "direct : QuickDraw a l'ecran meme. Les trois niveaux dessinent les memes points, triangles et sprites.");
    t_ligne(&t, "calcul : le processeur seul, ni memoire ni dessin ; NS : par tirage (qd et dsp devraient etre pareils).");
    t_ligne(&t, "a_60_images_s, a_30_images_s : charge tenue a cette cadence (droite par les paliers extremes).");
    t_ligne(&t, "CRC : une premiere image toujours la meme (qd : la zone de l'ecran, lue dans la memoire video ;");
    t_ligne(&t, "dsp : le tampon arriere ; gl : glReadPixels du tampon arriere).");
    t_ajout(&t, "Tampons : "); t_entier(&t, gfx_prof); t_ajout(&t, " bits ; ecran : "); t_entier(&t, profEcran); t_ajout(&t, " bits");
    t_ligne(&t, profEcran < 16 ? " (CONSEIL : milliers ou millions de couleurs ; ici chaque recopie convertit)" : "");
    if (nsauter) { t_ajout(&t, "Sautes cette fois (plantes avant) : "); t_entier(&t, nsauter); t_ligne(&t, ""); }
    t_ligne(&t, "");
    j_texte(&t);
    pf_free(t.b);
    garde_poser();
    total = 1 + nt * 6 + 1 + 1 + ((SW > 640 && SH > 480) ? 12 : 8) + 1 + nt * 6;  /* niveaux, qd (r38 : et le calcul), dsp (de même), gl */
    GetGWorld(&ancien, &ancienD);
    for (k = 0; k < nt; k++) { gfx_t[k][0] = tailles[k][0]; gfx_t[k][1] = tailles[k][1]; }
    gfx_nt = nt; gfx_ew = SW; gfx_eh = SH;
    copier(essai_nom, "gfx.niveaux", 56);
    if (!pf_interrompu()) gfx_sous_garde(lancer_niveaux);
    gfx_vers_ecran();
    gfx_poly = OpenPoly();                                     /* un triangle (4 points), réécrit à chaque fois */
    MoveTo(0, 0); LineTo(10, 0); LineTo(10, 10); LineTo(0, 0);
    ClosePoly();
    if (gfx_poly) HLock((Handle)gfx_poly);
    gfx_W = 64; gfx_H = 64;
    if (gfx_tampon(&gfx_tex, 64, 64)) gfx_motif(&gfx_tex, 64, 64, 0);
    j_ligne("--- niveau QuickDraw");
    gfx_n = &niveau_qd;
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
        if (k == 0 && !pf_interrompu()) gfx_calcul();
        gfx_liberer(&gfx_a); gfx_liberer(&gfx_b);
    }
    gfx_vers_ecran();
    { Rect tout; SetRect(&tout, 0, 0, (short)SW, (short)SH); ForeColor(blackColor); PaintRect(&tout); }
    if (!pf_interrompu()) gfx_sous_garde(lancer_dsp);          /* 0.22 */
    gfx_vers_ecran();
    if (!pf_interrompu()) gfx_sous_garde(lancer_gl);           /* 0.22 */
    gfx_vers_ecran();
    { Rect tout; SetRect(&tout, 0, 0, (short)SW, (short)SH); ForeColor(blackColor); PaintRect(&tout); }
    gfx_liberer(&gfx_tex);
    if (gfx_poly) { HUnlock((Handle)gfx_poly); KillPoly(gfx_poly); gfx_poly = 0; }
    SetGWorld(ancien, ancienD);
    j_ligne("(RAVE : mesure par l'essai THEIERE ; QuickDraw 3D, Glide : pas mesures)");
    garde_oter();
    resume();
    mac9_effacer(resultats_nom);                               /* r27 : à la fin il ne reste que le journal */
    etat_ecrire("", 1);
    if (jref) { FSClose(jref); FlushVol(0, volSortie); jref = 0; }
    return 0;
}
