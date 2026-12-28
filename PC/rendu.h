/* GaiaVoyage (Windows, Linux) — moteur de rendu (rendu.c), appelé par l'enveloppe de chaque système (linux.c,
   windows.c), qui crée la fenêtre et le contexte graphique puis appelle rendu_image à chaque image. */
#ifndef GV_RENDU_H
#define GV_RENDU_H
#include "sokol_gfx.h"

/* touches (les lettres : leur minuscule ASCII) */
enum { T_DROITE = 1000, T_HAUT, T_BAS, T_ECHAP, T_ESPACE };

/* codes de sortie du programme (les mêmes sous Windows et sous Linux ; voir LISEZMOI) */
enum { SORTIE_OK = 0, SORTIE_ARGUMENTS = 1, SORTIE_DONNEES = 2, SORTIE_GRAPHIQUE = 3, SORTIE_SHADERS = 4,
       SORTIE_GPU = 5 };

/* Crée sokol_gfx (env : appareil Direct3D 11, ou rien pour OpenGL), lit les données et compile les shaders.
   gpu : nom du processeur graphique (GL_RENDERER, ou adaptateur DXGI) ; app : 1 = app d'essai (touches, aide,
   annonces complètes), 0 = économiseur ; journal_suivi : une ligne de mesures toutes les 10 s au journal.
   Renvoie SORTIE_OK, ou le code de sortie (le message est déjà au journal). */
/* jeu : 0 à 3 (TEST, MINIMAL, MEDIUM, ENORME : choisi dans la fenêtre de choix), ou -1 : choix automatique */
int rendu_creer(const sg_environment *env, const char *gpu, int app, int journal_suivi, int jeu);
/* Une image : la définition de l'écran (pixels) et sa chaîne d'échange (sokol) ; renvoie SORTIE_OK. */
int rendu_image(int largeur, int hauteur, const sg_swapchain *ecran);
/* Une touche (app d'essai) : renvoie 1 s'il faut quitter. */
int rendu_touche(int t);
/* r29 : un avertissement à l'écran pendant 15 s (texte français, traduit par langues.txt) */
void rendu_annoncer(const char *m);
/* Direct3D 11 (windows.c) : compile un shader HLSL en code objet (malloc, taille dans *n), 0 si refusé (le message
   est au journal). Les codes compilés sont gardés dans shaders_d3d11.bin, à côté du programme : le compilateur de
   Windows met jusqu'à 30 s pour la passe finale, seulement la première fois. */
extern const char *rendu_glsl;    /* Linux : tête des shaders (version GLSL et extensions) */
extern void *(*rendu_hlsl)(const char *source, const char *cible, size_t *n);
/* Intervalle voulu entre deux images (secondes ; 0 = sans plafond) */
double rendu_intervalle(void);
/* r39 : le rythme de l'écran (images par seconde ; 0 : inconnu), à donner après rendu_creer. Sans lui, le filet de
   sécurité prenait un écran à 24, 30 ou 50 images par seconde pour une carte trop lente (ou ne montait jamais). */
void rendu_ecran(double hz);
void rendu_detruire(void);

#endif
