/* GaiaVoyage — noyau portable en C (0.14) : lecture des données réduites (GaiaPetit.bin), caméra, choix des étoiles,
   rendu logiciel (processeur seul), banc d'essai et journal. Le même code pour Mac OS 9 (PowerPC), Windows, Linux ;
   chaque plateforme fournit seulement les fonctions de plateforme.h (fenêtre, fichiers, horloge).
   Pourquoi un rendu logiciel d'abord : sous Mac OS 9 en Classic ou dans SheepShaver, il n'y a pas de 3D accélérée ;
   et c'est la mesure de base pour toutes les machines modestes (voir PLAN.txt, § 16). */
#ifndef GV_NOYAU_H
#define GV_NOYAU_H

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef short          s16;

#define GV_VERSION "r38"            /* r23 : même numéro partout (« Gaia rNN » sous Mac OS 9, « GaiaVoyage rNN » ailleurs) */

/* ---- données */
typedef struct {
    float c[3], h;              /* centre de la feuille (pc), demi-côté */
    float ce[3], disp;          /* centre des étoiles de la feuille, dispersion (pc) */
    u32 debut;                  /* première étoile */
    u16 n, drap;                /* étoiles gardées (les plus brillantes d'abord) ; 1 = étoiles diffuses */
    float lrest;                /* lumière des étoiles non gardées (10^(-0,4 M), vues à 10 pc) */
    u8 crest;                   /* leur couleur (indice dans la table) */
} Feuille;

typedef struct { s16 q[3]; u8 m, c; } Etoile;   /* position × 32 767 / demi-côté ; M = -14 + m/8 ; couleur */

/* r32 : une branche = des feuilles qui se suivent ; hors du champ ou trop faible, on passe à « suite » sans les lire */
/* r33 : une nébuleuse : un modèle (NEB_TACHES taches de 8 octets, Monde.bin), tourné par ax, à la taille R (pc) */
#define NEB_TACHES 184
typedef struct { float c[3], R, ax[9], eclat; int modele; } Nebule;
typedef struct { float c[3], r; u32 debut, fin, suite; u8 m; } Branche;      /* boule ; feuilles ; branche d'après ; magnitude la plus vive */

typedef struct {
    u32 nf, ne, K;
    float lut[256][3];          /* couleurs (lumière linéaire, luminance 1) */
    Feuille *f;
    Etoile *e;                  /* dans le bloc du fichier, converties sur place */
    const u8 *carte;            /* Voie lactée : cw × ch × 3 octets (racine 4e de la lumière) */
    int cw, ch;
    u8 *bloc;                   /* le fichier entier */
    long taille;
    Branche *b;                 /* r32 : 0 et nb = 0 pour un catalogue lu */
    u32 nb;
    const Nebule *neb; const u8 *taches; int nneb, nmod;     /* r33 : nébuleuses (monde calculé ; dessinées par le visuel RAVE) */
    int monde;                  /* r32 : 1 = monde calculé (monde.c) */
} Ciel;

/* lit GaiaPetit.bin (déjà en mémoire, bloc alloué par pf_alloc) ; 0 si tout va bien, sinon un code d'erreur */
int ciel_ouvrir(Ciel *c, u8 *bloc, long taille);
void ciel_fermer(Ciel *c);

/* ---- caméra (repère galactique héliocentrique, parsecs : X vers le centre galactique, Z vers le nord) */
typedef struct { float pos[3], droite[3], haut[3], avant[3]; } Camera;
void camera_viser(Camera *cam, const float pos[3], const float cible[3]);
void camera_direction(Camera *cam, const float pos[3], float l_deg, float b_deg);   /* longitude, latitude */

/* ---- rendu logiciel */
typedef struct {
    int W, H;
    float champ;                /* champ horizontal (degrés) */
    float magLimite;            /* magnitude apparente à peine visible (règle l'exposition, comme reglages.txt) */
    int budget;                 /* étoiles traitées au plus par image */
    int K;                      /* étoiles lues au plus par feuille (≤ celles du fichier) */
    int ciel, lueurs;           /* Voie lactée ; lueur des étoiles non lues */
    int anim;                   /* 0.13 : 1 = animation de la sonde (pas de tampon flottant : mémoire) */
} Params;

typedef struct {                /* temps de chaque étape de la dernière image (secondes) */
    double selection, etoiles, lueurs, ciel, ecran, total;
    long lues, dessinees, taches;
} Temps;

typedef struct {
    Params p;
    float *acc;                 /* lumière accumulée : W × H × 3 */
    float *quart;               /* lueurs, au quart de la définition : (W/4 + 2) × (H/4 + 2) × 3 */
    int qw, qh;
    u32 *image;                 /* image finale : W × H, 0x00RRGGBB */
    float focale, expo, seuil;
    float ajust;                /* décalage de magnitude pour tenir le budget (s'adapte d'une image à l'autre) */
    /* tables */
    float flux10[256];          /* 10^(-0,4 M) pour chaque code de magnitude */
    u8 ton[4096];               /* lumière (0 à 8, pas de 1/512) -> niveau sRGB (courbe « film » 1 - e^-x) */
    float decode[256];          /* code de la carte -> lumière (racine 4e inversée) */
    float expt[1024];           /* e^-t pour t de 0 à 16 (taches des étoiles brillantes) */
    /* feuilles retenues à l'image courante */
    int *sel_f, *sel_n;
    float *sel_d;
    float *sel_l;               /* 0.14 : -5 log10(distance) (+5 si diffuse), calculé une fois par image */
    int nsel;
    /* 0.13 : animation de la sonde Mac OS 9, tout en entiers 16 bits (lumière linéaire, 1,0 = 4 096) :
       pas de flottants ni de fonctions par pixel (lents dans les émulateurs, et sur G4 : passages flottant <-> entier) */
    u16 *ciel_a, *ciel_b;       /* fond (Voie lactée) de l'image affichée, et le suivant en préparation, lumière
                                   linéaire (1,0 = 4 096). 0.14 : à demi-définition (Wh × Hh × 3 : un point sur deux
                                   en x et en y, les autres en moyenne linéaire ; la carte du ciel a 5,6 px par texel) */
    int Wh, Hh;
    u32 *image_b;               /* l'image suivante : le fond suivant, déjà en tons d'écran (tramé), sans étoiles */
    u16 *acc16;                 /* fond + étoiles, sur les seuls pixels touchés (pris au fond au premier contact) */
    u8 *marque;                 /* pixel déjà touché à cette image (n° d'image sur 8 bits) */
    u32 *touches;               /* pixels touchés par les étoiles, (y << 16) | x : remis à neuf à l'image suivante */
    long ntouches, ntouches_max;
    u8 image_n;
    int images_externes;        /* image et image_b fournies par la plateforme (mémoire de l'affichage) */
    u16 *ton16;                 /* 65 536 cases : lumière -> sRGB × 256 (courbe « film »), tramée à la fin */
    u16 lin16[256];             /* code de la carte -> lumière (gain de la Voie lactée compris) */
    float lin_champ;            /* champ pour lequel lin16 est calculée */
} Rendu;

int rendu_creer(Rendu *r, const Params *p);         /* 0 si tout va bien */
void rendu_detruire(Rendu *r);
void rendu_image(Rendu *r, const Ciel *c, const Camera *cam, Temps *t);

/* 0.13 : animation en entiers (sonde Mac OS 9). anim_creer après rendu_creer (image0, image1 : deux tampons d'image
   W × H fournis par la plateforme, ou 0 : alloués ici) ; anim_ciel calcule les rangées y0 à y1 du fond suivant
   (qualite 1 : pleine, texels mêlés ; 0 : dégradée, pour les rotations ; champ : un peu plus étroit pour le zoom lent
   du voyage) directement en tons d'écran dans l'image suivante ; anim_echanger la montre (les deux images échangent
   leur rôle : aucune recopie) ; anim_image dessine les étoiles par-dessus (sans halos), sur les seuls pixels touchés,
   et les passe par la courbe de tons tramée (plus de bandes dans les tons sombres). */
int anim_creer(Rendu *r, u32 *image0, u32 *image1);
void anim_ciel(Rendu *r, const Ciel *c, const Camera *cam, float champ, int qualite, int y0, int y1);
void anim_echanger(Rendu *r);
void anim_image(Rendu *r, const Ciel *c, const Camera *cam, Temps *t);
/* r32 : pour un rendu 3D (RAVE) : la liste des étoiles de l'image, la courbe de tons, le gain de la carte */
typedef struct { float x, y, F; u8 couleur, diffuse; } EtoileVue;
long anim_liste(Rendu *r, const Ciel *c, const Camera *cam, EtoileVue *o, long max, Temps *t);
void anim_tons(u16 *ton16);
float anim_gain_carte(const Rendu *r, float focale);

/* ---- texte (journal) : ajouts dans un tampon, sans printf (même résultat partout) */
typedef struct { char *b; long n, cap; } Texte;
void t_init(Texte *t, long cap);
void t_ajout(Texte *t, const char *s);
void t_entier(Texte *t, long v);
void t_reel(Texte *t, double v, int decimales);
void t_ligne(Texte *t, const char *s);              /* ajoute s puis un retour à la ligne */

/* ---- banc d'essai : tout le déroulé, journal écrit au fur et à mesure (voir banc.c) */
int banc_lancer(void);
/* ---- 0.13 : sonde (animation plein écran, essais pendant l'animation, gels et plantages ; voir sonde.c) */
int sonde_lancer(void);
extern int sonde_visuel;            /* r27 : voir sonde.c */
extern double sonde_ips, sonde_orbite;
extern double sonde_tenue, sonde_etoiles;      /* r36 : part des images à 15 images/s ou plus (%), étoiles dessinées par image, en moyenne */
extern long sonde_reduites;                    /* r36 : l'orbite a dû retirer des étoiles pour tenir 15 images/s : combien il en reste (0 : non) */
extern float sonde_gaz;                        /* r36 : part des taches de gaz dessinées par RAVE, 1 à 0,25 : moins quand la cadence tombe sous 15 images/s */
#define ETOILES_RAVE 150000L                   /* étoiles d'une image dessinée par RAVE, au plus */
extern char sonde_bilan[200];
extern int sonde_passes_max;        /* r23 : 0 = passes d'endurance jusqu'à l'arrêt ; n : l'animation s'arrête seule après n passes */
/* r32 : un autre dessin pour le visuel : ouvrir (1 : prêt, à cette définition), image (0 : perdu, retour au processeur), fermer */
typedef struct {
    int (*ouvrir)(Rendu *r, const Ciel *c, int *W, int *H);
    int (*image)(Rendu *r, const Ciel *c, const Camera *cam, Temps *t);
    void (*fermer)(void);
    const char *nom, *note;                    /* r36 : note : comment il dessine le plus vite, mesuré à l'ouverture */
} Dessin;
extern const Dessin *sonde_dessin;
extern int sonde_rave;              /* r36 : 1 : c'est bien lui qui a dessiné (0 : refusé, le processeur) */
int sonde_performance(void);        /* r23 : « performance max » : le ciel seul, plein écran, jusqu'à l'arrêt */

#endif
