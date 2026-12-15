/* GaiaVoyage (Windows, Linux) — images : décodage (stb_image) et niveaux réduits (comme generateMipmaps de Metal). */
#include "gv.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "ext/stb_image.h"
#include "images.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

uint8_t *image_decoder(const uint8_t *donnees, size_t taille, int *w, int *h) {
    int n;
    if (taille > 0x7FFFFFFF) return 0;
    return stbi_load_from_memory(donnees, (int)taille, w, h, &n, 4);
}

uint8_t *image_lire(const char *chemin, int *w, int *h) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? malloc((size_t)n) : 0, *px = 0;
    if (b && fread(b, 1, (size_t)n, f) == (size_t)n) px = image_decoder(b, (size_t)n, w, h);
    free(b);
    fclose(f);
    return px;
}

static float vers_lin[256];
static uint8_t vers_srgb8(float x) {
    float v = x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f;
    int i = (int)(v * 255 + 0.5f);
    return (uint8_t)(i < 0 ? 0 : (i > 255 ? 255 : i));
}

static int niveaux(int w, int h) { int n = 1; while (w > 1 || h > 1) { w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1; n++; } return n; }

static uint8_t *mips(const uint8_t *px, int w, int h, int canaux, int srgb, int *nmips, size_t *taille) {
    int n = niveaux(w, h);
    size_t total = 0;
    for (int k = 0, a = w, b = h; k < n; k++, a = a > 1 ? a / 2 : 1, b = b > 1 ? b / 2 : 1) total += (size_t)a * b * canaux;
    uint8_t *out = malloc(total);
    if (!out) return 0;
    if (srgb && vers_lin[255] == 0)
        for (int i = 0; i < 256; i++) { float v = i / 255.0f; vers_lin[i] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }
    memcpy(out, px, (size_t)w * h * canaux);
    uint8_t *src = out, *dst = out + (size_t)w * h * canaux;
    int a = w, b = h;
    for (int k = 1; k < n; k++) {
        int a2 = a > 1 ? a / 2 : 1, b2 = b > 1 ? b / 2 : 1;
        for (int y = 0; y < b2; y++) for (int x = 0; x < a2; x++) for (int c = 0; c < canaux; c++) {
            int x0 = 2 * x < a ? 2 * x : a - 1, x1 = 2 * x + 1 < a ? 2 * x + 1 : x0;
            int y0 = 2 * y < b ? 2 * y : b - 1, y1 = 2 * y + 1 < b ? 2 * y + 1 : y0;
            const uint8_t *p00 = src + ((size_t)y0 * a + x0) * canaux + c, *p01 = src + ((size_t)y0 * a + x1) * canaux + c;
            const uint8_t *p10 = src + ((size_t)y1 * a + x0) * canaux + c, *p11 = src + ((size_t)y1 * a + x1) * canaux + c;
            uint8_t *q = dst + ((size_t)y * a2 + x) * canaux + c;
            if (srgb && c < 3) *q = vers_srgb8(0.25f * (vers_lin[*p00] + vers_lin[*p01] + vers_lin[*p10] + vers_lin[*p11]));
            else *q = (uint8_t)((*p00 + *p01 + *p10 + *p11 + 2) / 4);
        }
        src = dst;
        dst += (size_t)a2 * b2 * canaux;
        a = a2; b = b2;
    }
    *nmips = n;
    *taille = total;
    return out;
}

uint8_t *image_mips_rgba8(const uint8_t *px, int w, int h, int srgb, int *nmips, size_t *taille) {
    return mips(px, w, h, 4, srgb, nmips, taille);
}
uint8_t *image_mips_r8(const uint8_t *px, int w, int h, int *nmips, size_t *taille) {
    return mips(px, w, h, 1, 0, nmips, taille);
}
