/* Gaia r32 — le visuel par une carte 3D (RAVE) : la part sans Mac OS (essayée sous Linux : Outils/essai_visuel_rave.c).
   Le ciel : la carte du monde en 8 textures de 256 x 256, sur une sphère de 35 000 AL autour du Soleil (la parallaxe du noyau).
   Les étoiles : triées par le noyau (branches), envoyées par paquets de points qui ajoutent leur lumière ; chacune sur ses 4
   pixels, comme le rendu par le processeur. Les brillantes : un carré avec une tache douce, dont la largeur suit l'éclat.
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
    void *drawVTexture, *drawBitmap;
    void (*renderStart)(const QAContexte *, const void *, const QAContexte *);
    long (*renderEnd)(const QAContexte *, const void *);
};
#define V3_TUILE 256
#define V3_TUILES 8                    /* 4 x 2 */
#define V3_PAS 8                       /* une tuile : 8 x 8 carrés de 11,25 degrés */
#define V3_HALOS 8
#define V3_COTE 32                     /* texture d'une tache */
#define V3_PAQUET 2048
#define V3_ETOILES 60000L
#define V3_RAYON 10731.0f              /* pc : la même que le noyau */

typedef struct {
    QAContexte *ctx;
    void *ciel[V3_TUILES], *halo[V3_HALOS];
    int W, H;
    u16 *ton, *envoi;                  /* lumière -> ton d'écran (65 280 = 255) ; lumière -> ton envoyé à la carte (v3_eclat) */
    float gain[V3_TUILES];             /* tuile sombre : ses tons multipliés d'autant dans la texture, rendus par la couleur du dessin */
    EtoileVue *vues;
    QAVGouraud *points;
    long npoints, envoyes;             /* sommets de l'image */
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

/* ---- triangles avec texture, coupés au bord de l'image (interpolation juste : x, y, 1/w, u/w, v/w sont affines à l'écran) */
static void v3_couper(const V3 *v, const QAVTexture *t[], int n) {
    QAVTexture tampon[2][12];
    int cote, i, m = n, dedans = 1;
    const float W = (float)v->W, H = (float)v->H;
    for (i = 0; i < n; i++) if (t[i]->x < 0 || t[i]->y < 0 || t[i]->x > W || t[i]->y > H) dedans = 0;
    if (dedans) { for (i = 1; i + 1 < n; i++) v->ctx->drawTriTexture(v->ctx, t[0], t[i], t[i + 1], 0); return; }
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
    for (i = 1; i + 1 < m; i++) v->ctx->drawTriTexture(v->ctx, &tampon[0][0], &tampon[0][i], &tampon[0][i + 1], 0);
}
static void v3_preparer(V3 *v, const Rendu *r) {   /* après ctx, W, H, ton */
    float K = anim_gain_carte(r, r->focale);
    int i, j;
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
            if (!pose) { c->setPtr(c, 13, v->ciel[t]); pose = 1; }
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
    if (v->npoints) v->ctx->drawVGouraud(v->ctx, (unsigned long)v->npoints, 0 /* kQAVertexMode_Point */, v->points, 0);
    v->envoyes += v->npoints;
    v->npoints = 0;
}
static void v3_point(V3 *v, int x, int y, const long I[3], int poids) {      /* lumière x poids / 65 536 */
    QAVGouraud *p;
    const u16 *f;
    long l[3];
    int k, vu = 0;
    if (x < 0 || y < 0 || x >= v->W || y >= v->H) return;
    f = v->fond[(y >> 5 > 63 ? 63 : y >> 5) * v->fw + (x >> 5 >= v->fw ? v->fw - 1 : x >> 5)];
    for (k = 0; k < 3; k++) { l[k] = f[k] + ((I[k] * poids) >> 16); if (v->ton[l[k]] - v->ton[f[k]] >= 512) vu = 1; }
    if (!vu) return;                                                         /* moins de 2 niveaux sur 255 : ne se verrait pas */
    if (v->npoints == V3_PAQUET) v3_vider(v);
    p = &v->points[v->npoints++];
    p->x = (float)x + 0.5f; p->y = (float)y + 0.5f; p->z = 0.5f; p->invW = 1.0f;
    p->r = (float)(v->envoi[l[0]] - v->envoi[f[0]]) * (1.0f / 65280.0f); p->g = (float)(v->envoi[l[1]] - v->envoi[f[1]]) * (1.0f / 65280.0f);
    p->b = (float)(v->envoi[l[2]] - v->envoi[f[2]]) * (1.0f / 65280.0f); p->a = 1.0f;
}
static void v3_etoiles(V3 *v, const Ciel *c, long n) {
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
        if (dernier != niveau) { x->setPtr(x, 13, v->halo[niveau]); dernier = niveau; }
        v3_couper(v, p, 4);
    }
}
static int v3_image(V3 *v, Rendu *r, const Ciel *c, const Camera *cam, Temps *t) {
    double t0, t1;
    long n = anim_liste(r, c, cam, v->vues, V3_ETOILES, t);
    t0 = pf_secondes();
    v->ctx->renderStart(v->ctx, 0, 0);
    v3_ciel(v, r, cam);
    v3_fond(v, r, c, cam);
    t1 = pf_secondes(); t->ciel = t1 - t0;
    v3_etoiles(v, c, n);
    t0 = pf_secondes(); t->etoiles += t0 - t1;
    if (v->ctx->renderEnd(v->ctx, 0) != 0) return 0;
    t->ecran = pf_secondes() - t0;
    return 1;
}
