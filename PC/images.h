/* GaiaVoyage (Windows, Linux) — images (stb_image) et niveaux réduits calculés par le processeur. */
#ifndef GV_IMAGES_H
#define GV_IMAGES_H
#include <stddef.h>
#include <stdint.h>
/* JPEG ou PNG -> RGBA8, ligne 0 = haut de l'image, sans conversion de couleur (ce sont des données) ; 0 si illisible */
uint8_t *image_decoder(const uint8_t *donnees, size_t taille, int *w, int *h);
uint8_t *image_lire(const char *chemin, int *w, int *h);
/* tous les niveaux réduits à la suite (moyennes 2 × 2 ; srgb : moyennes en lumière linéaire) ; px n'est pas libéré */
uint8_t *image_mips_rgba8(const uint8_t *px, int w, int h, int srgb, int *nmips, size_t *taille);
uint8_t *image_mips_r8(const uint8_t *px, int w, int h, int *nmips, size_t *taille);
#endif
