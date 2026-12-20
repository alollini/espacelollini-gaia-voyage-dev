/* GaiaVoyage (Windows, Linux) — textes (voir texte.h). Police Inter (licence OFL, dossier polices) à la place de
   Lucida Grande et de la police système du Mac. r26 : le logo de l'ESA et « GAIA DR4 » sont une image
   (Marque/logo1.png plein, logo2.png en lignes : Outils/faire_logo.py) ; la police de l'ESA n'est plus livrée. */
#include "gv.h"
#include "texte.h"
#include "images.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

typedef struct { stbtt_fontinfo f; unsigned char *donnees; int ok; float capitale; } Police;
static Police inter;
#define LOGO_HAUT 241.0                                   /* hauteur de l'image du logo (Outils/faire_logo.py) */
#define LOGO_BASE 61.5                                    /* ligne de base de son titre, depuis le bas */
static struct { uint8_t *a; int w, h; } logos[2];         /* couverture (0 à 255) */

static int charger(Police *p, const char *chemin) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    p->donnees = n > 0 ? malloc((size_t)n) : 0;
    int lu = p->donnees && fread(p->donnees, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    if (!lu || !stbtt_InitFont(&p->f, p->donnees, stbtt_GetFontOffsetForIndex(p->donnees, 0))) {
        free(p->donnees); p->donnees = 0; return 2;
    }
    /* hauteur des capitales (unités de la police) : table OS/2 (sCapHeight), sinon la boîte du « H » */
    int x0, y0, x1, y1;
    uint32_t tete = stbtt__find_table(p->donnees, (uint32_t)p->f.fontstart, "head");
    float em = tete ? (float)ttUSHORT(p->donnees + tete + 18) : 1000.0f;
    p->capitale = stbtt_GetCodepointBox(&p->f, 'H', &x0, &y0, &x1, &y1) ? (float)y1 : 0.7f * em;
    uint32_t os2 = stbtt__find_table(p->donnees, (uint32_t)p->f.fontstart, "OS/2");
    if (os2 && ttUSHORT(p->donnees + os2) >= 2) {
        int c = ttSHORT(p->donnees + os2 + 88);
        if (c > 0) p->capitale = (float)c;
    }
    p->ok = 1;
    return 0;
}

int texte_polices(const char *dossier) {
    char c[1200];
    if (inter.ok) return 0;                               /* r23 : déjà chargées (fenêtre de choix du jeu) */
    snprintf(c, sizeof c, "%s/polices/Inter-Regular.otf", dossier);
    int r = charger(&inter, c);
    for (int i = 0; i < 2; i++) {
        int w, h;
        snprintf(c, sizeof c, "%s/Marque/logo%d.png", dossier, i + 1);
        uint8_t *px = image_lire(c, &w, &h);               /* RGBA : la couverture est dans A */
        if (!px) continue;
        logos[i].a = malloc((size_t)w * (size_t)h);
        if (logos[i].a) { for (size_t k = 0; k < (size_t)w * (size_t)h; k++) logos[i].a[k] = px[4 * k + 3]; logos[i].w = w; logos[i].h = h; }
        free(px);
    }
    return r;
}

static float vers_lin(float v);

/* L'image du logo réduite à la hauteur « haut » (pixels), coin haut gauche en (x, y) : moyenne des points de l'image
   couverts par chaque pixel (réduction de 2 à 8 fois : net, sans crénelage). Rend la largeur dessinée. */
static float dessiner_logo(Calque *cq, int n, float x, float y, float haut, float gris) {
    if (!cq->px || !logos[n].a || haut <= 0) return 0;
    double k = logos[n].h / (double)haut;                 /* points de l'image par pixel */
    float g = vers_lin(gris);
    int L = (int)ceil(logos[n].w / k), Hh = (int)ceil(haut);
    int xi = (int)floorf(x + 0.5f), yi = (int)floorf(y + 0.5f);
    for (int j = 0; j < Hh; j++) {
        int yy = yi + j;
        if (yy < 0 || yy >= cq->h) continue;
        double v0 = j * k, v1 = fmin((j + 1) * k, logos[n].h);
        for (int i = 0; i < L; i++) {
            int xx = xi + i;
            if (xx < 0 || xx >= cq->w) continue;
            double u0 = i * k, u1 = fmin((i + 1) * k, logos[n].w), somme = 0;
            for (int v = (int)v0; v < v1; v++) {
                double py = fmin(v + 1, v1) - fmax(v, v0);
                const uint8_t *l = logos[n].a + (size_t)v * (size_t)logos[n].w;
                for (int u = (int)u0; u < u1; u++) somme += l[u] * py * (fmin(u + 1, u1) - fmax(u, u0));
            }
            unsigned a = (unsigned)(somme / (k * k) + 0.5);
            if (!a) continue;
            if (a > 255) a = 255;
            uint8_t *d = cq->px + 2 * ((size_t)yy * (size_t)cq->w + (size_t)xx);
            unsigned val = (unsigned)(a * g + 0.5f);
            if (val > d[0]) d[0] = (uint8_t)val;
            if (a > d[1]) d[1] = (uint8_t)a;
        }
    }
    return (float)(logos[n].w / k);
}

void calque_liberer(Calque *c) { free(c->px); c->px = 0; c->w = c->h = 0; }

static void calque_creer(Calque *c, int w, int h) {
    calque_liberer(c);
    c->w = w > 1 ? w : 1; c->h = h > 1 ? h : 1;
    c->px = calloc((size_t)c->w * (size_t)c->h, 2);
    if (!c->px) c->w = c->h = 0;
}

static unsigned point_code(const char **s) {             /* UTF-8 -> point de code (0 à la fin) */
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = p[0];
    int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
    if (n < 0) { *s += 1; return '?'; }
    c = n == 0 ? c : n == 1 ? (c & 31) : n == 2 ? (c & 15) : (c & 7);
    for (int i = 1; i <= n; i++) {
        if ((p[i] & 0xC0) != 0x80) { *s += i; return '?'; }
        c = (c << 6) | (p[i] & 63);
    }
    *s += n + 1;
    return c;
}

static float echelle(const Police *p, double corps) { return stbtt_ScaleForMappingEmToPixels(&p->f, (float)corps); }

/* largeur d'une ligne (pixels), espace : interlettrage ajouté après chaque lettre (comme kCTKernAttributeName) */
static float largeur(const Police *p, double corps, const char *s, float espace) {
    if (!p->ok) return 0;
    float k = echelle(p, corps), x = 0;
    unsigned prec = 0, c;
    while ((c = point_code(&s)) != 0) {
        int av, lsb;
        stbtt_GetCodepointHMetrics(&p->f, (int)c, &av, &lsb);
        if (prec) x += k * (float)stbtt_GetCodepointKernAdvance(&p->f, (int)prec, (int)c);
        x += k * (float)av + espace;
        prec = c;
    }
    return x;
}

static float vers_lin(float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }

/* Une ligne : x à gauche, base = ligne de base (pixels du calque, depuis le haut) ; gris en sRGB (comme NSColor) */
static float dessiner(Calque *cq, const Police *p, double corps, const char *s, float x, float base, float gris,
                      float espace) {
    if (!p->ok || !cq->px) return x;
    float k = echelle(p, corps), g = vers_lin(gris);
    unsigned prec = 0, c;
    int yb = (int)floorf(base + 0.5f);
    unsigned char *tampon = 0;
    size_t place = 0;
    while ((c = point_code(&s)) != 0) {
        int av, lsb;
        stbtt_GetCodepointHMetrics(&p->f, (int)c, &av, &lsb);
        if (prec) x += k * (float)stbtt_GetCodepointKernAdvance(&p->f, (int)prec, (int)c);
        int xi = (int)floorf(x);
        float dx = x - (float)xi;
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBoxSubpixel(&p->f, (int)c, k, k, dx, 0, &x0, &y0, &x1, &y1);
        int w = x1 - x0, h = y1 - y0;
        if (w > 0 && h > 0) {
            if ((size_t)w * (size_t)h > place) {
                place = (size_t)w * (size_t)h;
                unsigned char *t = realloc(tampon, place);
                if (!t) break;
                tampon = t;
            }
            stbtt_MakeCodepointBitmapSubpixel(&p->f, tampon, w, h, w, k, k, dx, 0, (int)c);
            for (int j = 0; j < h; j++) {
                int y = yb + y0 + j;
                if (y < 0 || y >= cq->h) continue;
                for (int i = 0; i < w; i++) {
                    int xx = xi + x0 + i;
                    if (xx < 0 || xx >= cq->w) continue;
                    unsigned a = tampon[j * w + i];
                    if (!a) continue;
                    uint8_t *d = cq->px + 2 * ((size_t)y * (size_t)cq->w + (size_t)xx);
                    unsigned v = (unsigned)(a * g + 0.5f);
                    if (v > d[0]) d[0] = (uint8_t)v;
                    if (a > d[1]) d[1] = (uint8_t)a;
                }
            }
        }
        x += k * (float)av + espace;
        prec = c;
    }
    free(tampon);
    return x;
}

/* Annonces (Texte.swift) : interligne 1,45 corps, marge de 6 pixels ; les lignes de haut en bas */
void texte_annonces(Calque *c, char lignes[][160], int n, double corps) {
    if (!inter.ok || n <= 0) { calque_liberer(c); return; }
    float k = echelle(&inter, corps);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&inter.f, &asc, &desc, &gap);
    int interligne = (int)ceil(corps * 1.45), marge = 6;
    float lmax = 0;
    for (int i = 0; i < n; i++) { float l = largeur(&inter, corps, lignes[i], 0); if (l > lmax) lmax = l; }
    calque_creer(c, (int)ceilf(lmax) + 2 * marge, interligne * n + 2 * marge);
    for (int i = 0; i < n; i++)
        dessiner(c, &inter, corps, lignes[i], (float)marge, (float)marge + k * (float)asc + (float)(i * interligne), 1.0f, 0);
}

/* Bandeau (Bandeau.swift) : logo de l'ESA posé sur la marge du bas, « GAIA DR4 » (capitales centrées sur la hauteur
   du logo), « by EspaceLollini.com » sur la même ligne de base, puis les étoiles affichées (app) ; les mesures au
   bout de la ligne et l'aide au-dessus, à droite (app). Tailles relatives à la hauteur de l'écran (E). */
void texte_bandeau(Calque *c, int largeurEcran, int hauteurEcran, const Bandeau *b) {
    if (!inter.ok) { calque_liberer(c); return; }
    double E = hauteurEcran;
    double marge = floor(0.022 * E + 0.5), hLogo = 0.034 * E, corpsTitre = 0.024 * E, corpsPetit = 0.0135 * E;
    /* mesures, de bas en haut (coordonnées du Mac), pour la taille du calque */
    double x = marge, hautLogo = hLogo;
    int n = b->version == 2 ? 1 : 0;
    if (!logos[n].a) n = 1 - n;
    int avecLogo = logos[n].a != 0;
    double cap = echelle(&inter, corpsTitre) * inter.capitale;
    double base = avecLogo ? marge + LOGO_BASE * hLogo / LOGO_HAUT : marge + (hautLogo - cap) / 2;
    double xTitre = x;
    if (avecLogo) { x += logos[n].w * hLogo / logos[n].h + 0.45 * corpsTitre; cap = 0; }
    else x += largeur(&inter, corpsTitre, "GAIA DR4", (float)(0.12 * corpsTitre)) + 0.45 * corpsTitre;
    double xBy = x;
    x += largeur(&inter, corpsPetit, "by EspaceLollini.com", 0);
    double xEt = x + 0.9 * corpsPetit;
    if (b->etoiles && b->etoiles[0]) x = xEt + largeur(&inter, corpsPetit, b->etoiles, 0);
    int droite = (b->mesures && b->mesures[0]) || b->naide > 0;
    double pas = floor(1.6 * corpsPetit + 0.5);
    double haut = fmax(marge + hautLogo, base + cap);
    if (b->naide > 0) haut = fmax(haut, base + pas * b->naide + corpsPetit);
    int w = droite ? largeurEcran : (int)ceil(fmin(x + marge, (double)largeurEcran));
    int h = (int)ceil(fmin(haut + 0.012 * E, E));
    calque_creer(c, w, h);
    if (!c->px) return;
    float H = (float)h;                                   /* ligne de base du Mac (depuis le bas) -> calque */
    if (avecLogo) dessiner_logo(c, n, (float)marge, H - (float)(marge + hLogo), (float)hLogo, 0.95f);
    else dessiner(c, &inter, corpsTitre, "GAIA DR4", (float)xTitre, H - (float)base, 0.95f, (float)(0.12 * corpsTitre));
    dessiner(c, &inter, corpsPetit, "by EspaceLollini.com", (float)xBy, H - (float)base, 0.82f, 0);
    if (b->etoiles && b->etoiles[0]) dessiner(c, &inter, corpsPetit, b->etoiles, (float)xEt, H - (float)base, 0.62f, 0);
    if (b->mesures && b->mesures[0]) {
        float l = largeur(&inter, corpsPetit, b->mesures, 0);
        dessiner(c, &inter, corpsPetit, b->mesures, (float)(largeurEcran - marge) - l, H - (float)base, 0.7f, 0);
    }
    if (b->naide > 0) {
        float colonne = 0;
        for (int i = 0; i < b->naide; i++) { float l = largeur(&inter, corpsPetit, b->touches[i], 0); if (l > colonne) colonne = l; }
        double y = base + pas;
        for (int i = b->naide - 1; i >= 0; i--) {
            float lt = largeur(&inter, corpsPetit, b->touches[i], 0), lq = largeur(&inter, corpsPetit, b->quoi[i], 0);
            dessiner(c, &inter, corpsPetit, b->touches[i], (float)(largeurEcran - marge) - lt, H - (float)y, 0.95f, 0);
            dessiner(c, &inter, corpsPetit, b->quoi[i], (float)(largeurEcran - marge - colonne - 0.9 * corpsPetit) - lq,
                     H - (float)y, 0.78f, 0);
            y += pas;
        }
    }
}
