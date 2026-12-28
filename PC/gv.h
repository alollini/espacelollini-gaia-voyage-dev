/* GaiaVoyage — version Windows et Linux : déclarations communes.
   Portage en C de l'app Mac (fichiers .swift de Sources) : mêmes réglages, mêmes données, mêmes calculs ; le rendu passe par
   sokol_gfx (Direct3D 11 sous Windows, OpenGL 4.3 sous Linux) au lieu de Metal. Les shaders (PC/shaders) sont la
   traduction de Sources/GaiaVoyage.metal, compilés au lancement comme sur le Mac. */
#ifndef GV_H
#define GV_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <math.h>
#ifdef _WIN32
/* chemins en UTF-8 partout : sous Windows, fopen passe par _wfopen (windows.c), sinon un dossier au nom accentué
   (C:\Users\Hélène\…) serait illisible */
FILE *pf_fopen(const char *chemin, const char *mode);
#define fopen pf_fopen
#endif

#define GV_VERSION_PC "r40"                 /* r23 : même numéro partout (« GaiaVoyage rNN ») */

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---------------------------------------------------------------- vecteurs (double précision, comme SIMD3<Double>) */
typedef struct { double x, y, z; } V3;
static inline V3 v3(double x, double y, double z) { V3 v = { x, y, z }; return v; }
static inline V3 v3_add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 v3_sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 v3_mul(V3 a, double k) { return v3(a.x * k, a.y * k, a.z * k); }
static inline double v3_dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 v3_cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline double v3_len(V3 a) { return sqrt(v3_dot(a, a)); }
static inline V3 v3_norm(V3 a) { double l = v3_len(a); return l > 0 ? v3_mul(a, 1.0 / l) : a; }
/* rotation de v d'un angle a (rad) autour de l'axe unité k (formule de Rodrigues ; comme simd_quatd(angle:axis:).act) */
static inline V3 v3_tourner(V3 v, V3 k, double a) {
    double c = cos(a), s = sin(a);
    return v3_add(v3_add(v3_mul(v, c), v3_mul(v3_cross(k, v), s)), v3_mul(k, v3_dot(k, v) * (1 - c)));
}
static inline double lisse01(double x) { double t = x < 0 ? 0 : (x > 1 ? 1 : x); return t * t * (3 - 2 * t); }
static inline double borne(double x, double a, double b) { return x < a ? a : (x > b ? b : x); }

typedef struct { float x, y, z, w; } F4;
typedef struct { uint32_t x, y, z, w; } U4;
static inline F4 f4(double x, double y, double z, double w) { F4 v = { (float)x, (float)y, (float)z, (float)w }; return v; }

#define PC_PAR_AL (1.0 / 3.26156)
#define RSOL_PC 2.2546e-8
#define MAX_COMPLEMENT 600000

/* ---------------------------------------------------------------- aléatoire (graine posée au lancement) */
void alea_graine(uint64_t g);
double alea01(void);                              /* [0, 1[ */

/* ---------------------------------------------------------------- réglages (reglages.txt ; voir Reglages.swift) */
typedef struct {
    double magnitudeLimite, gainDiffus, sigmaCoeur, halo1Poids, halo1Sigma, halo2Poids, halo2Sigma;
    double haloLum, haloLumRef, haloLumMax, contraste, saturation, rougeur, diametreMax, tailleRefAL, seuil, champ;
    double luminosite;
    char langue[8];
    double imagesParSeconde, qualite, definitionMax, etoilesMax, tachesMax;
    double aigrettes, aigrettesLongueur, aigrettesMagnitude, aigrettesAngle, saturationHalos, trainee;
    double halosJeu;                  /* r23 : 1 = halos selon les règles du jeu de données ; 0 = toutes les étoiles */
    double poidsEtoiles, poidsCielProfond, poidsTrousNoirs, poidsSystemes, reflets, refletsMagnitude;
    double complement, complementRayonAL, complementCelluleAL, extinctionKpc;
    double voieLactee, centreGalactique, voieLacteeCouleur, voieLacteeDecalage, voieLacteeRayonAL, halpha;
    double etoilesResolues, tailleEtoiles, opaciteGlobe, globeBrule, trousNoirs, trousNoirsStyle, trousNoirsEclat;
    double bandeau, bandeauMesures, nebuleuses, nebuleusesPas, nebuleusesGaz;
    double obturateur, vitesseDepartAL, vitesseMaxAL, acceleration, dureeContemplation, dureeVirage;
    double ralentiEtoiles, lointains, texte, tailleTexte;
    double arcMax, inclinaison;          /* 0.20 : trajectoires en arc, roulis dans les virages */
} Reglages;
void reglages_defaut(Reglages *r);
void reglages_lire(Reglages *r, const char *chemin);          /* garde les valeurs par défaut si absent */
/* inscrit « cle = valeur  # commentaire » dans reglages.txt (touches L et flèches de l'app) */
void reglages_enregistrer(const char *chemin, const char *cle, const char *valeur, const char *commentaire);

/* ---------------------------------------------------------------- langues (langues.txt ; voir Langue.swift) */
void langue_charger(const char *chemin);
void langue_choisir(const char *code);    /* en, fr, es, de, it ; auto = langue du système */
void langue_suivante(void);
const char *langue_code(void);
const char *langue_nom(void);
const char *L(const char *fr);            /* texte dans la langue courante (clé : le texte français) */
/* L avec %1, %2, %3 remplacés (0 = absent) ; renvoie out */
char *Lf(char *out, size_t n, const char *fr, const char *a1, const char *a2, const char *a3);
char *nombre(char *out, size_t n, double x);           /* 8 839,5 ; 8,839.5 ; 8.839,5 (selon la langue) */
char *nombre1(char *out, size_t n, double x);          /* un chiffre après la virgule */
char *texte_al(char *out, size_t n, double al);        /* AL, UA ou km */
char *texte_grand(char *out, size_t n, double x);      /* 5,7 milliards de… */
char *texte_duree(char *out, size_t n, double jours);  /* 172,8 jours ; 3,6 ans */

/* ---------------------------------------------------------------- destinations (destinations.txt ; voir Ciel.swift) */
typedef struct {
    char nom[64];
    double rayon, bv, mv, masse, a, periode, vuePropre;
    int serree;
} Composante;

typedef struct {
    char nom[96], type[32], compagnon[96];
    V3 centre;
    double distanceAL, vue, rayon, bv, mv, masse, periode;
    uint32_t motCatalogue;
    double mCatalogue;
    Composante comp[2];
    int ncomp;
    double vuePropre;
    int vueAuto;
} Destination;

int destinations_lire(const char *chemin, double champ, double taille, Destination **out);   /* nombre lu */
double mv_ensemble(const Destination *d);
int est_systeme(const Destination *d);
const char *libelle(const Destination *d);
void positions_systeme(const Destination *d, const V3 *dirs, int ndirs, V3 *out);   /* 1 + ncomp positions */
double etendue_systeme(const Destination *d);
double fraction_etoile(double masse, double taille);
double fraction_ombre(double masse);
double rayon_trou_noir(double masse);
int style_trou_noir(double masse, double reglage);

/* ---------------------------------------------------------------- catalogue (ciel.bin, version 5 ; voir Ciel.swift) */
typedef struct {
    uint8_t *bloc;                    /* le fichier entier, en mémoire */
    size_t taille;
    int ne, ng, nf;
    /* blocs lus tels quels par le GPU (adresses dans le bloc) */
    const uint8_t *lut, *fdl, *etoiles, *feuillesGPU, *rayons, *tablesGPU, *galaxiesFichier;
    float *galaxies;                  /* 12 flottants par galaxie (n, a, b en float4 ; f, c, x dans les w) */
    /* côté processeur */
    V3 *centres, *centresEtoiles;
    double *rayonsFeuilles, *dispersions;
    uint32_t *nombres, *debuts;
    uint8_t *diffuses;
    uint16_t *tables;                 /* 32 par feuille */
    float *lumieres;                  /* 32 par feuille */
    uint8_t *couleursLueur;           /* 32 par feuille */
    float *centresF;                  /* 3 par feuille (flottants 32 bits, comme le GPU) */
    float *demiCotes;
    float couleurs[256][3];           /* table des couleurs (côté processeur) */
    float densiteLocale, partNainesBlanches, catalogueLimite, precisionBrillantes, precisionFaibles;
} Ciel;
int ciel_ouvrir(Ciel *c, uint8_t *d, size_t t);            /* d : l'entrée « ciel » du jeu (gardée par c) ; 0 si tout va bien */
void ciel_liberer_fichier(Ciel *c);                        /* après l'envoi au GPU : seuls restent les tableaux */
int ciel_jumeau(const Ciel *c, V3 p, double M, double rayon, double tol, V3 *pOut, uint32_t *motOut, double *Mout);

typedef struct { V3 pos, droite, haut, avant; } Camera;
/* ---------------------------------------------------------------- nébuleuses (nebuleuses.bin, version 3) */
typedef struct { F4 v[12]; } ParamNebuleuse;   /* centre, est, nord, visee, bmin, bmax, forme, epaisseur, ell0-2, rendu */
typedef struct {
    char nom[64];
    ParamNebuleuse p;
    int w, h, nmips;
    uint8_t *pixels;                  /* RGBA8 sRGB, tous les niveaux à la suite */
    size_t taille;
    V3 sphereCentre;
    double sphereRayon;
} Nebuleuse;
typedef struct {
    Nebuleuse *l;
    int n, nb, nmipsBruit;
    uint8_t *bruit;                   /* nb³ octets, puis les niveaux réduits */
    size_t tailleBruit;
} Nebuleuses;
/* ---- r34 : le gaz (gaz.c, Donnees/nebules.bin), qui remplace ces volumes sauf si nebuleuses_gaz = 0 */
#define GAZ_TACHES 2000               /* par nébuleuse, au plus (r36 : chacune son nombre) */
#define GAZ_MAX 10000                 /* taches par image */
#define GAZ_F 12                      /* flottants par tache */
#define GAZ_OPACITE 0.9
#define GAZ_TEX 4.0                   /* lumière d'un texel blanc (TEX dans gaz.py) */
typedef struct { V3 c; double R, lum, flou; int nt; const uint8_t *t; float poids[GAZ_TACHES + 1]; } Nuage;
typedef struct { Nuage *l; int n; uint8_t *d; uint8_t *pixels; int cote, nmips; size_t taille; float allonge[64]; } Gaz;
int gaz_lire(Gaz *g, const char *chemin);
int gaz_image(const Gaz *g, const Camera *cam, double W, double H, double focale, double eclat, double part, int calques, float *o, int max, double devant[2]);
int nebuleuses_lire(Nebuleuses *n, uint8_t *d, size_t t);   /* d : l'entrée « nebuleuses » (libérée ici) ; 0 si tout va bien */

/* ---------------------------------------------------------------- jeux de données (jeu.c ; NOM.dataset, conteneur GVDS) */
#define JEUX_N 4                      /* TEST, MINIMAL, MEDIUM, ENORME : toujours dans cet ordre, touches 1 à 4 */
#define JEU_ENTREES_MAX 24
#define JEU_BULLES_MAX 256
#define JEU_REVISION_MIN 2            /* r23 : règles dans le jeu, table de luminosité étendue */
extern const char *const JEUX_NOMS[JEUX_N];
typedef struct { char nom[25], format[13]; uint64_t pos, taille; uint32_t crc; } JeuEntree;
typedef struct {
    char chemin[1200], nom[33];
    int revision, n;
    double mo;                        /* taille du fichier (Mo) */
    JeuEntree e[JEU_ENTREES_MAX];
    /* règles (entrée « regles » ; voir Outils/fabriquer_datasets.py) */
    double cadenceMax;                /* images par seconde au plus ; r40 : lu, plus suivi (cadence_classe) */
    double haloBV, haloAbsolue, haloMag;      /* halos : plus bleue que, plus lumineuse que, plus brillante à l'écran que */
    double complement;                /* densité du complément (1 = réelle) */
    double compMag, compSoleil, compAbsolue, compBulle;   /* ce que le catalogue du jeu a gardé de Gaia DR4 */
    int nbulles;
    float bulles[JEU_BULLES_MAX][3];  /* centres des bulles gardées autour des destinations (pc) */
} Jeu;
typedef struct { int etat; double mo; } JeuVu;            /* etat : 0 bon, 1 absent, 2 abîmé, 3 trop ancien, 4 sans catalogue */
int jeu_ouvrir(Jeu *j, const char *chemin);
uint8_t *jeu_lire(const Jeu *j, const char *nom, const char *format, size_t *taille);   /* malloc ; 0 : absente ou abîmée (CRC) */
void jeux_chercher(const char *dossier, JeuVu vus[JEUX_N]);
int jeu_automatique(const JeuVu vus[JEUX_N], int niveau);
int jeu_dernier(const char *dossier);
void jeu_retenir(const char *dossier, int i);
int jeux_question(const JeuVu vus[JEUX_N], const char *dossier, int *defaut);
const char *jeu_raison(int etat);
int jeux_lignes(const JeuVu vus[JEUX_N], int defaut, char lignes[][160], int ligneJeu[], int *nvalides);

/* ---------------------------------------------------------------- caméra et voyage (voir Voyage.swift) */
/* 0.20 : arc de Bézier du second degré, écrit depuis l'arrivée E : B(w) = E + w² a + 2 w (1 - w) b, a = S - E,
   b = C - E (S départ, C point de contrôle) ; w = 1 au départ, 0 à l'arrivée ; table : longueur restante aux
   nœuds w = k / 64 */
typedef struct { V3 E, a, b; double longueur, table[65]; } Trajet;   /* (Arc : nom pris par Windows) */
int nebuleuse_visible(V3 c, double R, const Camera *cam, double tanX, double tanY);

enum { PH_CONTEMPLATION, PH_VIRAGE, PH_VOYAGE };
typedef struct {
    Destination *dest;
    int ndest;
    Reglages r;
    int phase, ici, suivante;
    double t;
    Camera cam;
    int recents[6], nrecents;
    int saut;
    V3 orbiteDepart, orbiteAxe;
    double orbiteAngle, orbiteSens;          /* r36 : sens : 1 ou -1 (voir regard, voyage.c) */
    V3 *normales; uint8_t *aNormale;          /* normale du disque de chaque trou noir (fixée à l'approche) */
    V3 avant0, avant1, axeVirage;
    Trajet arc;                              /* 0.20 : trajectoire du voyage (un seul arc) */
    int arcPret;                             /* arc préparé au début du virage (on se tourne vers son départ) */
    double alphaArc, omegaPic, roulisMax;    /* écart à la ligne droite ; vitesse de virage maximale ; roulis */
    V3 droiteBase;                           /* droite de la caméra sans le roulis */
    double longueur, s, vitesse, v0a, v0b, arretVoyage, dureeIci;
    int traverseeActive, etapesT[4], etapeT, sansArret;
    V3 pointSoleil;
    int enSaut;
    double dureeArrivee;                     /* < 0 : aucune */
    V3 (*plans)[4]; uint8_t *aPlan;          /* plan des orbites des systèmes : e1, e2, loin, loin2 */
    int sac[64], nsac;
    int curseurs[3];
} Voyage;
void voyage_creer(Voyage *v, Destination *d, int n, const Reglages *r);
void voyage_liberer(Voyage *v);
void voyage_avance(Voyage *v, double dt);
void voyage_passer(Voyage *v);
const char *voyage_aller_suivant(Voyage *v, char famille);   /* 's', 'n', 't' ; 0 si aucune */
void voyage_recommencer(Voyage *v);
int voyage_basculer_traversee(Voyage *v);
V3 voyage_normale_disque(Voyage *v, int i);
int voyage_positions_etoiles(Voyage *v, int i, double temps, V3 *out);   /* nombre de positions */
double voyage_opacite_texte(const Voyage *v);
/* annonces : complet = app d'essai (comme le Mac) ; sinon (économiseur) : le nom, et la distance restante en route */
int voyage_lignes(const Voyage *v, int complet, char lignes[][160], int max);
void voyage_etape(const Voyage *v, char *out, size_t n);

/* ---------------------------------------------------------------- qualité (voir Materiel.swift) */
typedef struct {
    int n;
    double etoiles;
    int lignes;
    double complement;
    int nebLignes;
    double nebPas;
    int halpha, effets, lentillePas, detailEtoile;
} Niveau;
extern const Niveau NIVEAUX[10];
double puissance_estimee(const char *nomGPU);     /* 1 = Apple M4 à 10 cœurs graphiques */
int niveau_depart(double puissance);

/* ---------------------------------------------------------------- cadence (r39 ; commun.c) */
/* L'écran montre hz images par seconde (0 : inconnu) ; le plafond en veut une toutes les iv secondes (0 : pas de
   plafond). Quand l'un tombe juste sur l'autre (30 sur 60, 60 sur 120), l'échange des images attend « pas »
   rafraîchissements de l'écran : le rythme est exact, sans à-coup. Sinon l'enveloppe dort entre deux images, comme avant
   la r39. Deux garde-fous, relus chaque seconde, ramènent au sommeil pour le reste de la séance (libre) : 1. l'échange
   n'attend pas l'écran (rendu par le processeur, synchronisation coupée dans le pilote) : trop d'images ; 2. il attend
   plus que prévu (l'écran va moins vite qu'annoncé : rythme variable d'un portable) : trop peu d'images alors que plus de
   la moitié du temps passe dans l'échange. Une carte débordée peut donner le même signe : tant pis, au premier doute on
   revient à la façon d'avant la r39, qui a fait ses preuves ; le filet de sécurité (rendu.c) fait le reste. */
typedef struct { double hz, prochaine, depuis, echange; long images; int pas, exact, libre; } Cadence;
int cadence_pas(Cadence *c, double iv);                    /* avant l'échange : rafraîchissements à attendre (1 à 4) */
/* après l'échange, fini à l'instant t et qui a duré dansEchange secondes : secondes à dormir */
double cadence_attente(Cadence *c, double iv, double t, double dansEchange);

/* ---------------------------------------------------------------- images par seconde et régulateur (r40 ; commun.c ; Materiel.swift) */
/* Alex, 28 déc. 2026 : les images par seconde ne dépendent plus du jeu de données mais de la classe de performance (le
   niveau lu à l'écran) et de l'écran : niveaux 7 à 10 : 50 ou 60 ; 3 à 6 : 24 à 30 ; 1 et 2 : 20 ; 0 : 15 ; toujours un diviseur du rythme
   de l'écran quand il y en a un qui convient. « Au-dessus de la performance souhaitée, un peu plus d'étoiles ; en
   dessous, moins » : dans un niveau, le nombre d'étoiles lues par image (plafond) se règle seul, entre un plancher (la
   moitié du plafond du niveau d'en dessous) et le plafond du niveau ; au plancher et encore trop lent : le niveau d'en
   dessous. */
double cadence_classe(int niveau);                 /* 15, 20, 30 ou 60 ; niveau de -1 à 9 (à l'écran : 0 à 10) */
double cadence_ecran(double nominale, double hz);  /* la même, ajustée à un écran qui montre hz images par seconde (0 : inconnu) */
typedef struct {
    int niveau;                                    /* -1 à 9 : images par seconde voulues, et finesse (NIVEAUX, -1 comme 0) */
    double plafond;                                /* étoiles lues par image, au plus */
    double halos;                                  /* 0 à 3 crans : à chaque cran, moins d'étoiles ont un halo (rendu.c, p13 et p18) */
    double finEchauffement;                        /* pas de jugement avant cet instant (départ, changement, reprise) */
    double attentePlafond, attenteNiveau;          /* secondes d'aisance avant d'essayer plus d'étoiles, ou le niveau au-dessus */
    double essaiDepuis, essaiAvant;                /* essai de 25 % d'étoiles en plus : depuis quand, plafond d'avant */
    double monteeDepuis, avantMontee;              /* dernière montée de niveau : quand, plafond d'avant */
    int basses, lentes, aisees, essai;             /* secondes de suite ; essai en cours : 1 plus d'étoiles, 2 plus de halos */
} Regulateur;
double regul_plancher(int niveau);
void regul_depart(Regulateur *g, int niveau, double plafond, double halos);     /* plafond 0 (rien d'appris) : le plancher du niveau */
/* Une fois par seconde : t, images par seconde mesurées et voulues, étoiles lues à la dernière image. Peut changer
   g->niveau et g->plafond ; rend 1 s'ils sont à mémoriser (ils ont tenu un essai, ou ils viennent de baisser). */
int regul_seconde(Regulateur *g, double t, double ips, double cible, double lues);

/* ---------------------------------------------------------------- plateforme (linux.c, windows.c) */
const char *pf_dossier(void);                     /* dossier du programme (réglages, données) */
double pf_secondes(void);                         /* horloge monotone */
long pf_date_fichier(const char *chemin);         /* date de modification (secondes), -1 si absent */
void pf_journal(const char *ligne);               /* une ligne au journal (et sur la sortie d'erreur) */
const char *pf_langue_systeme(void);              /* « fr », « en »… */
/* dernier niveau de qualité retenu pour ce GPU (niveaux.txt, à côté du programme ; commun.c), -1 sinon */
int pf_lire_niveau(const char *gpu, double *plafond, double *halos);           /* r40 : -1 à 9, ou -2 : rien de noté ; avec le plafond d'étoiles appris */
void pf_ecrire_niveau(const char *gpu, int n, double plafond, double halos);

#endif
