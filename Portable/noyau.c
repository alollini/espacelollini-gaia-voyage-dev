/* GaiaVoyage — noyau portable (voir noyau.h). Mêmes formules que le rendu Metal (Rendu.swift, GaiaVoyage.metal),
   simplifiées pour un rendu sur processeur : étoiles faibles en un point réparti sur 4 pixels, étoiles brillantes
   en tache (cœur et deux halos), lueur des étoiles non lues par feuille, Voie lactée (carte), courbe « film ». */
#include "noyau.h"
#include "maths.h"
#include "plateforme.h"

/* ------------------------------------------------------------------ lecture petit-boutiste, octet par octet */
static u32 lu32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u16 lu16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static float lf32(const u8 *p) { union { u32 u; float f; } v; v.u = lu32(p); return v.f; }

int ciel_ouvrir(Ciel *c, u8 *b, long n) {
    u32 o_lut, o_f, o_e, o_c, i;
    c->f = 0; c->bloc = b; c->taille = n; c->b = 0; c->nb = 0; c->monde = 0; c->neb = 0; c->nneb = 0;
    if (n < 64 || b[0] != 'G' || b[1] != 'V' || b[2] != 'P' || b[3] != 'T') return 1;    /* pas GaiaPetit.bin */
    if (lu32(b + 4) != 1) return 2;                                                       /* autre version */
    c->nf = lu32(b + 8); c->ne = lu32(b + 12); c->K = lu32(b + 16);
    o_lut = lu32(b + 20); o_f = lu32(b + 24); o_e = lu32(b + 28); o_c = lu32(b + 32);
    c->cw = lu16(b + 36); c->ch = lu16(b + 38);
    if ((long)o_lut + 3072 > n || (long)o_f + (long)c->nf * 48 > n || (long)o_e + (long)c->ne * 8 > n
        || (long)o_c + (long)c->cw * c->ch * 3 > n || (o_e & 7u) != 0) return 3;           /* fichier tronqué */
    for (i = 0; i < 256; i++) {
        c->lut[i][0] = lf32(b + o_lut + 12 * i); c->lut[i][1] = lf32(b + o_lut + 12 * i + 4);
        c->lut[i][2] = lf32(b + o_lut + 12 * i + 8);
    }
    c->f = (Feuille *)pf_alloc(sizeof(Feuille) * c->nf);
    if (!c->f) return 4;
    for (i = 0; i < c->nf; i++) {
        const u8 *p = b + o_f + 48 * i;
        Feuille *f = &c->f[i];
        f->c[0] = lf32(p); f->c[1] = lf32(p + 4); f->c[2] = lf32(p + 8); f->h = lf32(p + 12);
        f->ce[0] = lf32(p + 16); f->ce[1] = lf32(p + 20); f->ce[2] = lf32(p + 24); f->disp = lf32(p + 28);
        f->debut = lu32(p + 32); f->n = lu16(p + 36); f->drap = lu16(p + 38);
        f->lrest = lf32(p + 40); f->crest = p[44];
    }
    /* étoiles : converties sur place (16 bits petit-boutistes -> ordre du processeur), sans copie */
    c->e = (Etoile *)(b + o_e);
    for (i = 0; i < c->ne; i++) {
        u8 *p = b + o_e + 8 * i;
        s16 x = (s16)lu16(p), y = (s16)lu16(p + 2), z = (s16)lu16(p + 4);
        c->e[i].q[0] = x; c->e[i].q[1] = y; c->e[i].q[2] = z;      /* m et c (octets) restent en place */
    }
    c->carte = b + o_c;
    return 0;
}

void ciel_fermer(Ciel *c) { if (c->monde) return; if (c->f) pf_free(c->f); c->f = 0; }      /* le monde calculé reste jusqu'à la fin */

/* ------------------------------------------------------------------ caméra */
static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void norm3(float v[3]) {
    float l = m_sqrt(dot3(v, v));
    if (l > 1e-20f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}
static void croix3(const float a[3], const float b[3], float o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}

static void camera_base(Camera *cam) {         /* comme Voyage.swift : la Voie lactée reste horizontale */
    static const float nord[3] = { 0.0f, 0.0f, 1.0f };
    croix3(cam->avant, nord, cam->droite);
    if (dot3(cam->droite, cam->droite) < 1e-8f) { cam->droite[0] = 0; cam->droite[1] = -1; cam->droite[2] = 0; }
    norm3(cam->droite);
    croix3(cam->droite, cam->avant, cam->haut);
}

void camera_viser(Camera *cam, const float pos[3], const float cible[3]) {
    int k;
    for (k = 0; k < 3; k++) { cam->pos[k] = pos[k]; cam->avant[k] = cible[k] - pos[k]; }
    norm3(cam->avant);
    camera_base(cam);
}

void camera_direction(Camera *cam, const float pos[3], float l_deg, float b_deg) {
    float l = l_deg * (M_PI_F / 180.0f), b = b_deg * (M_PI_F / 180.0f);
    int k;
    for (k = 0; k < 3; k++) cam->pos[k] = pos[k];
    cam->avant[0] = m_cos(b) * m_cos(l); cam->avant[1] = m_cos(b) * m_sin(l); cam->avant[2] = m_sin(b);
    camera_base(cam);
}

/* ------------------------------------------------------------------ rendu */
/* Réglages de la 0.12 ramenés à la définition de calcul (les tailles en pixels sont réglées pour 1 080 lignes) */
#define SIGMA_COEUR 0.605f
#define HALO1_POIDS 0.040f
#define HALO1_SIGMA 3.6f
#define HALO2_POIDS 0.0060f
#define HALO2_SIGMA 16.8f
#define HALO_LUM 0.35f
#define HALO_REF 3.0f
#define HALO_MAX 8.0f
#define CONTRASTE 1.06f
#define SEUIL 0.001f
#define NIVEAU_LUM 6                   /* luminosité par défaut de l'app (0.10) */
#define GAIN_DIFFUS 100.0f
#define VOIE_LACTEE 25.6f
#define VL_DECALAGE -2.0f
#define VL_COULEUR 0.75f
#define VL_RAYON_PC 10731.0f           /* sphère où la lueur est peinte : 35 000 AL */
#define FMIN_PART 0.02f                /* étoiles lues jusqu'à 2 % du seuil (leur lumière s'additionne) */

int rendu_creer(Rendu *r, const Params *p) {
    int i;
    long n = (long)p->W * p->H;
    float ech = (float)p->H / 1080.0f, var0;
    r->p = *p;
    r->ciel_a = 0; r->ciel_b = 0; r->acc16 = 0; r->ton16 = 0; r->lin_champ = 0.0f;
    r->image_b = 0; r->marque = 0; r->touches = 0; r->images_externes = 0;
    r->acc = (float *)pf_alloc(sizeof(float) * 3 * (p->anim ? 1 : n));   /* animation : pas de tampon flottant */
    r->image = (u32 *)pf_alloc(sizeof(u32) * n);
    r->qw = p->W / 4 + 2; r->qh = p->H / 4 + 2;
    r->quart = (float *)pf_alloc(sizeof(float) * 3 * r->qw * r->qh);
    r->sel_f = (int *)pf_alloc(sizeof(int) * 32768);
    r->sel_n = (int *)pf_alloc(sizeof(int) * 32768);
    r->sel_d = (float *)pf_alloc(sizeof(float) * 32768);
    r->sel_l = (float *)pf_alloc(sizeof(float) * 32768);
    if (!r->acc || !r->image || !r->quart || !r->sel_f || !r->sel_n || !r->sel_d || !r->sel_l) { rendu_detruire(r); return 1; }
    r->focale = (float)p->W * 0.5f / m_tan(p->champ * (M_PI_F / 360.0f));
    /* exposition : une étoile de la magnitude limite donne juste le seuil au centre de sa tache (comme Rendu.swift),
       luminosité 6 (× 1,25^6), puis × ech² : même lumière une fois l'image ramenée à l'écran */
    var0 = SIGMA_COEUR * SIGMA_COEUR + 1.0f / 12.0f;
    r->expo = SEUIL * 2.0f * M_PI_F * var0 / m_exp2(-1.32877124f * p->magLimite) * m_pow(1.25f, (float)NIVEAU_LUM)
              * ech * ech;
    r->seuil = SEUIL;
    r->ajust = 0.0f;
    for (i = 0; i < 256; i++) r->flux10[i] = m_exp2(-1.32877124f * (-14.0f + (float)i * 0.125f));   /* 10^(-0,4 M) */
    for (i = 0; i < 4096; i++) {
        float x = ((float)i + 0.5f) / 512.0f, c = 1.0f - m_exp(-x), e;
        e = c <= 0.0031308f ? 12.92f * c : 1.055f * m_pow(c, 1.0f / 2.4f) - 0.055f;   /* sRGB */
        r->ton[i] = (u8)(e * 255.0f + 0.5f);
    }
    for (i = 0; i < 256; i++) { float v = (float)i / 255.0f; r->decode[i] = v * v * v * v; }
    for (i = 0; i < 1024; i++) r->expt[i] = m_exp(-(float)i / 64.0f);
    r->nsel = 0;
    return 0;
}

void rendu_detruire(Rendu *r) {
    if (r->acc) pf_free(r->acc);
    if (r->image && !r->images_externes) pf_free(r->image);
    if (r->quart) pf_free(r->quart);
    if (r->sel_f) pf_free(r->sel_f);
    if (r->sel_n) pf_free(r->sel_n);
    if (r->sel_d) pf_free(r->sel_d);
    if (r->sel_l) pf_free(r->sel_l);
    if (r->ciel_a) pf_free(r->ciel_a);
    if (r->ciel_b) pf_free(r->ciel_b);
    if (r->acc16) pf_free(r->acc16);
    if (r->ton16) pf_free(r->ton16);
    if (r->image_b && !r->images_externes) pf_free(r->image_b);
    if (r->marque) pf_free(r->marque);
    if (r->touches) pf_free(r->touches);
    r->acc = 0; r->image = 0; r->quart = 0; r->sel_f = 0; r->sel_n = 0; r->sel_d = 0; r->sel_l = 0;
    r->ciel_a = 0; r->ciel_b = 0; r->acc16 = 0; r->ton16 = 0; r->image_b = 0; r->marque = 0; r->touches = 0;
}

/* une étoile faible : sa lumière répartie sur 4 pixels (position au sous-pixel près) */
static void point(Rendu *r, float x, float y, float cr, float cg, float cb) {
    int W = r->p.W, H = r->p.H, ix, iy;
    float fx, fy, w;
    float *a;
    x -= 0.5f; y -= 0.5f;
    ix = (int)m_floor(x); iy = (int)m_floor(y);
    if (ix < -1 || iy < -1 || ix >= W || iy >= H) return;
    fx = x - (float)ix; fy = y - (float)iy;
    if (iy >= 0) {
        a = r->acc + 3 * ((long)iy * W + ix);
        if (ix >= 0) { w = (1 - fx) * (1 - fy); a[0] += cr * w; a[1] += cg * w; a[2] += cb * w; }
        if (ix + 1 < W) { w = fx * (1 - fy); a[3] += cr * w; a[4] += cg * w; a[5] += cb * w; }
    }
    if (iy + 1 < H) {
        a = r->acc + 3 * ((long)(iy + 1) * W + ix);
        if (ix >= 0) { w = (1 - fx) * fy; a[0] += cr * w; a[1] += cg * w; a[2] += cb * w; }
        if (ix + 1 < W) { w = fx * fy; a[3] += cr * w; a[4] += cg * w; a[5] += cb * w; }
    }
}

/* une étoile brillante : cœur gaussien et deux halos (comme evaluer et fsTache dans le shader) */
static void tache(Rendu *r, float x, float y, float F, float M, const float col[3]) {
    float ech = (float)r->p.H / 1080.0f;
    float v[3], w[3], k[3], R = 0.0f, g, l;
    int c, ix0, ix1, iy0, iy1, ix, iy, W = r->p.W, H = r->p.H;
    g = m_exp2(1.32877124f * (HALO_REF - M) * HALO_LUM);
    if (g < 1.0f) g = 1.0f;
    if (g > HALO_MAX) g = HALO_MAX;
    l = m_sqrt(g);
    v[0] = SIGMA_COEUR * SIGMA_COEUR * ech * ech + 1.0f / 12.0f;
    v[1] = HALO1_SIGMA * HALO1_SIGMA * ech * ech * l;
    v[2] = HALO2_SIGMA * HALO2_SIGMA * ech * ech * l;
    w[0] = F * (1.0f - HALO1_POIDS - HALO2_POIDS); w[1] = F * HALO1_POIDS * g; w[2] = F * HALO2_POIDS * g;
    for (c = 0; c < 3; c++) {                        /* rayon où chaque partie retombe sous le quart du seuil */
        float pic = w[c] / (2.0f * M_PI_F * v[c]), rc;
        k[c] = pic;
        if (pic > 0.25f * r->seuil) {
            rc = m_sqrt(2.0f * v[c] * m_log2(pic / (0.25f * r->seuil)) * 0.69314718f);
            if (rc > R) R = rc;
        }
    }
    if (R > 0.25f * (float)H) R = 0.25f * (float)H;
    ix0 = (int)(x - R); ix1 = (int)(x + R) + 1; iy0 = (int)(y - R); iy1 = (int)(y + R) + 1;
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > W) ix1 = W;
    if (iy1 > H) iy1 = H;
    for (iy = iy0; iy < iy1; iy++) {
        float dy = (float)iy + 0.5f - y, dy2 = dy * dy;
        float *a = r->acc + 3 * ((long)iy * W + ix0);
        for (ix = ix0; ix < ix1; ix++, a += 3) {
            float dx = (float)ix + 0.5f - x, r2 = dx * dx + dy2, I = 0.0f, t;
            for (c = 0; c < 3; c++) {
                t = r2 / (2.0f * v[c]) * 64.0f;
                if (t < 1023.0f) I += k[c] * r->expt[(int)t];
            }
            a[0] += col[0] * I; a[1] += col[1] * I; a[2] += col[2] * I;
        }
    }
}

/* lueur des étoiles d'une feuille qu'on ne lit pas : une tache floue (dispersion de la feuille), dessinée dans un
   tampon au quart de la définition (16 fois moins de pixels ; elle est floue de toute façon), agrandi à la fin.
   x, y, sig : en pixels du quart ; F : lumière totale, en lumière par pixel de l'image entière */
static void lueur(Rendu *r, float x, float y, float sig, float F, const float col[3]) {
    float v = sig * sig, pic = F / (2.0f * M_PI_F * v * 16.0f), R;
    int ix0, ix1, iy0, iy1, ix, iy, W = r->qw, H = r->qh;
    if (pic < 0.05f * r->seuil) return;
    R = 3.0f * sig;
    ix0 = (int)(x - R); ix1 = (int)(x + R) + 1; iy0 = (int)(y - R); iy1 = (int)(y + R) + 1;
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > W) ix1 = W;
    if (iy1 > H) iy1 = H;
    for (iy = iy0; iy < iy1; iy++) {
        float dy = (float)iy + 0.5f - y;
        float *a = r->quart + 3 * ((long)iy * W + ix0);
        for (ix = ix0; ix < ix1; ix++, a += 3) {
            float dx = (float)ix + 0.5f - x, t = (dx * dx + dy * dy) / (2.0f * v) * 64.0f, I;
            if (t >= 1023.0f) continue;
            I = pic * r->expt[(int)t];
            a[0] += col[0] * I; a[1] += col[1] * I; a[2] += col[2] * I;
        }
    }
}

/* Voie lactée : calculée dans le tampon au quart de la définition (la carte n'a pas plus de détail : 2,8 points
   par degré ; 16 fois moins de pixels), puis agrandie avec les lueurs. Direction de chaque coin de case (4 × 4
   pixels du quart) -> position dans la carte, interpolée dans la case (asin et atan2 seulement aux coins) ;
   parallaxe : la carte est peinte sur une sphère de 35 000 AL autour du Soleil, comme dans l'app */
#define CASE 4
static void carte_coin(const Rendu *r, const Ciel *c, const Camera *cam, float px, float py, float *u, float *v) {
    float d[3], o[3], b, oo, t, q[3], f = r->focale, X = (px - 0.5f * (float)r->p.W) / f, Y = -(py - 0.5f * (float)r->p.H) / f;
    int k;
    for (k = 0; k < 3; k++) d[k] = cam->avant[k] + X * cam->droite[k] + Y * cam->haut[k];
    norm3(d);
    for (k = 0; k < 3; k++) o[k] = cam->pos[k] / VL_RAYON_PC;
    b = dot3(d, o); oo = dot3(o, o);
    t = -b + m_sqrt(b * b - oo + 1.0f > 0.0f ? b * b - oo + 1.0f : 0.0f);
    for (k = 0; k < 3; k++) q[k] = o[k] + t * d[k];
    norm3(q);
    *u = (0.5f - m_atan2(q[1], q[0]) * (1.0f / (2.0f * M_PI_F))) * (float)c->cw;
    *v = (0.5f - m_asin(q[2]) * (1.0f / M_PI_F)) * (float)c->ch;
}

static void voie_lactee(Rendu *r, const Ciel *c, const Camera *cam) {
    int W = r->qw, H = r->qh, bx, by, i, j;
    const float S = 4.0f, O = -4.0f;                /* pixel du quart -> pixel de l'image : X = x × 4 - 4 */
    float K = 0.4f * (180.0f / (M_PI_F * r->focale)) * (180.0f / (M_PI_F * r->focale)) * r->expo * VOIE_LACTEE
              * m_pow(1.25f, VL_DECALAGE);              /* lumière par pixel de l'image entière */
    float lin[256];
    for (i = 0; i < 256; i++) lin[i] = K * r->decode[i];
    for (by = 0; by < H; by += CASE) {
        for (bx = 0; bx < W; bx += CASE) {
            float u00, v00, u10, v10, u01, v01, u11, v11, cw = (float)c->cw;
            int nx = W - bx < CASE ? W - bx : CASE, ny = H - by < CASE ? H - by : CASE;
            carte_coin(r, c, cam, bx * S + O, by * S + O, &u00, &v00);
            carte_coin(r, c, cam, (bx + CASE) * S + O, by * S + O, &u10, &v10);
            carte_coin(r, c, cam, bx * S + O, (by + CASE) * S + O, &u01, &v01);
            carte_coin(r, c, cam, (bx + CASE) * S + O, (by + CASE) * S + O, &u11, &v11);
            /* la carte fait le tour : coins ramenés du même côté que le premier */
            if (u10 - u00 > 0.5f * cw) u10 -= cw; else if (u00 - u10 > 0.5f * cw) u10 += cw;
            if (u01 - u00 > 0.5f * cw) u01 -= cw; else if (u00 - u01 > 0.5f * cw) u01 += cw;
            if (u11 - u00 > 0.5f * cw) u11 -= cw; else if (u00 - u11 > 0.5f * cw) u11 += cw;
            for (j = 0; j < ny; j++) {
                float fy = ((float)j + 0.5f) / CASE;
                float ua = u00 + (u01 - u00) * fy, va = v00 + (v01 - v00) * fy;
                float ub = u10 + (u11 - u10) * fy, vb = v10 + (v11 - v10) * fy;
                float *a = r->quart + 3 * ((long)(by + j) * W + bx);
                for (i = 0; i < nx; i++, a += 3) {
                    /* bilinéaire : 4 points de la carte (lumière décodée, puis mélangée) */
                    float fx = ((float)i + 0.5f) / CASE, uu = ua + (ub - ua) * fx - 0.5f, vv = va + (vb - va) * fx - 0.5f;
                    int iu = (int)m_floor(uu), iv = (int)m_floor(vv), iu1, iv1;
                    float gu = uu - (float)iu, gv = vv - (float)iv, w00, w10, w01, w11;
                    const u8 *t00, *t10, *t01, *t11;
                    float cr, cg, cb, lum;
                    iu %= c->cw; if (iu < 0) iu += c->cw;
                    iu1 = iu + 1 == c->cw ? 0 : iu + 1;
                    if (iv < 0) { iv = 0; gv = 0.0f; }
                    iv1 = iv + 1 < c->ch ? iv + 1 : iv;
                    t00 = c->carte + 3 * ((long)iv * c->cw + iu); t10 = c->carte + 3 * ((long)iv * c->cw + iu1);
                    t01 = c->carte + 3 * ((long)iv1 * c->cw + iu); t11 = c->carte + 3 * ((long)iv1 * c->cw + iu1);
                    w00 = (1 - gu) * (1 - gv); w10 = gu * (1 - gv); w01 = (1 - gu) * gv; w11 = gu * gv;
                    cr = lin[t00[0]] * w00 + lin[t10[0]] * w10 + lin[t01[0]] * w01 + lin[t11[0]] * w11;
                    cg = lin[t00[1]] * w00 + lin[t10[1]] * w10 + lin[t01[1]] * w01 + lin[t11[1]] * w11;
                    cb = lin[t00[2]] * w00 + lin[t10[2]] * w10 + lin[t01[2]] * w01 + lin[t11[2]] * w11;
                    lum = 0.2126f * cr + 0.7152f * cg + 0.0722f * cb;       /* couleurs atténuées, comme l'app */
                    a[0] += lum + VL_COULEUR * (cr - lum); a[1] += lum + VL_COULEUR * (cg - lum);
                    a[2] += lum + VL_COULEUR * (cb - lum);
                }
            }
        }
    }
}

/* nombre d'étoiles d'une feuille plus brillantes que la limite (rangées de la plus brillante à la plus faible) */
static int compter(const Ciel *c, const Feuille *f, int K, int mlim) {
    int n = f->n < K ? f->n : K, k = 0;
    const Etoile *e = c->e + f->debut;
    while (k < n && (int)e[k].m < mlim) k++;
    return k;
}

/* étoiles à lire dans chaque feuille retenue, pour un décalage de magnitude donné ; leur total */
static long compter_tout(Rendu *r, const Ciel *c, float aj) {
    float M0 = -2.5f * m_log10(FMIN_PART * r->seuil / (100.0f * r->expo)) + aj;
    long total = 0;
    int i;
    for (i = 0; i < r->nsel; i++) {
        const Feuille *fe = &c->f[r->sel_f[i]];
        float Ml = M0 + r->sel_l[i];                 /* 0.14 : -5 log10(d), +5 pour les diffuses (gain 100) */
        int ml = (int)((Ml + 14.0f) * 8.0f);
        r->sel_n[i] = ml <= 0 ? 0 : compter(c, fe, r->p.K, ml > 256 ? 256 : ml);
        total += r->sel_n[i];
    }
    return total;
}

/* feuilles dans le champ, distance la plus courte ; puis la limite de magnitude qui tient le budget ; étoiles lues.
   r38 : une feuille (ou une branche entière) n'est plus retenue si même son étoile la plus vive est au-delà de la limite de l'image d'avant,
   relevée de 1,5 magnitude : une machine lente en retenait 5 400 pour lire 3 000 étoiles. Le test se fait sur le carré de la distance, sans
   racine ni logarithme. L'image est la même ; la limite remonte seulement de 1,5 magnitude au plus par image. Avec les lueurs, toutes comptent. */
#define COUPE 1.5f
static long choisir(Rendu *r, const Ciel *c, const Camera *cam) {
    static float loin[257];                          /* à quelle distance l'étoile de code m passe une limite nulle : 10^((14 - m / 8) / 5) */
    int W = r->p.W, H = r->p.H, i, k;
    long total, br = 0;
    float f = r->focale, tx, ty, nx, ny, lo, hi, coupe = r->ajust + COUPE, portee;
    tx = ((float)W * 0.5f + 64.0f) / f; ty = ((float)H * 0.5f + 64.0f) / f;
    nx = m_sqrt(1.0f + tx * tx); ny = m_sqrt(1.0f + ty * ty);
    r->nsel = 0;
    if (loin[0] == 0.0f) for (i = 0; i < 257; i++) loin[i] = m_pow(10.0f, (14.0f - 0.125f * (float)i) * 0.2f);
    if (coupe > 0.0f) coupe = 0.0f;                  /* le décalage n'est jamais positif */
    portee = 1.001f * m_pow(10.0f, 0.2f * (coupe - 2.5f * m_log10(FMIN_PART * r->seuil / (100.0f * r->expo))));
    if (r->p.lueurs) portee = 1e12f;
    for (i = 0; i < (int)c->nf && r->nsel < 32768; i++) {
        const Feuille *fe;
        float v[3], x, y, z, R, d, q;
        while (br < (long)c->nb && c->b[br].debut <= (u32)i) {              /* les branches qui commencent ici, la plus grande d'abord */
            const Branche *b = &c->b[br];
            float w[3], bz, l = portee * loin[b->m] + b->r;
            w[0] = b->c[0] - cam->pos[0]; w[1] = b->c[1] - cam->pos[1]; w[2] = b->c[2] - cam->pos[2];
            bz = dot3(w, cam->avant);
            if (bz < -b->r || dot3(w, w) > l * l || m_abs(dot3(w, cam->droite)) - bz * tx > b->r * nx
                || m_abs(dot3(w, cam->haut)) - bz * ty > b->r * ny) { i = (int)b->fin; br = (long)b->suite; }
            else br++;
        }
        if (i >= (int)c->nf) break;
        fe = &c->f[i]; R = fe->h * 1.7320508f;
        v[0] = fe->c[0] - cam->pos[0]; v[1] = fe->c[1] - cam->pos[1]; v[2] = fe->c[2] - cam->pos[2];
        z = dot3(v, cam->avant);
        if (z < -R) continue;
        q = dot3(v, v);
        if (!r->p.lueurs) {
            if (fe->n == 0) continue;
            d = portee * loin[c->e[fe->debut].m + 1] * (fe->drap ? 10.0f : 1.0f) + R;
            if (q > d * d) continue;
        }
        x = dot3(v, cam->droite); y = dot3(v, cam->haut);
        if (m_abs(x) - z * tx > R * nx || m_abs(y) - z * ty > R * ny) continue;   /* 0.14 : sans division */
        d = m_sqrt(q) - R;
        if (d < 0.001f) d = 0.001f;
        r->sel_f[r->nsel] = i; r->sel_d[r->nsel] = d;
        r->sel_l[r->nsel] = -5.0f * m_log10(d) + (fe->drap ? 5.0f : 0.0f);
        r->nsel++;
    }
    total = compter_tout(r, c, r->ajust);
    if (total > r->p.budget || (r->ajust < 0.0f && total < (long)r->p.budget * 7 / 10)) {
        lo = -24.0f; hi = coupe;
        if (compter_tout(r, c, coupe) <= r->p.budget) lo = coupe;
        else for (k = 0; k < 7; k++) {
            float aj = 0.5f * (lo + hi);
            if (compter_tout(r, c, aj) > r->p.budget) hi = aj; else lo = aj;
        }
        r->ajust = lo;
        total = compter_tout(r, c, lo);
    }
    return total;
}

void rendu_image(Rendu *r, const Ciel *c, const Camera *cam, Temps *tm) {
    int W = r->p.W, H = r->p.H, i, k;
    long n = (long)W * H, total;
    float f = r->focale, marge = 4.0f, tx, ty, nx, ny, Fmin = FMIN_PART * r->seuil;
    double t0 = pf_secondes(), t1, t2, t3, t4;
    float lo, hi;
    /* ---- 1. feuilles dans le champ, distance la plus courte ; puis la limite de magnitude qui tient le budget */
    tx = ((float)W * 0.5f + 64.0f) / f; ty = ((float)H * 0.5f + 64.0f) / f;
    nx = m_sqrt(1.0f + tx * tx); ny = m_sqrt(1.0f + ty * ty);
    r->nsel = 0;
    for (i = 0; i < (int)c->nf && r->nsel < 32768; i++) {
        const Feuille *fe = &c->f[i];
        float v[3], x, y, z, R = fe->h * 1.7320508f, d;
        v[0] = fe->c[0] - cam->pos[0]; v[1] = fe->c[1] - cam->pos[1]; v[2] = fe->c[2] - cam->pos[2];
        z = dot3(v, cam->avant);
        if (z < -R) continue;
        x = dot3(v, cam->droite); y = dot3(v, cam->haut);
        if (m_abs(x) - z * tx > R * nx || m_abs(y) - z * ty > R * ny) continue;   /* 0.14 : sans division */
        d = m_sqrt(dot3(v, v)) - R;
        if (d < 0.001f) d = 0.001f;
        r->sel_f[r->nsel] = i; r->sel_d[r->nsel] = d;
        r->sel_l[r->nsel] = -5.0f * m_log10(d) + (fe->drap ? 5.0f : 0.0f);
        r->nsel++;
    }
    /* limite : M < M0 - 5 log10(d / 10) + ajust, où M0 donne le flux Fmin ; ajust (≤ 0) relevé tant que le
       budget n'est pas tenu (dichotomie en 7 pas, seulement quand la valeur de l'image précédente ne va plus) */
    total = compter_tout(r, c, r->ajust);
    if (total > r->p.budget || (r->ajust < 0.0f && total < (long)r->p.budget * 7 / 10)) {
        lo = -24.0f; hi = 0.0f;
        if (compter_tout(r, c, 0.0f) <= r->p.budget) lo = 0.0f;
        else for (k = 0; k < 7; k++) {
            float aj = 0.5f * (lo + hi);
            if (compter_tout(r, c, aj) > r->p.budget) hi = aj; else lo = aj;
        }
        r->ajust = lo;
        total = compter_tout(r, c, lo);
    }
    for (i = 0; i < 3 * n; i++) r->acc[i] = 0.0f;
    t1 = pf_secondes();
    tm->selection = t1 - t0;
    tm->lues = total; tm->dessinees = 0; tm->taches = 0;

    /* ---- 2. étoiles lues : position, lumière, dessin */
    for (i = 0; i < r->nsel; i++) {
        const Feuille *fe = &c->f[r->sel_f[i]];
        const Etoile *e = c->e + fe->debut;
        float s = fe->h * (1.0f / 32767.0f), gain = fe->drap ? GAIN_DIFFUS : 1.0f;
        int m = r->sel_n[i];
        for (k = 0; k < m; k++) {
            float v[3], x, y, z, inv, sx, sy, d2, F;
            const float *col;
            v[0] = fe->c[0] + (float)e[k].q[0] * s - cam->pos[0];
            v[1] = fe->c[1] + (float)e[k].q[1] * s - cam->pos[1];
            v[2] = fe->c[2] + (float)e[k].q[2] * s - cam->pos[2];
            z = dot3(v, cam->avant);
            if (z < 1e-6f) continue;
            x = dot3(v, cam->droite); y = dot3(v, cam->haut);
            inv = f / z; sx = 0.5f * (float)W + x * inv; sy = 0.5f * (float)H - y * inv;
            if (sx < -marge || sy < -marge || sx > (float)W + marge || sy > (float)H + marge) {
                if (sx < -0.25f * W || sy < -0.25f * H || sx > 1.25f * W || sy > 1.25f * H) continue;
            }
            d2 = dot3(v, v);
            F = r->flux10[e[k].m] * 100.0f / d2 * r->expo * gain;
            if (F < Fmin) continue;
            col = c->lut[e[k].c];
            tm->dessinees++;
            if (F < 0.5f || fe->drap) {                    /* faible (moins de 500 fois le seuil) : un point */
                point(r, sx, sy, col[0] * F, col[1] * F, col[2] * F);
            } else {                                       /* brillante : contraste, puis tache */
                float fs = r->seuil * 2.0f * M_PI_F * 0.45f;
                if (F > fs) F *= m_pow(F / fs, CONTRASTE - 1.0f);
                if (F > 3.0e4f) F = 3.0e4f;
                tache(r, sx, sy, F, -14.0f + (float)e[k].m * 0.125f, col);
                tm->taches++;
            }
        }
    }
    t2 = pf_secondes();
    tm->etoiles = t2 - t1;

    /* ---- 3. lueur des étoiles non lues de chaque feuille (au quart de la définition, puis agrandie) */
    {
        long nq = (long)r->qw * r->qh * 3;
        for (i = 0; i < nq; i++) r->quart[i] = 0.0f;
    }
    if (r->p.lueurs) {
        for (i = 0; i < r->nsel; i++) {
            const Feuille *fe = &c->f[r->sel_f[i]];
            const Etoile *e = c->e + fe->debut;
            float L = fe->lrest, v[3], x, y, z, d2, F, sig, sx, sy;
            int m = r->sel_n[i];
            for (k = m; k < fe->n; k++) L += r->flux10[e[k].m];
            if (L <= 0.0f) continue;
            v[0] = fe->ce[0] - cam->pos[0]; v[1] = fe->ce[1] - cam->pos[1]; v[2] = fe->ce[2] - cam->pos[2];
            z = dot3(v, cam->avant);
            if (z < 2.0f * fe->disp) continue;
            x = dot3(v, cam->droite); y = dot3(v, cam->haut);
            d2 = dot3(v, v);
            F = L * 100.0f / d2 * r->expo * (fe->drap ? GAIN_DIFFUS : 1.0f);
            sig = 0.25f * f * fe->disp / z;                   /* en pixels du quart */
            if (sig > 12.0f) sig = 12.0f;
            if (sig < 0.7f) sig = 0.7f;
            sx = 0.25f * (0.5f * (float)W + x * f / z) + 1.0f; sy = 0.25f * (0.5f * (float)H - y * f / z) + 1.0f;
            if (sx < -3 * sig || sy < -3 * sig || sx > r->qw + 3 * sig || sy > r->qh + 3 * sig) continue;
            lueur(r, sx, sy, sig, F, c->lut[fe->crest]);
        }
    }
    t3 = pf_secondes();
    tm->lueurs = t3 - t2;

    /* ---- 4. Voie lactée (au quart), puis le quart (lueurs et ciel) agrandi et ajouté à l'image */
    if (r->p.ciel && c->cw > 0) voie_lactee(r, c, cam);
    if (r->p.ciel || r->p.lueurs) {
        int qx, qy;
        for (qy = 0; qy < H; qy++) {               /* bilinéaire ; le quart a une marge d'un pixel tout autour */
            float gy = ((float)qy + 0.5f) * 0.25f + 0.5f, fy;
            int y0 = (int)gy;
            float *a = r->acc + 3 * (long)qy * W;
            fy = gy - (float)y0;
            for (qx = 0; qx < W; qx++, a += 3) {
                float gx = ((float)qx + 0.5f) * 0.25f + 0.5f, fx;
                int x0 = (int)gx;
                const float *q0 = r->quart + 3 * ((long)y0 * r->qw + x0), *q1 = q0 + 3 * r->qw;
                fx = gx - (float)x0;
                a[0] += (q0[0] * (1 - fx) + q0[3] * fx) * (1 - fy) + (q1[0] * (1 - fx) + q1[3] * fx) * fy;
                a[1] += (q0[1] * (1 - fx) + q0[4] * fx) * (1 - fy) + (q1[1] * (1 - fx) + q1[4] * fx) * fy;
                a[2] += (q0[2] * (1 - fx) + q0[5] * fx) * (1 - fy) + (q1[2] * (1 - fx) + q1[5] * fx) * fy;
            }
        }
    }
    t4 = pf_secondes();
    tm->ciel = t4 - t3;

    /* ---- 5. courbe « film » et sRGB : une table de 4 096 cases */
    for (i = 0; i < n; i++) {
        float *a = r->acc + 3 * i;
        int ir = (int)(a[0] * 512.0f), ig = (int)(a[1] * 512.0f), ib = (int)(a[2] * 512.0f);
        if (ir > 4095) ir = 4095;
        if (ig > 4095) ig = 4095;
        if (ib > 4095) ib = 4095;
        r->image[i] = ((u32)r->ton[ir] << 16) | ((u32)r->ton[ig] << 8) | (u32)r->ton[ib];
    }
    tm->ecran = pf_secondes() - t4;
    tm->total = pf_secondes() - t0;
}

/* ------------------------------------------------------------------ 0.13 : animation en entiers (sonde Mac OS 9)
   Lumière linéaire sur 16 bits (1,0 = 4 096 ; la courbe « film » 1 - e^-x sature bien avant 16). Le fond (Voie
   lactée) est calculé à part, en pleine définition, par morceaux de rangées (anim_ciel), puis échangé : l'image
   d'étoiles n'attend jamais le fond. Courbe de tons : une table de 65 536 cases indexée par la lumière elle-même
   (pas de 1/4 096 : 0,8 niveau sRGB dans les tons sombres ; avant, une table indexée par pas de 1/512 sautait de 6
   niveaux près du noir : d'où les bandes), puis un tramage ordonné 8 × 8 d'un demi-niveau. */
static const u8 BAYER8[64] = {
     0, 32,  8, 40,  2, 34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26, 12, 44,  4, 36, 14, 46,  6, 38, 60, 28, 52, 20, 62, 30, 54, 22,
     3, 35, 11, 43,  1, 33,  9, 41, 51, 19, 59, 27, 49, 17, 57, 25, 15, 47,  7, 39, 13, 45,  5, 37, 63, 31, 55, 23, 61, 29, 53, 21 };

void anim_tons(u16 *ton16) {                          /* lumière (1,0 = 4 096) -> sRGB x 256 */
    long i;
    for (i = 0; i < 65536; i++) {
        float x = (float)i / 4096.0f, cc = 1.0f - m_exp(-x), e;
        long v;
        e = cc <= 0.0031308f ? 12.92f * cc : 1.055f * m_pow(cc, 1.0f / 2.4f) - 0.055f;
        v = (long)(e * 255.0f * 256.0f + 0.5f);
        ton16[i] = (u16)(v > 65280 ? 65280 : (v < 0 ? 0 : v));
    }
}
float anim_gain_carte(const Rendu *r, float f) {      /* lumière de la carte (décodée) -> 1,0 = 4 096 ; selon l'angle solide d'un pixel */
    return 0.4f * (180.0f / (M_PI_F * f)) * (180.0f / (M_PI_F * f)) * r->expo * VOIE_LACTEE * m_pow(1.25f, VL_DECALAGE) * 4096.0f;
}
/* r32 : les étoiles de l'image, sans les dessiner (visuel RAVE) : position dans l'image, éclat, couleur ; rend leur nombre */
long anim_liste(Rendu *r, const Ciel *c, const Camera *cam, EtoileVue *o, long max, Temps *tm) {
    float f = r->focale, W = (float)r->p.W, H = (float)r->p.H, marge = 9.0f, Fmin = FMIN_PART * r->seuil;
    double t0 = pf_secondes();
    long n = 0;
    int i, k;
    tm->lues = choisir(r, c, cam);
    tm->selection = pf_secondes() - t0;
    for (i = 0; i < r->nsel; i++) {
        const Feuille *fe = &c->f[r->sel_f[i]];
        const Etoile *e = c->e + fe->debut;
        float s = fe->h * (1.0f / 32767.0f), gain = fe->drap ? GAIN_DIFFUS : 1.0f;
        int m = r->sel_n[i];
        for (k = 0; k < m && n < max; k++) {
            float v[3], z, inv, F;
            EtoileVue *p = &o[n];
            v[0] = fe->c[0] + (float)e[k].q[0] * s - cam->pos[0];
            v[1] = fe->c[1] + (float)e[k].q[1] * s - cam->pos[1];
            v[2] = fe->c[2] + (float)e[k].q[2] * s - cam->pos[2];
            z = dot3(v, cam->avant);
            if (z < 1e-6f) continue;
            inv = f / z; p->x = 0.5f * W + dot3(v, cam->droite) * inv; p->y = 0.5f * H - dot3(v, cam->haut) * inv;
            if (p->x < -marge || p->y < -marge || p->x > W + marge || p->y > H + marge) continue;
            F = r->flux10[e[k].m] * 100.0f / dot3(v, v) * r->expo * gain;
            if (F < Fmin) continue;
            if (F >= 0.5f && !fe->drap) { float fs = r->seuil * 2.0f * M_PI_F * 0.45f; if (F > fs) F *= m_pow(F / fs, CONTRASTE - 1.0f); }
            p->F = F; p->couleur = e[k].c; p->diffuse = (u8)fe->drap;
            n++;
        }
    }
    tm->dessinees = n; tm->taches = 0; tm->lueurs = tm->ciel = tm->ecran = 0.0;
    tm->etoiles = pf_secondes() - t0 - tm->selection;
    tm->total = pf_secondes() - t0;
    return n;
}

int anim_creer(Rendu *r, u32 *image0, u32 *image1) {
    long np = (long)r->p.W * r->p.H, n, i;
    r->Wh = r->p.W / 2 + 1; r->Hh = r->p.H / 2 + 1;  /* 0.14 : fond à demi-définition */
    n = (long)r->Wh * r->Hh * 3;
    if (image0 && image1) {                            /* la mémoire de l'affichage : pas de recopie à chaque image */
        if (r->image) pf_free(r->image);
        r->image = image0; r->image_b = image1; r->images_externes = 1;
    } else r->image_b = (u32 *)pf_alloc(sizeof(u32) * np);
    r->ciel_a = (u16 *)pf_alloc(sizeof(u16) * n);
    r->ciel_b = (u16 *)pf_alloc(sizeof(u16) * n);
    r->acc16 = (u16 *)pf_alloc(sizeof(u16) * np * 3);
    r->ton16 = (u16 *)pf_alloc(sizeof(u16) * 65536);
    r->marque = (u8 *)pf_alloc(np);
    r->ntouches_max = 262144;
    r->touches = (u32 *)pf_alloc(sizeof(u32) * r->ntouches_max);
    if (!r->image || !r->image_b || !r->ciel_a || !r->ciel_b || !r->acc16 || !r->ton16 || !r->marque || !r->touches) return 1;
    for (i = 0; i < n; i++) { r->ciel_a[i] = 0; r->ciel_b[i] = 0; }
    for (i = 0; i < np; i++) { r->marque[i] = 0; r->image[i] = 0; r->image_b[i] = 0; }
    anim_tons(r->ton16);
    r->lin_champ = 0.0f; r->ntouches = 0; r->image_n = 0;
    return 0;
}

/* l'image suivante (fond neuf, sans étoiles) devient l'image affichée ; l'ancienne recevra le fond d'après */
void anim_echanger(Rendu *r) {
    u16 *t = r->ciel_a; u32 *i = r->image;
    r->ciel_a = r->ciel_b; r->ciel_b = t;
    r->image = r->image_b; r->image_b = i;
    r->ntouches = 0;                                   /* les étoiles dessinées étaient sur l'autre image */
}

/* courbe « film » + sRGB + tramage ordonné d'un pixel (lumière linéaire sur 16 bits) */
static u32 ton_pixel(const Rendu *r, const u16 *a, int x, int y) {
    u32 d = (u32)BAYER8[8 * (y & 7) + (x & 7)] * 4u + 2u;
    u32 rr = ((u32)r->ton16[a[0]] + d) >> 8, gg = ((u32)r->ton16[a[1]] + d) >> 8, bb = ((u32)r->ton16[a[2]] + d) >> 8;
    return (rr << 16) | (gg << 8) | bb;
}

/* direction d'un point de l'image -> position dans la carte (texels), pour une focale donnée */
static void coin_carte(const Ciel *c, const Camera *cam, float f, int W, int H, float px, float py, float *u, float *v) {
    float d[3], o[3], b, oo, t, q[3], X = (px - 0.5f * (float)W) / f, Y = -(py - 0.5f * (float)H) / f;
    int k;
    for (k = 0; k < 3; k++) d[k] = cam->avant[k] + X * cam->droite[k] + Y * cam->haut[k];
    norm3(d);
    for (k = 0; k < 3; k++) o[k] = cam->pos[k] / VL_RAYON_PC;
    b = dot3(d, o); oo = dot3(o, o);
    t = -b + m_sqrt(b * b - oo + 1.0f > 0.0f ? b * b - oo + 1.0f : 0.0f);
    for (k = 0; k < 3; k++) q[k] = o[k] + t * d[k];
    norm3(q);
    *u = (0.5f - m_atan2(q[1], q[0]) * (1.0f / (2.0f * M_PI_F))) * (float)c->cw;
    *v = (0.5f - m_asin(q[2]) * (1.0f / M_PI_F)) * (float)c->ch;
}

static u16 sat16(long v) { return (u16)(v > 65535 ? 65535 : v); }

/* 0.14 : fond d'un pixel (x, y) depuis le fond à demi-définition (point de rang pair : lu ; impair : moyenne des
   voisins) ; même calcul partout (image, contact d'une étoile, effacement) : résultats identiques au bit près */
static void ciel_px(const Rendu *r, const u16 *cb, int x, int y, u16 *o) {
    const u16 *a = cb + 3L * ((long)(y >> 1) * r->Wh + (x >> 1));
    if (!(y & 1)) {
        if (!(x & 1)) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; }
        else { o[0] = (u16)((a[0] + a[3] + 1) >> 1); o[1] = (u16)((a[1] + a[4] + 1) >> 1); o[2] = (u16)((a[2] + a[5] + 1) >> 1); }
    } else {
        const u16 *b = a + 3L * r->Wh;
        if (!(x & 1)) { o[0] = (u16)((a[0] + b[0] + 1) >> 1); o[1] = (u16)((a[1] + b[1] + 1) >> 1); o[2] = (u16)((a[2] + b[2] + 1) >> 1); }
        else {
            o[0] = (u16)((a[0] + a[3] + b[0] + b[3] + 2) >> 2);
            o[1] = (u16)((a[1] + a[4] + b[1] + b[4] + 2) >> 2);
            o[2] = (u16)((a[2] + a[5] + b[2] + b[5] + 2) >> 2);
        }
    }
}

/* Fond de l'image suivante, rangées y0 à y1 (exclue). 0.14 : la carte n'est lue qu'un point sur deux en x et en y
   (rangées paires, colonnes paires ; 4 fois moins de lectures, fond 4 fois plus petit en mémoire), puis chaque
   pixel prend sa valeur par moyenne linéaire et passe par la courbe de tons (tramage à la pleine définition). Coins
   des cases calculés une fois par rangée de cases ; plus de division (modulo) par pixel. */
void anim_ciel(Rendu *r, const Ciel *c, const Camera *cam, float champ, int qualite, int y0, int y1) {
    int W = r->p.W, H = r->p.H, B = qualite ? 8 : 16, LB = qualite ? 3 : 4, by, bx, i, j, nb = (W + B - 1) / B;
    int h0, h1, Wh = r->Wh;
    long cw = c->cw;
    float f = (float)W * 0.5f / m_tan(champ * (M_PI_F / 360.0f));
    long ut[400], vt[400], ub[400], vb[400];          /* coins du haut et du bas d'une rangée de cases (16.16) */
    if (c->cw <= 0 || nb + 1 > 400) return;
    if (champ != r->lin_champ) {                      /* gain par pixel : selon l'angle solide d'un pixel */
        float K = anim_gain_carte(r, f);
        for (i = 0; i < 256; i++) { float x = K * r->decode[i]; r->lin16[i] = (u16)(x > 65535.0f ? 65535.0f : x); }
        r->lin_champ = champ;
    }
    if (y0 < 0) y0 = 0;
    if (y1 > H) y1 = H;
    if (y0 >= y1) return;
    h0 = y0 >> 1; h1 = y1 >> 1;                       /* rangées du fond à demi-définition : h0 à h1 comprise */
    if (h1 > r->Hh - 1) h1 = r->Hh - 1;
    for (by = (2 * h0) - ((2 * h0) % B); by <= 2 * h1; by += B) {
        for (bx = 0; bx <= nb; bx++) {
            float u, v, u2, v2;
            coin_carte(c, cam, f, W, H, (float)(bx * B), (float)by, &u, &v);
            coin_carte(c, cam, f, W, H, (float)(bx * B), (float)(by + B), &u2, &v2);
            if (bx > 0) {                              /* la carte fait le tour : même côté que le coin précédent */
                float up = (float)ut[bx - 1] / 65536.0f, fcw = (float)cw;
                while (u - up > 0.5f * fcw) u -= fcw;
                while (up - u > 0.5f * fcw) u += fcw;
                while (u2 - u > 0.5f * fcw) u2 -= fcw;
                while (u - u2 > 0.5f * fcw) u2 += fcw;
            } else {
                float fcw = (float)cw;
                while (u2 - u > 0.5f * fcw) u2 -= fcw;
                while (u - u2 > 0.5f * fcw) u2 += fcw;
            }
            ut[bx] = (long)(u * 65536.0f); vt[bx] = (long)(v * 65536.0f);
            ub[bx] = (long)(u2 * 65536.0f); vb[bx] = (long)(v2 * 65536.0f);
        }
        for (j = 0; j < B; j += 2) {                  /* rangées paires de la case : une rangée du fond réduit */
            int y = by + j, hx = 0;
            u16 *o;
            if (y < 2 * h0 || y > 2 * h1) continue;
            o = r->ciel_b + 3L * ((long)(y >> 1) * Wh);
            for (bx = 0; bx < nb && hx < Wh; bx++) {
                long ua = ut[bx] + (((ub[bx] - ut[bx]) * j) >> LB), va = vt[bx] + (((vb[bx] - vt[bx]) * j) >> LB);
                long uc = ut[bx + 1] + (((ub[bx + 1] - ut[bx + 1]) * j) >> LB);
                long vc = vt[bx + 1] + (((vb[bx + 1] - vt[bx + 1]) * j) >> LB);
                long du = (uc - ua) >> LB, dv = (vc - va) >> LB, uu = ua + (du >> 1) - 32768, vv = va + (dv >> 1) - 32768;
                int n = bx == nb - 1 ? B / 2 + 1 : B / 2;       /* la dernière case : un point de plus, au bord */
                for (i = 0; i < n && hx < Wh; i++, hx++, uu += 2 * du, vv += 2 * dv, o += 3) {   /* colonnes paires */
                    long iu = uu >> 16, iv = vv >> 16, cr, cg, cb, lum;
                    while (iu >= cw) iu -= cw;
                    while (iu < 0) iu += cw;
                    if (iv < 0) iv = 0;
                    if (iv >= c->ch) iv = c->ch - 1;
                    if (qualite) {                     /* texels mêlés : poids sur 8 bits */
                        long fu = (uu >> 8) & 255, fv = (vv >> 8) & 255, iu1 = iu + 1 == cw ? 0 : iu + 1;
                        long iv1 = iv + 1 < c->ch ? iv + 1 : iv;
                        long w00 = (256 - fu) * (256 - fv) >> 8, w10 = fu * (256 - fv) >> 8;   /* 8 bits : pas de */
                        long w01 = (256 - fu) * fv >> 8, w11 = fu * fv >> 8;                   /* débordement en 32 bits */
                        const u8 *t00 = c->carte + 3 * (iv * cw + iu), *t10 = c->carte + 3 * (iv * cw + iu1);
                        const u8 *t01 = c->carte + 3 * (iv1 * cw + iu), *t11 = c->carte + 3 * (iv1 * cw + iu1);
                        cr = ((long)r->lin16[t00[0]] * w00 + (long)r->lin16[t10[0]] * w10 + (long)r->lin16[t01[0]] * w01 + (long)r->lin16[t11[0]] * w11) >> 8;
                        cg = ((long)r->lin16[t00[1]] * w00 + (long)r->lin16[t10[1]] * w10 + (long)r->lin16[t01[1]] * w01 + (long)r->lin16[t11[1]] * w11) >> 8;
                        cb = ((long)r->lin16[t00[2]] * w00 + (long)r->lin16[t10[2]] * w10 + (long)r->lin16[t01[2]] * w01 + (long)r->lin16[t11[2]] * w11) >> 8;
                    } else {                           /* dégradé : le texel le plus proche */
                        const u8 *t = c->carte + 3 * (iv * cw + iu);
                        cr = r->lin16[t[0]]; cg = r->lin16[t[1]]; cb = r->lin16[t[2]];
                    }
                    lum = (54 * cr + 183 * cg + 19 * cb) >> 8;          /* couleurs atténuées, comme l'app */
                    o[0] = sat16(lum + ((cr - lum) * 192 >> 8));
                    o[1] = sat16(lum + ((cg - lum) * 192 >> 8));
                    o[2] = sat16(lum + ((cb - lum) * 192 >> 8));
                }
            }
        }
    }
    for (j = y0; j < y1; j++) {                       /* les rangées, en tons d'écran, dans l'image suivante */
        u32 *t = r->image_b + (long)j * W;
        u16 v[3];
        for (i = 0; i < W; i++) { ciel_px(r, r->ciel_b, i, j, v); t[i] = ton_pixel(r, v, i, j); }
    }
}

/* pixel (x, y) touché par une étoile : noté une fois par image (pour le refaire, puis le remettre à neuf) ; au premier
   contact, la somme part du fond */
static int toucher(Rendu *r, int x, int y) {
    long p = (long)y * r->p.W + x;
    u16 *a;
    if (r->marque[p] == r->image_n) return 1;
    if (r->ntouches >= r->ntouches_max) return 0;      /* liste pleine : l'étoile n'est pas dessinée */
    r->marque[p] = r->image_n;
    r->touches[r->ntouches++] = ((u32)y << 16) | (u32)x;
    a = r->acc16 + 3 * p;
    ciel_px(r, r->ciel_a, x, y, a);
    return 1;
}

/* étoile faible : 4 pixels, poids sur 8 bits ; I : lumière × 4 096 × 256 par composante.
   r24 : ce sont les pixels touchés qui coûtent (fond à recalculer, tons, effacement à l'image suivante), pas les
   étoiles : une étoile très faible (moins de 2 à 3 niveaux de l'écran) va tout entière dans le pixel le plus proche,
   et un coin dont la part ne se verrait pas n'est pas touché. */
#define P16_UN (long)(0.012f * 4096.0f * 256.0f)
#define P16(dx, dy, poids) do { w = (poids) >> 8; \
        if ((Im * w >> 16) >= 16 && toucher(r, ix + (dx), iy + (dy))) { u16 *a = r->acc16 + 3 * ((long)(iy + (dy)) * W + ix + (dx)); \
            a[0] = sat16(a[0] + (Ir * w >> 16)); a[1] = sat16(a[1] + (Ig * w >> 16)); a[2] = sat16(a[2] + (Ib * w >> 16)); } } while (0)
static void point16(Rendu *r, float x, float y, long Ir, long Ig, long Ib) {
    int W = r->p.W, H = r->p.H, ix, iy;
    long fx, fy, w, Im = Ir > Ig ? Ir : Ig;
    if (Ib > Im) Im = Ib;
    if (Im < P16_UN) {                                 /* très faible : un seul pixel, toute sa lumière */
        ix = (int)m_floor(x); iy = (int)m_floor(y);
        if (ix < 0 || iy < 0 || ix >= W || iy >= H) return;
        if (toucher(r, ix, iy)) {                      /* (sans seuil : ces lumières s'additionnent) */
            u16 *a = r->acc16 + 3 * ((long)iy * W + ix);
            a[0] = sat16(a[0] + (Ir >> 8)); a[1] = sat16(a[1] + (Ig >> 8)); a[2] = sat16(a[2] + (Ib >> 8));
        }
        return;
    }
    x -= 0.5f; y -= 0.5f;
    ix = (int)m_floor(x); iy = (int)m_floor(y);
    if (ix < -1 || iy < -1 || ix >= W || iy >= H) return;
    fx = (long)((x - (float)ix) * 256.0f); fy = (long)((y - (float)iy) * 256.0f);
    if (iy >= 0) {
        if (ix >= 0) P16(0, 0, (256 - fx) * (256 - fy));
        if (ix + 1 < W) P16(1, 0, fx * (256 - fy));
    }
    if (iy + 1 < H) {
        if (ix >= 0) P16(0, 1, (256 - fx) * fy);
        if (ix + 1 < W) P16(1, 1, fx * fy);
    }
}

/* étoile brillante, sans halo : une tache gaussienne précalculée. r24 (demande d'Alex : les sauts de taille se
   voyaient, et de près l'étoile ne grandissait plus) : 16 largeurs au lieu de 3, de 0,5 à 2,9 pixels d'écart-type,
   chacune 12,5 % plus large que la précédente (le saut ne se voit plus) ; la largeur suit l'éclat (F puissance 0,21,
   comme avant en moyenne) jusqu'à F = 4 096 (avant : 64) : de près, l'étoile devient un disque blanc au bord doux.
   La première largeur (0,5) est celle du point de 4 pixels : pas de saut non plus à l'apparition de la tache.
   Plus léger : un pixel dont la part de lumière ne se verrait pas n'est pas touché (avant : 25 pixels toujours). */
#define T16_NIV 16
#define T16_DEMI 8
static void tache16(Rendu *r, float x, float y, float F, const float col[3]) {
    static u8 noyaux[T16_NIV][4][2 * T16_DEMI + 1];     /* largeurs × 4 positions au quart de pixel ; somme 255 */
    static u8 demi[T16_NIV];
    static float seuilF[T16_NIV];                      /* éclat à partir duquel on prend la largeur i */
    static int pret = 0;                               /* hauteur d'image pour laquelle les tables sont faites */
    int W = r->p.W, H = r->p.H, ix, iy, px, py, a, b, lvl, d;
    u32 I[3], Im;
    if (pret != H) {
        float ech = (float)H / 1080.0f, k = ech < 0.75f ? 0.85f : 1.0f, sig = 0.5f;
        int s, q, t;
        for (s = 0; s < T16_NIV; s++, sig *= 1.125f) {
            int n = (int)(2.5f * sig + 0.999f);
            if (n < 2) n = 2;
            if (n > T16_DEMI) n = T16_DEMI;
            demi[s] = (u8)n;
            /* largeur visée : 0,5 × k × (F / 0,5)^0,21 ; on passe à la largeur i à mi-chemin (en rapport) de i - 1 */
            seuilF[s] = s == 0 ? 0.0f : 0.5f * m_pow(sig / (0.5f * k * 1.0607f), 1.0f / 0.21f);
            for (q = 0; q < 4; q++) {
                float g[2 * T16_DEMI + 1], tot = 0.0f, o = ((float)q + 0.5f) / 4.0f - 0.5f;
                int acc = 0;
                for (t = 0; t <= 2 * n; t++) { float e = (float)(t - n) - o; g[t] = m_exp(-0.5f * e * e / (sig * sig)); tot += g[t]; }
                for (t = 0; t <= 2 * n; t++) { noyaux[s][q][t] = (u8)(g[t] / tot * 255.0f + 0.5f); acc += noyaux[s][q][t]; }
                noyaux[s][q][n] = (u8)(noyaux[s][q][n] + (255 - acc));   /* somme exacte 255 */
            }
        }
        pret = H;
    }
    if (F > 4096.0f) F = 4096.0f;
    for (lvl = 0; lvl + 1 < T16_NIV && F >= seuilF[lvl + 1]; lvl++) { }
    d = demi[lvl];
    I[0] = (u32)(F * col[0] * 4096.0f); I[1] = (u32)(F * col[1] * 4096.0f); I[2] = (u32)(F * col[2] * 4096.0f);
    Im = I[0] > I[1] ? I[0] : I[1]; if (I[2] > Im) Im = I[2];
    I[0] >>= 8; I[1] >>= 8; I[2] >>= 8; Im >>= 8;
    if (I[0] > 65535u) I[0] = 65535u;                  /* × poids (<= 65 025) : tient sur 32 bits */
    if (I[1] > 65535u) I[1] = 65535u;
    if (I[2] > 65535u) I[2] = 65535u;
    if (Im > 65535u) Im = 65535u;
    x -= 0.5f; y -= 0.5f;
    ix = (int)m_floor(x); iy = (int)m_floor(y);
    px = (int)((x - (float)ix) * 4.0f); py = (int)((y - (float)iy) * 4.0f);
    if (px > 3) px = 3;
    if (py > 3) py = 3;
    for (b = 0; b <= 2 * d; b++) {
        int yy = iy - d + b;
        u32 wy = noyaux[lvl][py][b];
        if (yy < 0 || yy >= H || wy == 0) continue;
        for (a = 0; a <= 2 * d; a++) {
            int xx = ix - d + a;
            u32 w = wy * noyaux[lvl][px][a], v;       /* sur 16 bits */
            u16 *o;
            if (xx < 0 || xx >= W || (Im * w >> 8) < 16u) continue;                          /* part invisible */
            if ((a - d) * (a - d) + (b - d) * (b - d) > d * d + d) continue;                 /* r32 : un rond, les plus vives étaient carrées */
            if (!toucher(r, xx, yy)) continue;
            o = r->acc16 + 3 * ((long)yy * W + xx);
            v = o[0] + (I[0] * w >> 8); o[0] = (u16)(v > 65535u ? 65535u : v);
            v = o[1] + (I[1] * w >> 8); o[1] = (u16)(v > 65535u ? 65535u : v);
            v = o[2] + (I[2] * w >> 8); o[2] = (u16)(v > 65535u ? 65535u : v);
        }
    }
}

void anim_image(Rendu *r, const Ciel *c, const Camera *cam, Temps *tm) {
    int W = r->p.W, H = r->p.H, i, k;
    long np = (long)W * H, total, j;
    float f = r->focale, marge = 9.0f, Fmin = FMIN_PART * r->seuil;   /* r24 : taches jusqu'à 8 px de rayon */
    double t0 = pf_secondes(), t1, t2, t3;
    total = choisir(r, c, cam);
    t1 = pf_secondes();
    tm->selection = t1 - t0;
    tm->lues = total; tm->dessinees = 0; tm->taches = 0;
    /* les étoiles de l'image précédente effacées : leurs pixels reprennent le fond (même calcul que anim_ciel) */
    for (j = 0; j < r->ntouches; j++) {
        int x = (int)(r->touches[j] & 0xFFFF), y = (int)(r->touches[j] >> 16);
        long p = (long)y * W + x;
        u16 v[3];
        ciel_px(r, r->ciel_a, x, y, v);
        r->image[p] = ton_pixel(r, v, x, y);
    }
    r->ntouches = 0;
    r->image_n++;
    if (r->image_n == 0) { for (j = 0; j < np; j++) r->marque[j] = 0; r->image_n = 1; }
    for (i = 0; i < r->nsel; i++) {
        const Feuille *fe = &c->f[r->sel_f[i]];
        const Etoile *e = c->e + fe->debut;
        float s = fe->h * (1.0f / 32767.0f), gain = fe->drap ? GAIN_DIFFUS : 1.0f;
        int m = r->sel_n[i];
        for (k = 0; k < m; k++) {
            float v[3], xx, yy, z, inv, sx, sy, d2, F;
            const float *col;
            v[0] = fe->c[0] + (float)e[k].q[0] * s - cam->pos[0];
            v[1] = fe->c[1] + (float)e[k].q[1] * s - cam->pos[1];
            v[2] = fe->c[2] + (float)e[k].q[2] * s - cam->pos[2];
            z = dot3(v, cam->avant);
            if (z < 1e-6f) continue;
            xx = dot3(v, cam->droite); yy = dot3(v, cam->haut);
            inv = f / z; sx = 0.5f * (float)W + xx * inv; sy = 0.5f * (float)H - yy * inv;
            if (sx < -marge || sy < -marge || sx > (float)W + marge || sy > (float)H + marge) continue;
            d2 = dot3(v, v);
            F = r->flux10[e[k].m] * 100.0f / d2 * r->expo * gain;
            if (F < Fmin) continue;
            col = c->lut[e[k].c];
            tm->dessinees++;
            if (F < 0.5f || fe->drap) {
                float F2 = F * 4096.0f * 256.0f;
                point16(r, sx, sy, (long)(F2 * col[0]), (long)(F2 * col[1]), (long)(F2 * col[2]));
            } else {
                float fs = r->seuil * 2.0f * M_PI_F * 0.45f;
                if (F > fs) F *= m_pow(F / fs, CONTRASTE - 1.0f);
                tache16(r, sx, sy, F, col);
                tm->taches++;
            }
        }
    }
    t2 = pf_secondes();
    tm->etoiles = t2 - t1;
    tm->lueurs = 0.0;
    tm->ciel = 0.0;                                    /* compté à part (anim_ciel, par morceaux) */
    for (j = 0; j < r->ntouches; j++) {                /* courbe de tons sur les seuls pixels touchés */
        int x = (int)(r->touches[j] & 0xFFFF), y = (int)(r->touches[j] >> 16);
        long p = (long)y * W + x;
        r->image[p] = ton_pixel(r, r->acc16 + 3 * p, x, y);
    }
    t3 = pf_secondes();
    tm->ecran = t3 - t2;
    tm->total = t3 - t0;
}

/* ------------------------------------------------------------------ texte */
void t_init(Texte *t, long cap) {
    t->b = (char *)pf_alloc((unsigned long)cap); t->n = 0; t->cap = t->b ? cap : 0;
    if (t->b) t->b[0] = 0;
}
void t_ajout(Texte *t, const char *s) {
    while (*s) {
        if (t->n + 2 >= t->cap) {                   /* agrandir (double) */
            long nc = t->cap * 2 + 256;
            char *nb = (char *)pf_alloc((unsigned long)nc);
            long i;
            if (!nb) return;
            for (i = 0; i < t->n; i++) nb[i] = t->b[i];
            if (t->b) pf_free(t->b);
            t->b = nb; t->cap = nc;
        }
        t->b[t->n++] = *s++;
    }
    t->b[t->n] = 0;
}
void t_entier(Texte *t, long v) {
    char s[24];
    int i = 22;
    int neg = v < 0;
    unsigned long u = neg ? (unsigned long)(-v) : (unsigned long)v;
    s[23] = 0;
    do { s[i--] = (char)('0' + (int)(u % 10)); u /= 10; } while (u && i > 0);
    if (neg) s[i--] = '-';
    t_ajout(t, s + i + 1);
}
void t_reel(Texte *t, double v, int d) {
    double p = 1.0;
    long e, f;
    int k;
    char s[16];
    if (v != v) { t_ajout(t, "?"); return; }       /* pas un nombre */
    if (v < 0) { t_ajout(t, "-"); v = -v; }
    for (k = 0; k < d; k++) p *= 10.0;
    if (v > 2.0e9) { t_ajout(t, ">2e9"); return; }
    e = (long)v;
    f = (long)((v - (double)e) * p + 0.5);
    if ((double)f >= p) { e += 1; f = 0; }
    t_entier(t, e);
    if (d > 0) {
        t_ajout(t, ",");                           /* virgule décimale : journal en français */
        for (k = d - 1; k >= 0; k--) { s[k] = (char)('0' + (int)(f % 10)); f /= 10; }
        s[d] = 0;
        t_ajout(t, s);
    }
}
void t_ligne(Texte *t, const char *s) { t_ajout(t, s); t_ajout(t, "\n"); }
