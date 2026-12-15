/* GaiaVoyage (Windows, Linux) — catalogue ciel.bin (version 5) et nébuleuses (nebuleuses.bin, version 3).
   Traduction de Ciel.swift et Nebuleuses.swift : mêmes formats, mêmes décodages. */
#include "gv.h"
#include "images.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t u32(const uint8_t *b, size_t o) { uint32_t v; memcpy(&v, b + o, 4); return v; }
static float r32(const uint8_t *b, size_t o) { float v; memcpy(&v, b + o, 4); return v; }

static uint8_t *lire_fichier(const char *chemin, size_t *taille) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? malloc((size_t)n) : 0;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = 0; }
    fclose(f);
    *taille = b ? (size_t)n : 0;
    return b;
}

/* ================================================================ ciel.bin
   En-tête de 128 octets (« GVOY », version 5, nombres, positions des blocs, densité locale, règle de sélection),
   256 couleurs, fonction de luminosité, table des rayons, feuilles (32 octets), tables de comptage (32 × 16 bits par
   feuille), lumières (32 flottants), couleurs (32 octets), centres et dispersions (4 flottants), étoiles (8 octets),
   galaxies (48 octets). Voir Outils/preparer_donnees.py. */
int ciel_ouvrir(Ciel *c, const char *chemin) {
    memset(c, 0, sizeof *c);
    size_t t;
    uint8_t *d = lire_fichier(chemin, &t);
    if (!d) return 1;
    if (t < 128 || memcmp(d, "GVOY", 4) != 0 || u32(d, 4) != 5) { free(d); return 2; }
    size_t ne = u32(d, 8), ng = u32(d, 12), oL = u32(d, 16), oE = u32(d, 20), oG = u32(d, 24), oF = u32(d, 28);
    size_t nf = u32(d, 52), oFe = u32(d, 56), oT = u32(d, 60), oR = u32(d, 64);
    size_t oLu = u32(d, 68), oCo = u32(d, 72), oCe = u32(d, 76);
    if (ne == 0 || nf == 0 || oL + 4096 > t || oF + 1024 > t || oR + 32768 > t || oFe + nf * 32 > t
        || oT + nf * 64 > t || oLu + nf * 128 > t || oCo + nf * 32 > t || oCe + nf * 16 > t || oE + ne * 8 > t
        || oG + ng * 48 > t) { free(d); return 3; }
    c->bloc = d; c->taille = t;
    c->ne = (int)ne; c->ng = (int)ng; c->nf = (int)nf;
    c->lut = d + oL; c->fdl = d + oF; c->etoiles = d + oE; c->feuillesGPU = d + oFe; c->rayons = d + oR;
    c->tablesGPU = d + oT; c->galaxiesFichier = d + oG;
    c->centres = malloc(nf * sizeof(V3)); c->centresEtoiles = malloc(nf * sizeof(V3));
    c->rayonsFeuilles = malloc(nf * sizeof(double)); c->dispersions = malloc(nf * sizeof(double));
    c->nombres = malloc(nf * 4); c->debuts = malloc(nf * 4); c->diffuses = malloc(nf);
    c->tables = malloc(nf * 64); c->lumieres = malloc(nf * 128); c->couleursLueur = malloc(nf * 32);
    c->centresF = malloc(nf * 12); c->demiCotes = malloc(nf * 4);
    c->galaxies = malloc((ng ? ng : 1) * 48);
    if (!c->centres || !c->centresEtoiles || !c->rayonsFeuilles || !c->dispersions || !c->nombres || !c->debuts
        || !c->diffuses || !c->tables || !c->lumieres || !c->couleursLueur || !c->centresF || !c->demiCotes
        || !c->galaxies) return 4;
    for (size_t i = 0; i < nf; i++) {
        size_t o = oFe + i * 32;
        float cx = r32(d, o), cy = r32(d, o + 4), cz = r32(d, o + 8), h = r32(d, o + 12);
        c->centres[i] = v3(cx, cy, cz);
        c->centresF[3 * i] = cx; c->centresF[3 * i + 1] = cy; c->centresF[3 * i + 2] = cz;
        c->demiCotes[i] = h;
        c->debuts[i] = u32(d, o + 16);
        c->rayonsFeuilles[i] = (double)h * 1.7320508;          /* demi-côté -> rayon de la sphère englobante */
        c->nombres[i] = u32(d, o + 20);
        c->diffuses[i] = (u32(d, o + 24) & 1) != 0;
        size_t oc = oCe + 16 * i;
        c->centresEtoiles[i] = v3(r32(d, oc), r32(d, oc + 4), r32(d, oc + 8));
        c->dispersions[i] = r32(d, oc + 12);
    }
    memcpy(c->tables, d + oT, nf * 64);
    memcpy(c->lumieres, d + oLu, nf * 128);
    memcpy(c->couleursLueur, d + oCo, nf * 32);
    /* galaxies : 48 octets (n, a, b en 3 flottants ; f ; c ; x) -> 3 float4 (n.xyz f ; a.xyz c ; b.xyz x), que
       le GPU lit sans piège d'alignement (le tampon du fichier a des vecteurs de 3 flottants serrés) */
    for (size_t i = 0; i < ng; i++) {
        const uint8_t *g = d + oG + 48 * i;
        float *q = c->galaxies + 12 * i;
        for (int k = 0; k < 3; k++) { q[k] = r32(g, 4 * k); q[4 + k] = r32(g, 12 + 4 * k); q[8 + k] = r32(g, 24 + 4 * k); }
        memcpy(&q[3], g + 36, 4); memcpy(&q[7], g + 40, 4); memcpy(&q[11], g + 44, 4);
    }
    for (int i = 0; i < 256; i++)
        for (int k = 0; k < 3; k++) c->couleurs[i][k] = r32(c->lut, 16 * (size_t)i + 4 * (size_t)k);
    c->densiteLocale = r32(d, 32); c->partNainesBlanches = r32(d, 36);
    c->catalogueLimite = r32(d, 40); c->precisionBrillantes = r32(d, 44); c->precisionFaibles = r32(d, 48);
    return 0;
}

void ciel_liberer_fichier(Ciel *c) {
    free(c->bloc);
    c->bloc = 0;
    c->lut = c->fdl = c->etoiles = c->feuillesGPU = c->rayons = c->tablesGPU = c->galaxiesFichier = 0;
}

/* L'étoile du catalogue la plus proche de p (à moins de rayon pc), de magnitude absolue M à tol près : sa position
   telle que le GPU la décode (flottants 32 bits), son mot (magnitude, couleur, rayon) et sa magnitude. */
int ciel_jumeau(const Ciel *c, V3 p, double M, double rayon, double tol, V3 *pOut, uint32_t *motOut, double *Mout) {
    if (!c->bloc) return 0;
    double meilleure = 1e300;
    int trouve = 0;
    for (int f = 0; f < c->nf; f++) {
        const float *cf = &c->centresF[3 * f];
        double h = c->demiCotes[f];
        if (fabs(cf[0] - p.x) > h + rayon || fabs(cf[1] - p.y) > h + rayon || fabs(cf[2] - p.z) > h + rayon) continue;
        uint32_t d0 = c->debuts[f];
        for (uint32_t r = 0; r < c->nombres[f]; r++) {
            uint32_t lo = u32(c->etoiles, 8 * ((size_t)d0 + r)), hi = u32(c->etoiles, 8 * ((size_t)d0 + r) + 4);
            uint32_t x = lo & 0x1FFFF, y = (lo >> 17) | ((hi & 3) << 15), z = (hi >> 2) & 0x1FFFF;
            float q[3] = { (float)x * (float)(1 / 65535.5) - 1, (float)y * (float)(1 / 65535.5) - 1,
                           (float)z * (float)(1 / 65535.5) - 1 };
            V3 pd = v3(cf[0] + q[0] * (float)h, cf[1] + q[1] * (float)h, cf[2] + q[2] * (float)h);
            double dd = v3_len(v3_sub(pd, p));
            if (dd >= rayon || dd >= meilleure) continue;
            int j = 0;                                                  /* magnitude entière d'après le rang */
            while (j < 31 && c->tables[32 * f + j] <= r) j++;
            uint32_t fr = (hi >> 19) & 15;
            uint32_t m9 = j >= 1 ? (uint32_t)(16 * (3 + j)) + fr : (fr << 2) + 2;
            double Mc = -14 + 0.0625 * m9;
            if (fabs(Mc - M) >= tol) continue;
            uint32_t c6 = (hi >> 23) & 63;
            uint32_t qm = (uint32_t)borne(floor((Mc + 20) * 1000 + 0.5), 0, 65535);
            uint32_t rc = c->rayons[((m9 < 511 ? m9 : 511) << 6) | c6];
            meilleure = dd;
            *pOut = pd;
            *motOut = qm | ((c6 * 4 + 2) << 16) | (rc << 24) | (((hi >> 29) & 1) << 31);
            *Mout = Mc;
            trouve = 1;
        }
    }
    return trouve;
}

/* ================================================================ nebuleuses.bin
   « GVNB », version 3, nombre, côté du bruit ; un bloc de 256 octets par nébuleuse ; les photos en JPEG (sRGB) ;
   le bruit 3D (octets). */
int nebuleuses_lire(Nebuleuses *nb, const char *chemin) {
    memset(nb, 0, sizeof *nb);
    size_t t;
    uint8_t *d = lire_fichier(chemin, &t);
    if (!d) return 1;
    if (t < 16 || memcmp(d, "GVNB", 4) != 0 || u32(d, 4) != 3) { free(d); return 2; }
    int n = (int)u32(d, 8), cb = (int)u32(d, 12);
    if (n <= 0 || n >= 256 || cb < 8 || cb > 256 || t < 16 + 256 * (size_t)n) { free(d); return 3; }
    nb->l = calloc((size_t)n, sizeof(Nebuleuse));
    size_t fin = 16 + 256 * (size_t)n;
    for (int i = 0; i < n; i++) {
        size_t b = 16 + 256 * (size_t)i;
        Nebuleuse *e = &nb->l[i];
        memcpy(e->nom, d + b, 63);
        int w = (int)u32(d, b + 160), h = (int)u32(d, b + 164), type = (int)u32(d, b + 172);
        size_t pos = u32(d, b + 168), taille = u32(d, b + 232);
        int iw, ih;
        uint8_t *px = (w > 0 && h > 0 && w <= 8192 && h <= 8192 && taille > 0 && pos + taille <= t)
                      ? image_decoder(d + pos, taille, &iw, &ih) : 0;
        if (!px || iw != w || ih != h) { free(px); free(d); return 4; }
        e->w = w; e->h = h;
        e->pixels = image_mips_rgba8(px, w, h, 1, &e->nmips, &e->taille);   /* niveaux réduits, en lumière (sRGB) */
        free(px);
        if (!e->pixels) { free(d); return 5; }
        if (pos + taille > fin) fin = pos + taille;
        float x0 = r32(d, b + 112), y0 = r32(d, b + 116), lx = r32(d, b + 120), ly = r32(d, b + 124);
        float zlo = r32(d, b + 176), zhi = r32(d, b + 180), echelle = r32(d, b + 184);
#define VEC(o) f4(r32(d, b + (o)), r32(d, b + (o) + 4), r32(d, b + (o) + 8), 0)
        F4 *v = e->p.v;
        v[0] = VEC(64); v[0].w = (float)type;                           /* centre ; w : type */
        v[1] = VEC(76); v[2] = VEC(88); v[3] = VEC(100);                /* est, nord, visée */
        v[4] = f4(x0, y0, zlo, echelle);                                /* bmin */
        v[5] = f4(x0 + lx, y0 + ly, zhi, 0);                            /* bmax */
        v[6] = f4(r32(d, b + 128), r32(d, b + 132), r32(d, b + 136), r32(d, b + 156));   /* forme */
        v[7] = f4(r32(d, b + 140), r32(d, b + 144), r32(d, b + 148), r32(d, b + 152));   /* épaisseur */
        v[8] = f4(r32(d, b + 188), r32(d, b + 192), r32(d, b + 196), r32(d, b + 200));   /* ell0 */
        v[9] = f4(r32(d, b + 204), r32(d, b + 208), r32(d, b + 212), r32(d, b + 216));   /* ell1 */
        v[10] = f4(r32(d, b + 220), r32(d, b + 228), r32(d, b + 224), 0);                 /* Q23, échelle bruit, rayon */
        v[11] = f4(0, 96, lx / (float)w, (float)cb);                    /* rendu */
#undef VEC
        V3 c0 = v3(v[0].x, v[0].y, v[0].z), est = v3(v[1].x, v[1].y, v[1].z), nord = v3(v[2].x, v[2].y, v[2].z);
        V3 visee = v3(v[3].x, v[3].y, v[3].z);
        double mx = x0 + 0.5 * lx, my = y0 + 0.5 * ly, mz = 0.5 * (zlo + zhi);
        e->sphereCentre = v3_add(v3_add(c0, v3_mul(est, mx)), v3_add(v3_mul(nord, my), v3_mul(visee, mz)));
        e->sphereRayon = 0.5 * sqrt((double)lx * lx + (double)ly * ly + (double)(zhi - zlo) * (zhi - zlo));
    }
    nb->n = n; nb->nb = cb;
    /* bruit 3D : r8, niveaux réduits (moyennes 2 × 2 × 2) à la suite */
    size_t n3 = (size_t)cb * cb * cb;
    if (fin + n3 > t) { free(d); return 6; }
    size_t total = 0;
    int niveaux = 0;
    for (int c = cb; c >= 1; c /= 2) { total += (size_t)c * c * c; niveaux++; }
    nb->bruit = malloc(total);
    memcpy(nb->bruit, d + fin, n3);
    uint8_t *src = nb->bruit, *dst = nb->bruit + n3;
    for (int c = cb; c >= 2; c /= 2) {
        int m = c / 2;
        for (int z = 0; z < m; z++) for (int y = 0; y < m; y++) for (int x = 0; x < m; x++) {
            int s = 0;
            for (int dz = 0; dz < 2; dz++) for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++)
                s += src[((size_t)(2 * z + dz) * c + (size_t)(2 * y + dy)) * c + (size_t)(2 * x + dx)];
            dst[((size_t)z * m + (size_t)y) * m + (size_t)x] = (uint8_t)((s + 4) / 8);
        }
        src = dst;
        dst += (size_t)m * m * m;
    }
    nb->nmipsBruit = niveaux;
    nb->tailleBruit = total;
    free(d);
    return 0;
}

/* La sphère englobante touche-t-elle le champ de la caméra ? */
int nebuleuse_visible(V3 c, double R, const Camera *cam, double tanX, double tanY) {
    V3 v = v3_sub(c, cam->pos);
    if (v3_len(v) <= R) return 1;
    double x = v3_dot(v, cam->droite), y = v3_dot(v, cam->haut), z = v3_dot(v, cam->avant);
    if (z < -R) return 0;
    double nx = sqrt(1 + tanX * tanX), ny = sqrt(1 + tanY * tanY);
    if ((x - z * tanX) / nx > R || (-x - z * tanX) / nx > R) return 0;
    if ((y - z * tanY) / ny > R || (-y - z * tanY) / ny > R) return 0;
    return 1;
}
