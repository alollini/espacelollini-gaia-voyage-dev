/* GaiaVoyage — sonde 0.15 : calculs façon Photoshop (voir image_ps.h). Image RVB 8 bits, 3 octets par pixel, ligne
   après ligne. Tout est entier sauf le flou flottant, la rotation et le rééchantillonnage bicubique (flottants
   simples). Aucune bibliothèque : maths.c pour exp, sin, cos. */
#include "image_ps.h"
#include "maths.h"

static unsigned long table_crc[256];
static int table_ok = 0;
unsigned long ps_crc(const unsigned char *p, long n, unsigned long crc) {
    if (!table_ok) {
        unsigned long i, j, c;
        for (i = 0; i < 256; i++) { c = i; for (j = 0; j < 8; j++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; table_crc[i] = c; }
        table_ok = 1;
    }
    crc = ~crc;
    while (n-- > 0) crc = table_crc[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc & 0xFFFFFFFFu;
}

static unsigned char sat8(int v) { return (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v)); }
static unsigned char satf(float v) { return v <= 0.0f ? 0 : (v >= 255.0f ? 255 : (unsigned char)(v + 0.5f)); }

/* image de départ : un ciel en dégradé, des disques colorés, du grain (graine fixe) */
void ps_generer(unsigned char *img, int w, int h, unsigned long g) {
    int x, y, k;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            unsigned char *p = img + 3 * ((long)y * w + x);
            g = g * 1664525u + 1013904223u;
            int bruit = (int)((g >> 24) & 31) - 16;
            p[0] = sat8(40 + 160 * x / w + bruit);
            p[1] = sat8(60 + 120 * y / h + bruit / 2);
            p[2] = sat8(200 - 150 * (x + y) / (w + h) + bruit);
        }
    for (k = 0; k < 24; k++) {                       /* disques */
        int cx, cy, r, c0, c1, c2;
        g = g * 1664525u + 1013904223u; cx = (int)((g >> 8) % (unsigned long)w);
        g = g * 1664525u + 1013904223u; cy = (int)((g >> 8) % (unsigned long)h);
        g = g * 1664525u + 1013904223u; r = 4 + (int)((g >> 8) % (unsigned long)(w / 8 + 1));
        g = g * 1664525u + 1013904223u; c0 = (int)(g >> 24); c1 = (int)((g >> 16) & 255); c2 = (int)((g >> 8) & 255);
        for (y = cy - r; y <= cy + r; y++) {
            if (y < 0 || y >= h) continue;
            for (x = cx - r; x <= cx + r; x++) {
                long d2;
                unsigned char *p;
                if (x < 0 || x >= w) continue;
                d2 = (long)(x - cx) * (x - cx) + (long)(y - cy) * (y - cy);
                if (d2 > (long)r * r) continue;
                p = img + 3 * ((long)y * w + x);
                p[0] = (unsigned char)((p[0] + c0) >> 1); p[1] = (unsigned char)((p[1] + c1) >> 1);
                p[2] = (unsigned char)((p[2] + c2) >> 1);
            }
        }
    }
}

/* flou gaussien entier, séparable : noyau binomial 1 8 28 56 70 56 28 8 1 (/ 256), bords recopiés */
unsigned long ps_flou_entier(const unsigned char *src, unsigned char *dst, unsigned char *tmp, int w, int h) {
    static const int K[9] = {1, 8, 28, 56, 70, 56, 28, 8, 1};
    int x, y, c, i;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            for (c = 0; c < 3; c++) {
                int s = 0;
                for (i = -4; i <= 4; i++) {
                    int xx = x + i; xx = xx < 0 ? 0 : (xx >= w ? w - 1 : xx);
                    s += K[i + 4] * src[3 * ((long)y * w + xx) + c];
                }
                tmp[3 * ((long)y * w + x) + c] = (unsigned char)((s + 128) >> 8);
            }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            for (c = 0; c < 3; c++) {
                int s = 0;
                for (i = -4; i <= 4; i++) {
                    int yy = y + i; yy = yy < 0 ? 0 : (yy >= h ? h - 1 : yy);
                    s += K[i + 4] * tmp[3 * ((long)yy * w + x) + c];
                }
                dst[3 * ((long)y * w + x) + c] = (unsigned char)((s + 128) >> 8);
            }
    return ps_crc(dst, 3L * w * h, 0);
}

/* flou gaussien en flottants, séparable, rayon 3 sigma */
unsigned long ps_flou_flottant(const unsigned char *src, unsigned char *dst, float *tmp, int w, int h, float sigma) {
    float k[33], somme = 0.0f;
    int r = (int)(3.0f * sigma + 0.5f), x, y, c, i;
    if (r > 16) r = 16;
    for (i = -r; i <= r; i++) { k[i + r] = m_exp(-0.5f * (float)(i * i) / (sigma * sigma)); somme += k[i + r]; }
    for (i = 0; i <= 2 * r; i++) k[i] /= somme;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            for (c = 0; c < 3; c++) {
                float s = 0.0f;
                for (i = -r; i <= r; i++) {
                    int xx = x + i; xx = xx < 0 ? 0 : (xx >= w ? w - 1 : xx);
                    s += k[i + r] * (float)src[3 * ((long)y * w + xx) + c];
                }
                tmp[3 * ((long)y * w + x) + c] = s;
            }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            for (c = 0; c < 3; c++) {
                float s = 0.0f;
                for (i = -r; i <= r; i++) {
                    int yy = y + i; yy = yy < 0 ? 0 : (yy >= h ? h - 1 : yy);
                    s += k[i + r] * tmp[3 * ((long)yy * w + x) + c];
                }
                dst[3 * ((long)y * w + x) + c] = satf(s);
            }
    return ps_crc(dst, 3L * w * h, 0);
}

/* masque flou : original + force × (original - flou), si l'écart dépasse le seuil */
unsigned long ps_accentuer(const unsigned char *src, const unsigned char *flou, unsigned char *dst, int w, int h,
                           int force, int seuil) {
    long n = 3L * w * h, i;
    for (i = 0; i < n; i++) {
        int d = (int)src[i] - (int)flou[i];
        dst[i] = (d > seuil || d < -seuil) ? sat8((int)src[i] + d * force / 100) : src[i];
    }
    return ps_crc(dst, n, 0);
}

/* rééchantillonnage bicubique (Catmull-Rom, a = -0,5), séparable en deux passes simples */
static float cubique(float t, float a0, float a1, float a2, float a3) {
    return a1 + 0.5f * t * (a2 - a0 + t * (2.0f * a0 - 5.0f * a1 + 4.0f * a2 - a3 + t * (3.0f * (a1 - a2) + a3 - a0)));
}
unsigned long ps_bicubique(const unsigned char *src, int w, int h, unsigned char *dst, int w2, int h2) {
    int x, y, c, j;
    for (y = 0; y < h2; y++) {
        float fy = ((float)y + 0.5f) * (float)h / (float)h2 - 0.5f;
        int y0 = (int)m_floor(fy);
        float ty = fy - (float)y0;
        for (x = 0; x < w2; x++) {
            float fx = ((float)x + 0.5f) * (float)w / (float)w2 - 0.5f;
            int x0 = (int)m_floor(fx);
            float tx = fx - (float)x0;
            for (c = 0; c < 3; c++) {
                float col[4];
                for (j = 0; j < 4; j++) {
                    int yy = y0 - 1 + j, i, xs[4];
                    const unsigned char *l;
                    yy = yy < 0 ? 0 : (yy >= h ? h - 1 : yy);
                    l = src + 3L * yy * w;
                    for (i = 0; i < 4; i++) { int xx = x0 - 1 + i; xs[i] = xx < 0 ? 0 : (xx >= w ? w - 1 : xx); }
                    col[j] = cubique(tx, l[3 * xs[0] + c], l[3 * xs[1] + c], l[3 * xs[2] + c], l[3 * xs[3] + c]);
                }
                dst[3 * ((long)y * w2 + x) + c] = satf(cubique(ty, col[0], col[1], col[2], col[3]));
            }
        }
    }
    return ps_crc(dst, 3L * w2 * h2, 0);
}

/* rotation d'un angle quelconque autour du centre, bilinéaire ; dehors : noir */
unsigned long ps_rotation(const unsigned char *src, unsigned char *dst, int w, int h, float degres) {
    float a = degres * (M_PI_F / 180.0f), ca = m_cos(a), sa = m_sin(a);
    float cx = 0.5f * (float)(w - 1), cy = 0.5f * (float)(h - 1);
    int x, y, c;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            float dx = (float)x - cx, dy = (float)y - cy;
            float sx = ca * dx + sa * dy + cx, sy = -sa * dx + ca * dy + cy;
            int x0 = (int)m_floor(sx), y0 = (int)m_floor(sy);
            float fx = sx - (float)x0, fy = sy - (float)y0;
            unsigned char *p = dst + 3 * ((long)y * w + x);
            if (x0 < 0 || y0 < 0 || x0 >= w - 1 || y0 >= h - 1) { p[0] = p[1] = p[2] = 0; continue; }
            for (c = 0; c < 3; c++) {
                const unsigned char *q = src + 3 * ((long)y0 * w + x0) + c;
                float v = (1.0f - fy) * ((1.0f - fx) * q[0] + fx * q[3]) + fy * ((1.0f - fx) * q[3L * w] + fx * q[3L * w + 3]);
                p[c] = satf(v);
            }
        }
    return ps_crc(dst, 3L * w * h, 0);
}

/* niveaux (noir 12, blanc 240, gamma ~0,8 par une table) puis une courbe en S, par une table de 256 */
unsigned long ps_courbes(const unsigned char *src, unsigned char *dst, int w, int h) {
    unsigned char lut[256];
    long n = 3L * w * h, i;
    for (i = 0; i < 256; i++) {
        int v = (int)((i - 12) * 255 / (240 - 12));
        float t, s;
        v = v < 0 ? 0 : (v > 255 ? 255 : v);
        t = (float)v / 255.0f;
        t = m_pow(t, 0.8f);                              /* gamma */
        s = t * t * (3.0f - 2.0f * t);                   /* courbe en S */
        lut[i] = satf(255.0f * (0.6f * s + 0.4f * t));
    }
    for (i = 0; i < n; i++) dst[i] = lut[src[i]];
    return ps_crc(dst, n, 0);
}

/* modes de fusion : produit, incrustation, superposition (écran) */
unsigned long ps_fusion(const unsigned char *a, const unsigned char *b, unsigned char *dst, int w, int h, int mode) {
    long n = 3L * w * h, i;
    for (i = 0; i < n; i++) {
        int x = a[i], y = b[i], r;
        if (mode == 0) r = (x * y + 127) / 255;
        else if (mode == 1) r = x < 128 ? (2 * x * y + 127) / 255 : 255 - (2 * (255 - x) * (255 - y) + 127) / 255;
        else r = 255 - ((255 - x) * (255 - y) + 127) / 255;
        dst[i] = (unsigned char)r;
    }
    return ps_crc(dst, n, 0);
}

/* RVB -> CMJN (retrait des sous-couleurs : noir = min, 80 %) -> RVB */
unsigned long ps_cmjn(const unsigned char *src, unsigned char *cmjn, unsigned char *retour, int w, int h) {
    long n = (long)w * h, i;
    unsigned long c1;
    for (i = 0; i < n; i++) {
        int c = 255 - src[3 * i], m = 255 - src[3 * i + 1], j = 255 - src[3 * i + 2];
        int k = c < m ? (c < j ? c : j) : (m < j ? m : j);
        k = k * 80 / 100;
        cmjn[4 * i] = (unsigned char)(c - k); cmjn[4 * i + 1] = (unsigned char)(m - k);
        cmjn[4 * i + 2] = (unsigned char)(j - k); cmjn[4 * i + 3] = (unsigned char)k;
    }
    c1 = ps_crc(cmjn, 4 * n, 0);
    for (i = 0; i < n; i++) {
        int k = cmjn[4 * i + 3];
        retour[3 * i] = sat8(255 - cmjn[4 * i] - k);
        retour[3 * i + 1] = sat8(255 - cmjn[4 * i + 1] - k);
        retour[3 * i + 2] = sat8(255 - cmjn[4 * i + 2] - k);
    }
    return ps_crc(retour, 3 * n, c1);
}

/* ------------------------------------------------------------------ LZW de TIFF : codes de 9 à 12 bits, bit de
   poids fort d'abord, 256 = effacement, 257 = fin ; le décodeur passe à la taille suivante un code plus tôt
   (comportement « early change » de TIFF). */
typedef struct { unsigned char *p; long n, max; unsigned long acc; int bits; } Sortie;
static int ecrire_code(Sortie *s, int code, int largeur) {
    s->acc = (s->acc << largeur) | (unsigned long)code;
    s->bits += largeur;
    while (s->bits >= 8) {
        if (s->n >= s->max) return -1;
        s->p[s->n++] = (unsigned char)(s->acc >> (s->bits - 8));
        s->bits -= 8;
    }
    return 0;
}
long ps_lzw_coder(const unsigned char *src, long n, unsigned char *dst, long max) {
    /* table de hachage : (préfixe << 8 | octet) -> code */
    static long cle[5021];
    static short val[5021];
    Sortie s;
    int largeur = 9, suivant = 258, prefixe;
    long i;
    s.p = dst; s.n = 0; s.max = max; s.acc = 0; s.bits = 0;
    for (i = 0; i < 5021; i++) cle[i] = -1;
    if (ecrire_code(&s, 256, largeur)) return -1;
    if (n <= 0) { ecrire_code(&s, 257, largeur); goto fin; }
    prefixe = src[0];
    for (i = 1; i < n; i++) {
        int c = src[i];
        long k = ((long)prefixe << 8) | c;
        int hh = (int)(((unsigned long)k * 2654435761u) % 5021u);
        while (cle[hh] != -1 && cle[hh] != k) hh = hh + 1 == 5021 ? 0 : hh + 1;
        if (cle[hh] == k) { prefixe = val[hh]; continue; }
        if (ecrire_code(&s, prefixe, largeur)) return -1;
        cle[hh] = k; val[hh] = (short)suivant++;
        if (suivant == 511 || suivant == 1023 || suivant == 2047) largeur++;      /* changement en avance (TIFF) */
        if (suivant >= 4093) {                                                    /* table pleine : effacement */
            if (ecrire_code(&s, 256, largeur)) return -1;
            for (hh = 0; hh < 5021; hh++) cle[hh] = -1;
            largeur = 9; suivant = 258;
        }
        prefixe = c;
    }
    if (ecrire_code(&s, prefixe, largeur)) return -1;
    if (suivant + 1 == 511 || suivant + 1 == 1023 || suivant + 1 == 2047) largeur++;   /* comme le décodeur */
    if (ecrire_code(&s, 257, largeur)) return -1;
fin:
    if (s.bits > 0) { if (s.n >= s.max) return -1; s.p[s.n++] = (unsigned char)(s.acc << (8 - s.bits)); }
    return s.n;
}
long ps_lzw_decoder(const unsigned char *src, long n, unsigned char *dst, long max) {
    static short pre[4096];
    static unsigned char oct[4096], premier[4096];
    unsigned char pile[4096];
    long pos = 0, o = 0;
    unsigned long acc = 0;
    int bits = 0, largeur = 9, suivant = 258, ancien = -1, i;
    for (i = 0; i < 256; i++) { pre[i] = -1; oct[i] = (unsigned char)i; premier[i] = (unsigned char)i; }
    for (;;) {
        int code, c, sp = 0;
        while (bits < largeur) { if (pos >= n) return -1; acc = (acc << 8) | src[pos++]; bits += 8; }
        code = (int)((acc >> (bits - largeur)) & ((1u << largeur) - 1));
        bits -= largeur;
        if (code == 257) break;
        if (code == 256) { largeur = 9; suivant = 258; ancien = -1; continue; }
        if (ancien < 0) {
            if (code > 255) return -1;
            if (o >= max) return -1;
            dst[o++] = (unsigned char)code; ancien = code; continue;
        }
        c = code;
        if (code >= suivant) { if (code != suivant) return -1; pile[sp++] = premier[ancien]; c = ancien; }
        while (c >= 0) { pile[sp++] = oct[c]; c = pre[c]; if (sp >= 4096) return -1; }
        if (o + sp > max) return -1;
        while (sp > 0) dst[o++] = pile[--sp];
        if (suivant < 4096) {
            pre[suivant] = (short)ancien; oct[suivant] = premier[code < suivant ? code : ancien];
            premier[suivant] = premier[ancien];
            suivant++;
        }
        if (suivant + 1 == 511 || suivant + 1 == 1023 || suivant + 1 == 2047) largeur++;
        ancien = code;
    }
    return o;
}

/* PackBits (Apple) : répétitions et littéraux, 128 octets au plus par paquet */
long ps_packbits_coder(const unsigned char *src, long n, unsigned char *dst) {
    long i = 0, o = 0;
    while (i < n) {
        long j = i + 1;
        while (j < n && j - i < 128 && src[j] == src[i]) j++;
        if (j - i >= 3) { dst[o++] = (unsigned char)(257 - (j - i)); dst[o++] = src[i]; i = j; continue; }
        j = i;
        while (j < n && j - i < 128 && !(j + 2 < n && src[j] == src[j + 1] && src[j] == src[j + 2])) j++;
        dst[o++] = (unsigned char)(j - i - 1);
        while (i < j) dst[o++] = src[i++];
    }
    return o;
}
long ps_packbits_decoder(const unsigned char *src, long n, unsigned char *dst, long max) {
    long i = 0, o = 0;
    while (i < n) {
        int c = src[i++];
        if (c < 128) {
            long k = c + 1;
            if (i + k > n || o + k > max) return -1;
            while (k-- > 0) dst[o++] = src[i++];
        } else if (c > 128) {
            long k = 257 - c;
            if (i >= n || o + k > max) return -1;
            while (k-- > 0) dst[o++] = src[i];
            i++;
        }
    }
    return o;
}
