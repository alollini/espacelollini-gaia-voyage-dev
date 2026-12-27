/* Gaia r32 — le visuel par une carte 3D (RAVE) : la part sans Mac OS (essayée sous Linux : Outils/essai_visuel_rave.c).
   Le ciel : la carte du monde en 8 textures de 256 x 256, sur une sphère de 35 000 AL autour du Soleil (la parallaxe du noyau).
   Les étoiles : triées par le noyau (branches), envoyées par paquets de points qui ajoutent leur lumière ; chacune sur ses 4
   pixels, comme le rendu par le processeur. Les brillantes : un carré avec une tache douce, dont la largeur suit l'éclat.
   Les nébuleuses (r33) : 184 taches de gaz chacune, des carrés face à la caméra mais placés dans l'espace : en tournant autour, les
   proches glissent devant les lointaines ; du fond vers l'avant, chacune ajoute sa lumière et voile un peu ce qui est derrière.
   Tout est coupé au bord de l'image ici : RAVE ne le promet pas. */
typedef struct { float x, y, z, invW, r, g, b, a; } QAVGouraud;
typedef struct { float x, y, z, invW, r, g, b, a, uOverW, vOverW, kd_r, kd_g, kd_b, ks_r, ks_g, ks_b; } QAVTexture;
typedef struct QAContexte QAContexte;
struct QAContexte {                    /* TQADrawContext : le début, jusqu'aux méthodes de RAVE 1.0 */
    void *prive;
    long version;
    void (*setFloat)(QAContexte *, long, float);
    void (*setInt)(QAContexte *, long, unsigned long);
    void (*setPtr)(QAContexte *, long, const void *);
    void *getFloat, *getInt, *getPtr, *drawPoint, *drawLine;
    void (*drawTriGouraud)(const QAContexte *, const QAVGouraud *, const QAVGouraud *, const QAVGouraud *, unsigned long);
    void (*drawTriTexture)(const QAContexte *, const QAVTexture *, const QAVTexture *, const QAVTexture *, unsigned long);
    void (*drawVGouraud)(const QAContexte *, unsigned long, long, const QAVGouraud *, const unsigned long *);
    void (*drawVTexture)(const QAContexte *, unsigned long, long, const QAVTexture *, const unsigned long *);
    void *drawBitmap;
    void (*renderStart)(const QAContexte *, const void *, const QAContexte *);
    long (*renderEnd)(const QAContexte *, const void *);
};
#define V3_TUILE 256
#define V3_TUILES 8                    /* 4 x 2 */
#define V3_PAS 8                       /* une tuile : 8 x 8 carrés de 11,25 degrés */
#define V3_HALOS 8
#define V3_COTE 32                     /* texture d'une tache */
#define V3_PAQUET 2046                 /* sommets d'un envoi : points, ou carrés (6 par point) */
#define V3_LOT 510                     /* sommets avec texture d'un envoi : 170 triangles */
#define V3_GAZ 256                     /* texture du gaz : 4 taches de 128 x 128 */
#define V3_MODELES 24
#define V3_TACHES 1050                 /* carrés de gaz par image, environ */
#define V3_OPACITE 0.9f                /* r34 (Alex) : un peu plus de transparence */
#define V3_NAISSANCE 0.07f             /* r34 (Alex) : une tache apparaît à 7 % de son opacité, puis monte à mesure qu'on approche */
#define V3_ETOILES ETOILES_RAVE        /* r36 : 60 000 avant */
#define V3_RAYON 10731.0f              /* pc : la même que le noyau */

typedef struct {
    QAContexte *ctx;
    void *ciel[V3_TUILES], *halo[V3_HALOS], *gaz;
    float poids[V3_MODELES][NEB_TACHES + 1];              /* lumière des n premières taches d'un modèle */
    u8 creux[V3_MODELES][NEB_TACHES];  /* v3_eclat : ce qu'une tache doit perdre quand la 3D est éclaircie à l'écran */
    double t_gaz;
    long taches;                       /* carrés de l'image */
    int W, H;
    u16 *ton, *envoi;                  /* lumière -> ton d'écran (65 280 = 255) ; lumière -> ton envoyé à la carte (v3_eclat) */
    float gain[V3_TUILES];             /* tuile sombre : ses tons multipliés d'autant dans la texture, rendus par la couleur du dessin */
    EtoileVue *vues;
    QAVGouraud *points;
    long npoints, envoyes;             /* sommets de l'image */
    int carres;                        /* r36 : un pixel d'étoile est un carré d'un pixel (deux triangles), et non un point (v3_mesurer) */
    float part_gaz;                    /* r36 : part des taches de gaz dessinées, 1 à 0,25 : ce que la cadence demande (sonde_gaz) */
    int lots;                          /* r36 : les triangles avec texture partent par lots (drawVTexture), et non un par un */
    long nlot;
    QAVTexture lot[V3_LOT];
    u16 fond[96 * 64][3];              /* lumière du ciel, une mesure par carré de 32 pixels : une étoile faible s'y noie, comme en vrai */
    float lin[256];
    int fw;
    float sommets[(4 * V3_PAS + 1) * (2 * V3_PAS + 1)][3];
} V3;

/* Un émulateur peut éclaircir la 3D à l'écran (« 3D brightness » de SSS, 145 % : ton d'écran = ton envoyé puissance 100/145), comme un moniteur
   de Mac ; nos tons sont déjà ceux de l'écran : on envoie l'inverse. envoi : 65 536 cases, ou v->ton si rien n'est à défaire. */
static void v3_eclat(V3 *v, int pourcent) {
    float p = (float)pourcent / 100.0f;
    long i;
    int avant = -1;
    u16 t = 0;
    for (i = 0; i < 65536; i++) {
        if ((int)v->ton[i] != avant) { avant = (int)v->ton[i]; t = avant ? (u16)(65280.0f * m_exp2(p * m_log2((float)avant * (1.0f / 65280.0f)))) : 0; }
        v->envoi[i] = t;
    }
}
/* ---- textures (pixels de 32 bits : 0RVB) */
static void v3_pixels_ciel(V3 *v, const Ciel *c, int tuile, u32 *o) {
    const float *lin = v->lin;
    int x0 = (tuile & 3) * V3_TUILE, y0 = (tuile >> 2) * V3_TUILE, i, j, k, W = c->cw, H = c->ch;
    u32 g = 12345u + (u32)tuile;
    float gain = 1.0f;
    if (v->envoi != v->ton) {                                                 /* tons assombris : 256 niveaux n'y suffiraient pas, la carte de SSS en a 65 536 */
        int m = 0;
        for (j = y0 * H / 512; j < (y0 + V3_TUILE) * H / 512; j++) for (i = 3 * (x0 * W / 1024); i < 3 * ((x0 + V3_TUILE) * W / 1024); i++) if (c->carte[3L * j * W + i] > m) m = c->carte[3L * j * W + i];
        gain = lin[m] * 1.1f; gain = 65280.0f / (float)(1 + v->envoi[gain > 65535.0f ? 65535 : (int)gain]);
        if (gain > 16.0f) gain = 16.0f;
    }
    v->gain[tuile] = gain;
    for (j = 0; j < V3_TUILE; j++) for (i = 0; i < V3_TUILE; i++) {
        /* le texel k est au bord k / 255 de la tuile : deux tuiles voisines ont le même bord, pas de couture */
        float x = (x0 + (float)i * (V3_TUILE / 255.0f)) * (float)W / 1024.0f - 0.5f, y = (y0 + (float)j * (V3_TUILE / 255.0f)) * (float)H / 512.0f - 0.5f, fx, fy, l[3], lum;
        int ix = (int)(x + 1.0f) - 1, iy = (int)(y + 1.0f) - 1, ix1, iy1;
        const u8 *a, *b;
        u32 s = 0;
        fx = x - (float)ix; fy = y - (float)iy;
        ix1 = (ix + 1) % W; if (ix < 0) ix += W;
        ix %= W; iy1 = iy + 1 < H ? iy + 1 : H - 1; if (iy < 0) iy = 0;
        a = c->carte + 3L * iy * W; b = c->carte + 3L * iy1 * W;
        g ^= g << 13; g ^= g >> 17; g ^= g << 5;                              /* tramage : pas de bandes dans les tons sombres */
        for (k = 0; k < 3; k++) l[k] = (lin[a[3 * ix + k]] * (1.0f - fx) + lin[a[3 * ix1 + k]] * fx) * (1.0f - fy) + (lin[b[3 * ix + k]] * (1.0f - fx) + lin[b[3 * ix1 + k]] * fx) * fy;
        lum = 0.211f * l[0] + 0.715f * l[1] + 0.074f * l[2];                  /* couleurs atténuées d'un quart, comme anim_ciel */
        for (k = 0; k < 3; k++) {
            float e = lum + 0.75f * (l[k] - lum);
            u32 t = (u32)((float)v->envoi[e > 65535.0f ? 65535 : e < 0 ? 0 : (int)e] * gain) + (g & 255u);
            s = s << 8 | (t >> 8 > 255 ? 255 : t >> 8);
        }
        o[j * V3_TUILE + i] = s;
    }
}
static float v3_sigma(const V3 *v, float F) { float e = (float)v->H / 1080.0f; return 0.5f * (e < 0.75f ? 0.85f : 1.0f) * m_pow(F * 2.0f, 0.21f); }
static float v3_pic(const V3 *v, float F) { float s = v3_sigma(v, F); return F / (2.0f * M_PI_F * s * s); }       /* lumière au centre */
static float v3_etendue(float pic) { float e = m_log2(pic * 2500.0f) * 0.6931f; return e < 1.0f ? 1.0f : e; }      /* bord : 1/2 500 */
static void v3_pixels_halo(const V3 *v, int niveau, u32 *o) {
    float pic = v3_pic(v, 0.5f * m_exp2(2.0f * (float)niveau)), E = v3_etendue(pic);
    int i, j;
    for (j = 0; j < V3_COTE; j++) for (i = 0; i < V3_COTE; i++) {
        float x = ((float)i + 0.5f) * (2.0f / V3_COTE) - 1.0f, y = ((float)j + 0.5f) * (2.0f / V3_COTE) - 1.0f, d = x * x + y * y, l = 0;
        u32 t;
        if (d < 1.0f) l = pic * (m_exp(-d * E) - m_exp(-E)) * 4096.0f;
        t = (u32)v->envoi[l > 65535.0f ? 65535 : l < 0 ? 0 : (int)l] >> 8;
        o[j * V3_COTE + i] = t << 16 | t << 8 | t;
    }
}

/* ---- le gaz : une tache douce, déformée et froissée par un bruit fractal en crêtes ; ARVB : lumière = opacité */
static u32 v3_h(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }
static float v3_bruit(float x, float y, u32 g) {                              /* bruit lissé, 0 à 1 */
    int ix = (int)(x + 1000.0f) - 1000, iy = (int)(y + 1000.0f) - 1000, k;
    float c[4], fx = x - (float)ix, fy = y - (float)iy;
    for (k = 0; k < 4; k++) c[k] = (float)(v3_h((u32)(ix + (k & 1)) * 7919u ^ v3_h((u32)(iy + (k >> 1)) + g)) >> 16) * (1.0f / 65536.0f);
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    return (c[0] + (c[1] - c[0]) * fx) * (1.0f - fy) + (c[2] + (c[3] - c[2]) * fx) * fy;
}
static void v3_pixels_gaz(u32 *o) {
    int i, j, k, q;
    for (q = 0; q < 4; q++) {
        u32 g = 100u * (u32)(q + 1);
        float somme = 0, voulu = 0;
        u32 *l = o + 128 * (q & 1) + 128L * V3_GAZ * (q >> 1);
        for (j = 0; j < 128; j++) for (i = 0; i < 128; i++) {
            float x = ((float)i - 63.5f) * (1.0f / 62.0f), y = ((float)j - 63.5f) * (1.0f / 62.0f), d = 1.0f - x * x - y * y, n = 0, a = 0.5f, p = 2.6f, u, v, e;
            if (d < 0) d = 0;
            else {                                                           /* contour irrégulier, crêtes fines : des volutes, pas des boules */
                voulu += d * d * d * d;
                u = x + 0.7f * (v3_bruit(x * 1.6f, y * 1.6f, g) - 0.5f) + 0.3f * (v3_bruit(x * 4.1f, y * 4.1f, g + 3) - 0.5f);
                v = y + 0.7f * (v3_bruit(x * 1.6f, y * 1.6f, g + 7) - 0.5f) + 0.3f * (v3_bruit(x * 4.1f, y * 4.1f, g + 5) - 0.5f);
                for (k = 0; k < 5; k++, a *= 0.62f, p *= 2.03f) { float b = 2.0f * v3_bruit(u * p, v * p, g + 20 + (u32)k) - 1.0f; b = 1.0f - 1.7f * (b < 0 ? -b : b); n += a * (b < 0 ? 0 : b * b); }
                e = 1.0f - 1.2f * (u * u + v * v); e = e < 0 ? 0 : e * e;
                d = d * e * (0.45f + 1.2f * n);
            }
            somme += d;
            l[j * V3_GAZ + i] = (u32)(d * 60000.0f);
        }
        voulu /= somme * 60000.0f;                                           /* la même lumière qu'une tache ronde (1 - d²)^4 : celle des mesures */
        for (j = 0; j < 128; j++) for (i = 0; i < 128; i++) {
            float d = (float)l[j * V3_GAZ + i] * voulu;
            u32 t = (u32)((d > 1.0f ? 1.0f : d) * 255.0f + 0.5f);
            l[j * V3_GAZ + i] = t << 24 | t << 16 | t << 8 | t;
        }
    }
}
/* r36 : le lot part avant tout changement de texture ou de mélange */
static void v3_lot(V3 *v) {
    if (v->nlot) v->ctx->drawVTexture(v->ctx, (unsigned long)v->nlot, 3 /* kQAVertexMode_Tri */, v->lot, 0);
    v->nlot = 0;
}
static void v3_tri(V3 *v, const QAVTexture *a, const QAVTexture *b, const QAVTexture *c) {
    if (!v->lots) { v->ctx->drawTriTexture(v->ctx, a, b, c, 0); return; }
    if (v->nlot == V3_LOT) v3_lot(v);
    v->lot[v->nlot++] = *a; v->lot[v->nlot++] = *b; v->lot[v->nlot++] = *c;
}
static void v3_texture(V3 *v, const void *t) { v3_lot(v); v->ctx->setPtr(v->ctx, 13, t); }
/* ---- triangles avec texture, coupés au bord de l'image (interpolation juste : x, y, 1/w, u/w, v/w sont affines à l'écran) */
static void v3_couper(V3 *v, const QAVTexture *t[], int n) {
    QAVTexture tampon[2][12];
    int cote, i, m = n, dedans = 1;
    const float W = (float)v->W, H = (float)v->H;
    for (i = 0; i < n; i++) if (t[i]->x < 0 || t[i]->y < 0 || t[i]->x > W || t[i]->y > H) dedans = 0;
    if (dedans) { for (i = 1; i + 1 < n; i++) v3_tri(v, t[0], t[i], t[i + 1]); return; }
    for (i = 0; i < n; i++) tampon[0][i] = *t[i];
    for (cote = 0; cote < 4 && m; cote++) {
        const QAVTexture *a = tampon[cote & 1];
        QAVTexture *b = tampon[~cote & 1];
        int k = 0;
        for (i = 0; i < m; i++) {
            const QAVTexture *p = &a[i], *q = &a[(i + 1) % m];
            float dp = cote == 0 ? p->x : cote == 1 ? W - p->x : cote == 2 ? p->y : H - p->y;
            float dq = cote == 0 ? q->x : cote == 1 ? W - q->x : cote == 2 ? q->y : H - q->y;
            if (dp >= 0) b[k++] = *p;
            if ((dp >= 0) != (dq >= 0)) {
                float s = dp / (dp - dq);
                QAVTexture *o = &b[k++];
                *o = *p;
                o->x += s * (q->x - p->x); o->y += s * (q->y - p->y); o->invW += s * (q->invW - p->invW);
                o->uOverW += s * (q->uOverW - p->uOverW); o->vOverW += s * (q->vOverW - p->vOverW);
                if (cote == 0) o->x = 0; else if (cote == 1) o->x = W; else if (cote == 2) o->y = 0; else o->y = H;
            }
        }
        m = k;
    }
    for (i = 1; i + 1 < m; i++) v3_tri(v, &tampon[0][0], &tampon[0][i], &tampon[0][i + 1]);
}
static void v3_preparer(V3 *v, const Rendu *r) {   /* après ctx, W, H, ton */
    float K = anim_gain_carte(r, r->focale);
    int i, j;
    v->part_gaz = 1.0f;
    for (i = 0; i < 256; i++) v->lin[i] = r->decode[i] * K;
    for (j = 0; j <= 2 * V3_PAS; j++) for (i = 0; i <= 4 * V3_PAS; i++) {
        float l = M_PI_F * (1.0f - (float)i * (2.0f / (4 * V3_PAS))), b = M_PI_F * (0.5f - (float)j * (1.0f / (2 * V3_PAS)));
        float *p = v->sommets[j * (4 * V3_PAS + 1) + i];
        p[0] = m_cos(b) * m_cos(l) * V3_RAYON; p[1] = m_cos(b) * m_sin(l) * V3_RAYON; p[2] = m_sin(b) * V3_RAYON;
    }
}
static void v3_ciel(V3 *v, const Rendu *r, const Camera *cam) {
    static QAVTexture s[(4 * V3_PAS + 1) * (2 * V3_PAS + 1)];
    static u8 ou[(4 * V3_PAS + 1) * (2 * V3_PAS + 1)];                       /* de quel côté de l'image : 1 2 4 8 ; 16 : derrière */
    int i, j, k, t, n = 4 * V3_PAS + 1;
    QAContexte *c = v->ctx;
    float W = (float)v->W, H = (float)v->H;
    for (i = 0; i < n * (2 * V3_PAS + 1); i++) {
        float d[3], z;
        for (k = 0; k < 3; k++) d[k] = v->sommets[i][k] - cam->pos[k];
        z = d[0] * cam->avant[0] + d[1] * cam->avant[1] + d[2] * cam->avant[2];
        ou[i] = 16;
        if (z < 0.05f * V3_RAYON) continue;
        s[i].invW = 1.0f / z; s[i].z = 0.999f;
        s[i].x = 0.5f * W + r->focale * (d[0] * cam->droite[0] + d[1] * cam->droite[1] + d[2] * cam->droite[2]) * s[i].invW;
        s[i].y = 0.5f * H - r->focale * (d[0] * cam->haut[0] + d[1] * cam->haut[1] + d[2] * cam->haut[2]) * s[i].invW;
        ou[i] = (u8)((s[i].x < 0) | (s[i].x > W) << 1 | (s[i].y < 0) << 2 | (s[i].y > H) << 3);
    }
    if (c->setInt) { c->setInt(c, 9, 1); c->setInt(c, 11, 1); c->setInt(c, 12, v->envoi != v->ton); }     /* mélange : interpolé, a = 1 : opaque ; filtre ; texture seule, ou x couleur */
    for (t = 0; t < V3_TUILES; t++) {
        int pose = 0;
        for (j = 0; j < V3_PAS; j++) for (i = 0; i < V3_PAS; i++) {
            int a = ((t >> 2) * V3_PAS + j) * n + (t & 3) * V3_PAS + i, q[4];
            QAVTexture w[4];
            const QAVTexture *p[4];
            q[0] = a; q[1] = a + 1; q[2] = a + n + 1; q[3] = a + n;
            if ((ou[q[0]] | ou[q[1]] | ou[q[2]] | ou[q[3]]) & 16) continue;                /* très loin du champ */
            if (ou[q[0]] & ou[q[1]] & ou[q[2]] & ou[q[3]]) continue;                       /* tout d'un même côté */
            if (!pose) { v3_texture(v, v->ciel[t]); pose = 1; }
            for (k = 0; k < 4; k++) {
                float tu = 0.5f / V3_TUILE + (float)(i + (k == 1 || k == 2)) * ((V3_TUILE - 1.0f) / V3_TUILE / V3_PAS);
                float tv = 0.5f / V3_TUILE + (float)(j + (k >= 2)) * ((V3_TUILE - 1.0f) / V3_TUILE / V3_PAS);
                w[k] = s[q[k]];
                w[k].r = w[k].g = w[k].b = w[k].a = 1.0f; w[k].kd_r = w[k].kd_g = w[k].kd_b = 1.0f / v->gain[t]; w[k].ks_r = w[k].ks_g = w[k].ks_b = 0;
                w[k].uOverW = tu * w[k].invW; w[k].vOverW = (1.0f - tv) * w[k].invW;       /* RAVE : v = 1 en haut de la texture */
                p[k] = &w[k];
            }
            { const QAVTexture *x[3]; x[0] = p[0]; x[1] = p[1]; x[2] = p[2]; v3_couper(v, x, 3); x[1] = p[2]; x[2] = p[3]; v3_couper(v, x, 3); }
        }
    }
    v3_lot(v);
}
static void v3_fond(V3 *v, const Rendu *r, const Ciel *c, const Camera *cam) {
    int i, j, k, fh = v->H / 32 + 1;
    v->fw = v->W / 32 + 1; if (v->fw > 96) v->fw = 96; if (fh > 64) fh = 64;
    for (j = 0; j < fh; j++) for (i = 0; i < v->fw; i++) {                   /* rayon par le centre du carré, jusqu'à la sphère */
        float x = ((float)i * 32.0f + 16.0f - 0.5f * (float)v->W) / r->focale, y = (0.5f * (float)v->H - (float)j * 32.0f - 16.0f) / r->focale, d[3], n, b = 0, q = 0, t, U, V;
        const u8 *p;
        for (k = 0; k < 3; k++) d[k] = cam->avant[k] + x * cam->droite[k] + y * cam->haut[k];
        n = 1.0f / m_sqrt(1.0f + x * x + y * y);
        for (k = 0; k < 3; k++) { d[k] *= n; b += d[k] * cam->pos[k]; q += cam->pos[k] * cam->pos[k]; }
        t = b * b - q + V3_RAYON * V3_RAYON; t = t > 0 ? m_sqrt(t) - b : 0;
        for (k = 0; k < 3; k++) d[k] = (cam->pos[k] + t * d[k]) * (1.0f / V3_RAYON);
        U = (0.5f - m_atan2(d[1], d[0]) * (1.0f / (2.0f * M_PI_F))) * (float)c->cw;
        V = (0.5f - m_asin(d[2] > 1.0f ? 1.0f : d[2] < -1.0f ? -1.0f : d[2]) * (1.0f / M_PI_F)) * (float)c->ch;
        p = c->carte + 3L * ((V < 0 ? 0 : V >= (float)c->ch ? c->ch - 1 : (int)V) * (long)c->cw + (U < 0 ? 0 : U >= (float)c->cw ? c->cw - 1 : (int)U));
        for (k = 0; k < 3; k++) { float l = v->lin[p[k]]; v->fond[j * v->fw + i][k] = (u16)(l > 32767.0f ? 32767.0f : l); }
    }
}
static void v3_vider(V3 *v) {
    if (v->npoints) v->ctx->drawVGouraud(v->ctx, (unsigned long)v->npoints, v->carres ? 3 : 0 /* kQAVertexMode_Tri, _Point */, v->points, 0);
    v->envoyes += v->carres ? v->npoints / 6 : v->npoints;
    v->npoints = 0;
}
/* le dernier point du paquet devient le carré de son pixel : un carré d'un pixel de côté ne couvre qu'un seul pixel, où que le moteur en place
   le centre (un seul triangle, lui, pourrait n'en couvrir aucun) */
static void v3_en_carre(V3 *v) {
    QAVGouraud *p = &v->points[v->npoints - 1];
    int k;
    for (k = 5; k >= 0; k--) {
        p[k] = p[0];
        p[k].x += (k == 1 || k == 2 || k == 4) ? 0.5f : -0.5f; p[k].y += (k == 2 || k == 4 || k == 5) ? 0.5f : -0.5f;
    }
    v->npoints += 5;
}
static void v3_point(V3 *v, int x, int y, const long I[3], int poids) {      /* lumière x poids / 65 536 */
    QAVGouraud *p;
    const u16 *f;
    long l[3];
    int k, vu = 0;
    if (x < 0 || y < 0 || x >= v->W || y >= v->H) return;
    f = v->fond[(y >> 5 > 63 ? 63 : y >> 5) * v->fw + (x >> 5 >= v->fw ? v->fw - 1 : x >> 5)];
    for (k = 0; k < 3; k++) { l[k] = f[k] + ((I[k] * poids) >> 16); if (v->ton[l[k]] - v->ton[f[k]] >= 768) vu = 1; }
    if (!vu) return;                                                         /* moins de 3 niveaux sur 255 : ne se verrait pas */
    if (v->npoints > V3_PAQUET - 6) v3_vider(v);
    p = &v->points[v->npoints++];
    p->x = (float)x + 0.5f; p->y = (float)y + 0.5f; p->z = 0.5f; p->invW = 1.0f;
    p->r = (float)(v->envoi[l[0]] - v->envoi[f[0]]) * (1.0f / 65280.0f); p->g = (float)(v->envoi[l[1]] - v->envoi[f[1]]) * (1.0f / 65280.0f);
    p->b = (float)(v->envoi[l[2]] - v->envoi[f[2]]) * (1.0f / 65280.0f); p->a = 1.0f;
    if (v->carres) v3_en_carre(v);
}
static float v3_loin(float px) { float t = (px - 150.0f) * (1.0f / 150.0f); t = t < 0 ? 0 : t > 1.0f ? 1.0f : t; return 1.0f - t * t * (3.0f - 2.0f * t); }      /* 1 : loin ; 0 : près, jamais allégée */
/* Les nébuleuses de l'image, de la plus lointaine à la plus proche. Loin : seulement les taches les plus lumineuses (elles sont rangées ainsi). */
static void v3_nebules(V3 *v, const Rendu *r, const Ciel *c, const Camera *cam) {
    static struct { float z, px; int i; } vu[420];
    static struct { float z; int j; } ordre[NEB_TACHES];
    static float ps[NEB_TACHES][3];
    QAContexte *x = v->ctx;
    static float part[NEB_TACHES];
    float W2 = 0.5f * (float)v->W, H2 = 0.5f * (float)v->H, f = r->focale, total = 0, serre = 1.0f, coin = m_sqrt(W2 * W2 + H2 * H2) / f;
    int i, j, k, n, nv = 0;
    v->taches = 0;
    for (i = 0; i < c->nneb && nv < 420; i++) {
        const Nebule *b = &c->neb[i];
        float d[3], z, l = 0, px;
        for (k = 0; k < 3; k++) { d[k] = b->c[k] - cam->pos[k]; l += d[k] * d[k]; }
        z = d[0] * cam->avant[0] + d[1] * cam->avant[1] + d[2] * cam->avant[2];
        if (z < -1.5f * b->R) continue;
        px = b->R * f / (m_sqrt(l) + 0.3f * b->R);
        if (px < 2.5f || m_sqrt(l - z * z > 0 ? l - z * z : 0) - 1.9f * b->R > (z > 0 ? z : 0) * coin + b->R * coin) continue;
        for (j = nv++; j > 0 && vu[j - 1].z < l; j--) vu[j] = vu[j - 1];      /* la plus lointaine d'abord */
        vu[j].z = l; vu[j].px = px; vu[j].i = i;
        total += v3_loin(px) * (5.0f + 0.8f * px);
    }
    if (!nv) return;
    if (total > (float)V3_TACHES * v->part_gaz) serre = (float)V3_TACHES * v->part_gaz / total;
    if (x->setInt) { x->setInt(x, 9, 2); x->setInt(x, 109, 1); x->setInt(x, 110, 0x303); x->setInt(x, 11, 1); x->setInt(x, 12, 1); }      /* ONE, ONE_MINUS_SRC_ALPHA */
    v3_texture(v, v->gaz);
    for (i = 0; i < nv; i++) {
        const Nebule *b = &c->neb[vu[i].i];
        const u8 *t = c->taches + 8L * NEB_TACHES * b->modele;
        float m[3][3], o[3], gain, e = b->eclat * V3_OPACITE, nf, large, lum = 0;
        int nt = 0;
        /* nf taches, un nombre à virgule qui grandit quand on approche : les dernières venues sont presque transparentes, les suivantes montent
           en fondu ; la lumière qui manque encore est rendue par les autres (gain) : rien n'apparaît d'un coup */
        nf = (5.0f + 0.8f * vu[i].px) * (1.0f - (1.0f - serre) * v3_loin(vu[i].px));
        if (v->part_gaz < 1.0f && nf > (float)NEB_TACHES * v->part_gaz) nf = (float)NEB_TACHES * v->part_gaz;      /* r36 : trop lent : la proche aussi */
        if (nf < 3.0f) nf = 3.0f;
        large = 0.6f * nf + 3.0f; if (large > 90.0f) large = 90.0f;
        n = nf > (float)NEB_TACHES ? NEB_TACHES : (int)nf;
        for (j = 0; j < n; j++) {
            float a = (nf - (float)j) / large;
            a = a >= 1.0f ? 1.0f : V3_NAISSANCE + (1.0f - V3_NAISSANCE) * a * a * (3.0f - 2.0f * a);
            part[j] = a; lum += a * (v->poids[b->modele][j + 1] - v->poids[b->modele][j]);
        }
        gain = v->poids[b->modele][NEB_TACHES] / lum; if (gain > 1.6f) gain = 1.6f;
        if (vu[i].px < 8.0f) e *= (vu[i].px - 2.5f) * (1.0f / 5.5f);           /* elle naît peu à peu */
        for (k = 0; k < 3; k++) {                                            /* axes du modèle -> axes de la caméra, taille comprise */
            const float *q = k == 0 ? cam->droite : k == 1 ? cam->haut : cam->avant;
            for (j = 0; j < 3; j++) m[k][j] = (q[0] * b->ax[j] + q[1] * b->ax[3 + j] + q[2] * b->ax[6 + j]) * b->R * (1.0f / 127.0f);
            o[k] = q[0] * (b->c[0] - cam->pos[0]) + q[1] * (b->c[1] - cam->pos[1]) + q[2] * (b->c[2] - cam->pos[2]);
        }
        for (j = 0; j < n; j++) {
            const u8 *p = t + 8 * j;
            float q[3], z, R = (float)p[3] * b->R * (1.0f / 255.0f);
            for (k = 0; k < 3; k++) q[k] = (float)(signed char)p[k];
            z = o[2] + m[2][0] * q[0] + m[2][1] * q[1] + m[2][2] * q[2];
            if (z < 0.45f * R) continue;                                     /* la caméra est dedans : elle s'efface (plus bas) */
            ps[j][0] = o[0] + m[0][0] * q[0] + m[0][1] * q[1] + m[0][2] * q[2]; ps[j][1] = o[1] + m[1][0] * q[0] + m[1][1] * q[1] + m[1][2] * q[2]; ps[j][2] = R;
            for (k = nt++; k > 0 && ordre[k - 1].z < z; k--) ordre[k] = ordre[k - 1];
            ordre[k].z = z; ordre[k].j = j;
        }
        for (k = 0; k < nt; k++) {
            const u8 *p;
            float z = ordre[k].z, s = f / z, R, X, Y, a = e, kd[3];
            int q, h, w1;
            QAVTexture w[4];
            const QAVTexture *pw[4];
            j = ordre[k].j; p = t + 8 * j; R = ps[j][2]; X = W2 + ps[j][0] * s; Y = H2 - ps[j][1] * s;
            if (z < 1.6f * R) a *= (z / R - 0.45f) * (1.0f / 1.15f);
            R *= s;
            if (X + R < 0 || Y + R < 0 || X - R > (float)v->W || Y - R > (float)v->H) continue;
            a *= gain * part[j] * (1.0f / 255.0f);
            for (q = 0; q < 3; q++) { kd[q] = (float)p[4 + q] * a * (v->envoi != v->ton ? (float)v->creux[b->modele][j] * (1.0f / 255.0f) : 1.0f); if (kd[q] > 1.0f) kd[q] = 1.0f; }
            a *= (float)p[7]; if (a > 1.0f) a = 1.0f;
            if (a < 0.004f && kd[0] < 0.004f && kd[1] < 0.004f && kd[2] < 0.004f) continue;
            h = (int)(v3_h((u32)(j + 200 * b->modele)) >> 8 & 31);             /* laquelle des 4 taches, et dans quel sens : 32 allures */
            w1 = h >> 2;
            for (q = 0; q < 4; q++) {
                int d = q == 1 || q == 2, bas = q >= 2, tu = d ^ (w1 & 1), tv = bas ^ (w1 >> 1 & 1);
                if (w1 & 4) { int y = tu; tu = tv; tv = y; }
                w[q].x = X + (d ? R : -R); w[q].y = Y + (bas ? R : -R); w[q].z = 0.45f; w[q].invW = 1.0f; w[q].r = w[q].g = w[q].b = 1.0f; w[q].a = a;
                w[q].kd_r = kd[0]; w[q].kd_g = kd[1]; w[q].kd_b = kd[2]; w[q].ks_r = w[q].ks_g = w[q].ks_b = 0;
                w[q].uOverW = 0.5f * (float)(h & 1) + (tu ? 0.496f : 0.004f); w[q].vOverW = 0.5f * (float)(h >> 1 & 1) + (tv ? 0.496f : 0.004f);
                pw[q] = &w[q];
            }
            v3_couper(v, pw, 4);
            v->taches++;
        }
    }
    v3_lot(v);
}
/* une fois, après v3_eclat : la lumière cumulée des taches, et ce que chacune perd si l'écran éclaircit la 3D (ton puissance p - 1, au point où elle est) */
static void v3_preparer_gaz(V3 *v, const Ciel *c, int eclat) {
    int i, j, k;
    for (i = 0; i < c->nmod && i < V3_MODELES; i++) {
        const u8 *t = c->taches + 8L * NEB_TACHES * i;
        v->poids[i][0] = 0;
        for (j = 0; j < NEB_TACHES; j++) {
            const u8 *p = t + 8 * j;
            int m = p[4] > p[5] ? p[4] : p[5];
            float s = 0;
            if (p[6] > m) m = p[6];
            v->poids[i][j + 1] = v->poids[i][j] + (float)m * (float)p[3] * (float)p[3] + 1.0f;
            v->creux[i][j] = 255;
            if (eclat <= 100) continue;
            for (k = 0; k < NEB_TACHES; k++) {
                const u8 *q = t + 8 * k;
                float R = (float)q[3] * 0.498f, d = 0;                        /* 255 = 127 unités de position */
                int l, n = q[4] > q[5] ? q[4] : q[5];
                for (l = 0; l < 3; l++) { float y = (float)((signed char)p[l] - (signed char)q[l]); d += y * y; }
                d = 1.0f - 0.67f * d / (R * R + 0.1f);                        /* 2/3 : la distance vue de côté, en moyenne */
                if (d <= 0) continue;
                if (q[6] > n) n = q[6];
                d *= d; s += d * d * (float)n * (1.0f / 255.0f);
            }
            s = 1.0f - m_exp(-s); if (s < 0.02f) s = 0.02f;
            v->creux[i][j] = (u8)(255.0f * m_pow(s, (float)(eclat - 100) * 0.01f) + 0.5f);
        }
    }
}
static void v3_etoiles(V3 *v, const Rendu *r, const Ciel *c, const Camera *cam, long n) {
    QAContexte *x = v->ctx;
    long i, brillantes = 0;
    int k, niveau, dernier = -1;
    if (x->setInt) { x->setInt(x, 9, 2); x->setInt(x, 109, 1); x->setInt(x, 110, 1); }   /* mélange OpenGL, ONE + ONE : la lumière s'ajoute */
    v->npoints = v->envoyes = 0;
    for (i = 0; i < n; i++) {
        const EtoileVue *e = &v->vues[i];
        const float *col = c->lut[e->couleur];
        long I[3];
        int ix, iy, fx, fy;
        float sx, sy;
        if (e->F >= 0.5f && !e->diffuse) { v->vues[brillantes++] = *e; continue; }          /* à la fin, par taille */
        for (k = 0; k < 3; k++) { float l = e->F * col[k] * 4096.0f; I[k] = l > 32767.0f ? 32767 : (long)l; }
        sx = e->x + 15.5f; sy = e->y + 15.5f;                                /* positif : la marge est de 9 */
        ix = (int)sx; iy = (int)sy; fx = (int)((sx - (float)ix) * 255.0f); fy = (int)((sy - (float)iy) * 255.0f); ix -= 16; iy -= 16;
        v3_point(v, ix, iy, I, (256 - fx) * (256 - fy) - 1); v3_point(v, ix + 1, iy, I, fx * (256 - fy));
        v3_point(v, ix, iy + 1, I, (256 - fx) * fy); v3_point(v, ix + 1, iy + 1, I, fx * fy);
    }
    v3_vider(v);
    if (v->gaz && c->nneb) { double t0 = pf_secondes(); v3_nebules(v, r, c, cam); v->t_gaz = pf_secondes() - t0; if (x->setInt) x->setInt(x, 110, 1); }
    if (!brillantes) return;
    if (x->setInt) { x->setInt(x, 11, 1); x->setInt(x, 12, 1); }             /* filtre ; texture x couleur */
    for (niveau = 0; niveau < V3_HALOS; niveau++) for (i = 0; i < brillantes; i++) {
        const EtoileVue *e = &v->vues[i];
        const float *col = c->lut[e->couleur];
        float F = e->F > 4096.0f ? 4096.0f : e->F, pic, R, m = 1.0f, kd[3];
        int l = (int)(m_log2(F * 2.0f) * 0.5f + 0.5f);
        QAVTexture w[4];
        const QAVTexture *p[4];
        if (l > V3_HALOS - 1) l = V3_HALOS - 1;
        if (l != niveau) continue;
        pic = v3_pic(v, F); R = v3_sigma(v, F) * m_sqrt(2.0f * v3_etendue(pic));
        for (k = 0; k < 3; k++) { float q = pic * col[k] * 1024.0f; kd[k] = (float)v->envoi[q > 65535.0f ? 65535 : (int)q]; if (kd[k] > m) m = kd[k]; }
        for (k = 0; k < 4; k++) {
            int d = k == 1 || k == 2, b = k >= 2;
            w[k].x = e->x + (d ? R : -R); w[k].y = e->y + (b ? R : -R); w[k].z = 0.4f; w[k].invW = 1.0f;
            w[k].r = w[k].g = w[k].b = w[k].a = 1.0f; w[k].uOverW = (float)d; w[k].vOverW = (float)!b;
            w[k].kd_r = kd[0] / m; w[k].kd_g = kd[1] / m; w[k].kd_b = kd[2] / m; w[k].ks_r = w[k].ks_g = w[k].ks_b = 0;
            p[k] = &w[k];
        }
        if (dernier != niveau) { v3_texture(v, v->halo[niveau]); dernier = niveau; }
        v3_couper(v, p, 4);
    }
    v3_lot(v);
}
/* r36 : les deux façons d'envoyer les pixels des étoiles, et les deux façons d'envoyer les triangles avec texture : la plus rapide, mesurée ici
   sur le moteur de cette machine (trois images noires chacune). Né du journal d'Alex du 27 déc., Ptolemy-Ports p8, RAVEOGL :
   par OpenGL, un point y coûte 2,8 microsecondes et un triangle 0,2. ms par image : points, carrés ; un par un, par lots. 0 : contexte perdu */
#define V3_ESSAI 9000                  /* pixels d'étoiles ; et cinq fois moins de triangles avec texture */
static int v3_mesurer(V3 *v, double ms[4]) {
    QAContexte *x = v->ctx;
    int f, i, k, bon = 1;
    for (f = 0; f < 4 && bon; f++) {
        double t0 = pf_secondes();
        ms[f] = -1.0;
        if (f == 3 && !x->drawVTexture) continue;
        v->carres = f == 1; v->lots = f == 3;
        for (k = 0; k < 3 && bon; k++) {
            x->renderStart(x, 0, 0);
            if (x->setInt) { x->setInt(x, 9, 2); x->setInt(x, 109, 1); x->setInt(x, 110, 1); x->setInt(x, 11, 1); x->setInt(x, 12, 1); }
            if (f < 2) {
                v->npoints = v->envoyes = 0;
                for (i = 0; i < V3_ESSAI; i++) {
                    QAVGouraud *p;
                    if (v->npoints > V3_PAQUET - 6) v3_vider(v);
                    p = &v->points[v->npoints++];
                    p->x = (float)(i * 97 % v->W) + 0.5f; p->y = (float)(i * 31 % v->H) + 0.5f; p->z = 0.5f; p->invW = 1.0f; p->r = p->g = p->b = 0; p->a = 1.0f;
                    if (f) v3_en_carre(v);
                }
                v3_vider(v);
            } else {
                QAVTexture w[3];
                int j;
                v->nlot = 0; v3_texture(v, v->ciel[0]);
                for (i = 0; i < V3_ESSAI / 5; i++) {
                    for (j = 0; j < 3; j++) {
                        w[j].x = (float)(i * 97 % (v->W - 40)) + (j == 1 ? 32.0f : 0); w[j].y = (float)(i * 31 % (v->H - 40)) + (j == 2 ? 32.0f : 0); w[j].z = 0.5f; w[j].invW = 1.0f;
                        w[j].r = w[j].g = w[j].b = w[j].a = 1.0f; w[j].uOverW = j == 1 ? 0.9f : 0.1f; w[j].vOverW = j == 2 ? 0.9f : 0.1f;
                        w[j].kd_r = w[j].kd_g = w[j].kd_b = w[j].ks_r = w[j].ks_g = w[j].ks_b = 0;
                    }
                    v3_tri(v, &w[0], &w[1], &w[2]);
                }
                v3_lot(v);
            }
            if (x->renderEnd(x, 0) != 0) bon = 0;
        }
        ms[f] = (pf_secondes() - t0) * 1000.0 / 3.0;
    }
    v->carres = ms[1] < 0.9 * ms[0]; v->lots = ms[3] >= 0 && ms[3] < 0.9 * ms[2];
    v->npoints = v->envoyes = v->nlot = 0;
    return bon;
}
static int v3_image(V3 *v, Rendu *r, const Ciel *c, const Camera *cam, Temps *t) {
    double t0, t1;
    long n = anim_liste(r, c, cam, v->vues, V3_ETOILES, t);
    t0 = pf_secondes();
    v->ctx->renderStart(v->ctx, 0, 0);
    v3_ciel(v, r, cam);
    v3_fond(v, r, c, cam);
    t1 = pf_secondes(); t->ciel = t1 - t0;
    v3_etoiles(v, r, c, cam, n);
    t0 = pf_secondes(); t->etoiles += t0 - t1 - v->t_gaz; t->ciel += v->t_gaz;
    if (v->ctx->renderEnd(v->ctx, 0) != 0) return 0;
    t->ecran = pf_secondes() - t0;
    return 1;
}
