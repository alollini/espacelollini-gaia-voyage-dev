/* GaiaVoyage (Windows, Linux) — textes : annonces et bandeau, dessinés par stb_truetype dans de petits calques à
   deux canaux (valeur en lumière linéaire, couverture), composés à la définition de l'écran par la passe
   d'affichage (voir fs_affichage dans shaders/commun.inc). Mêmes mises en page que Texte.swift et Bandeau.swift. */
#ifndef GV_TEXTE_H
#define GV_TEXTE_H
#include <stdint.h>

typedef struct { uint8_t *px; int w, h; } Calque;          /* RG8 : px[2i] valeur, px[2i+1] couverture */

typedef struct {
    int version;                    /* 1 : logo de l'ESA plein (« r » de ESA.otf) ; 2 : en lignes (« e ») */
    const char *etoiles;            /* « 4,0 M d'étoiles affichées sur 15,2 M » (app) ou "" */
    const char *mesures;            /* images/s, lignes, niveau (app, avec l'aide) ou "" */
    int naide;
    const char *touches[16], *quoi[16];   /* aide (app), de haut en bas */
} Bandeau;

/* Polices : polices/Inter-Regular.otf et Marque/ESA.otf (facultative) ; 0 si Inter est lisible */
int texte_polices(const char *dossier);
void calque_liberer(Calque *c);
/* annonces, en blanc ; corps en pixels (taille de la police) */
void texte_annonces(Calque *c, char lignes[][160], int n, double corps);
/* bandeau du bas d'un écran de largeur × hauteur pixels ; le calque se pose en bas à gauche de l'écran */
void texte_bandeau(Calque *c, int largeur, int hauteur, const Bandeau *b);

#endif
