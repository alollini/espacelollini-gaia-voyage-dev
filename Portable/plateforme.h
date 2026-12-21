/* GaiaVoyage — ce que chaque plateforme fournit au noyau portable (Mac OS 9, Windows, Linux). */
#ifndef GV_PLATEFORME_H
#define GV_PLATEFORME_H

void *pf_alloc(unsigned long n);                    /* mémoire (0 si impossible) */
void pf_free(void *p);
double pf_secondes(void);                           /* horloge fine (secondes, origine quelconque) */
long pf_lire(const char *nom, unsigned char **donnees);   /* fichier posé à côté du programme ; taille ou -1 */
long pf_lire_integre(unsigned char **donnees);      /* catalogue réduit de la plateforme. r23, Mac OS 9 : l'entrée
                                                       « petit » de TEST.dataset, posé à côté de l'application
                                                       (avant : ressource 'GVdt') ; taille, ou négatif : -1 absent,
                                                       -2 abîmé ou incomplet, -3 sans entrée « petit », -4 mémoire */
void pf_effacer(const char *nom);                   /* r27 : ôte un fichier d'état devenu inutile (fin normale) */
int pf_ecrire(const char *nom, const char *texte, long n); /* fichier texte à côté du programme (remplacé) ;
                                                       le texte est en UTF-8 avec des \n : la plateforme convertit */
void pf_afficher(const unsigned int *image, int w, int h); /* image 0x00RRGGBB, affichée en haut à gauche */
void pf_message(const char *texte);                 /* ligne d'état (étape en cours) */
int pf_interrompu(void);                            /* traite les événements ; 1 si l'utilisateur veut arrêter */
void pf_infos(void *texte);                         /* ajoute au journal (Texte *) la description de la machine */
const char *pf_nom(void);                           /* « Mac OS 9 (PowerPC) », « Windows (x86-64) »… */
/* calcul vectoriel (AltiVec, SSE) : millions d'opérations par seconde sur n tours, ou 0 si absent */
double pf_vecteurs(long n);

/* ---- 0.13 : la sonde (animation plein écran, essais pendant l'animation, journal ; d'abord Mac OS 9) */
typedef struct {
    const char *nom, *unite;    /* « QuickDraw, lignes », « M lignes/s » */
    double par_tour;            /* unités de travail par tour (millions : le journal donne des millions par seconde) */
    unsigned long (*tranche)(long n);   /* n tours ; renvoie une empreinte (la même à chaque passe si tout va bien) */
} Essai;
int pf_essais(const Essai **liste);                 /* essais propres à la plateforme (68k, QuickDraw, AltiVec…) */
double pf_secondes2(void);                          /* 0.14 : seconde horloge, indépendante (Mac : TickCount) */
const char *pf_nom_horloge2(void);
int sonde_etape(const char *nom);                   /* fourni par la sonde : étape risquée annoncée sur le disque ;
                                                       0 si elle a planté au passage précédent (à sauter) */
void pf_empreintes(void *texte);                    /* empreintes propres (estimations fres, AltiVec…) au journal */
void pf_ecran(int *w, int *h);                      /* taille de l'image animée (plein écran, au plus 960 × 540) */
const char *pf_note_affichage(void);               /* r25 : une ligne pour le journal (voie d'affichage choisie), ou "" */
void pf_ecran_plein(int *w, int *h, int *facteur);  /* r23 : « performance max » : tout l'écran, sans texte ; au-delà
                                                       de 960 × 540, l'image calculée a la moitié de sa taille et
                                                       chaque point en couvre 2 × 2 à l'écran (facteur 2) */
unsigned int *pf_image(int w, int h, int k);        /* tampon d'image k (0, 1) dans la mémoire de l'affichage (pas
                                                       de recopie avant l'affichage), ou 0 : le noyau alloue le sien */

#endif
