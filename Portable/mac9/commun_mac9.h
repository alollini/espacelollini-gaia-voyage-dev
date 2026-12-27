/* GaiaVoyage — Mac OS 9 : ce que le banc d'essai et la sonde partagent (0.13) : conversions de texte (UTF-8 vers
   MacRoman pour l'écran, vers l'ASCII pur pour les fichiers), fichiers à côté de l'application, horloge, catalogue
   rangé dans l'application, description de la machine. Pour Retro68 (PowerPC), en-têtes libres « multiversal ». */
#ifndef GV_COMMUN_MAC9_H
#define GV_COMMUN_MAC9_H
#include <Quickdraw.h>
#include <Windows.h>
#include <Menus.h>
#include <Fonts.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Events.h>
#include <Files.h>
#include <Gestalt.h>
#include <Timer.h>
#include <Processes.h>
#include <Memory.h>
#include <ToolUtils.h>
#include <TextUtils.h>
#include <Resources.h>
#if defined(__has_include)
#if __has_include(<QDOffscreen.h>)
#include <QDOffscreen.h>
#endif
#endif
#include "../noyau.h"
#include "../plateforme.h"

extern short volApp;                /* le dossier de l'application : le journal et l'état vont à côté */
extern long dirApp;
extern short volSortie;             /* r27 : où vont le journal et les états : dossier « debug » du volume « Unix »
                                       de l'émulateur s'il existe, sinon à côté de l'application (vrai Mac) */
extern long dirSortie;
extern const char *mac9_sortie;     /* où, en clair, pour le journal */
void mac9_effacer(const char *nom); /* ôte un fichier de ce dossier */
extern int altivec;                 /* 1 si le processeur a AltiVec (Gestalt 'ppcf') */
extern long typeProcesseur;         /* Gestalt 'cput' (0x101 : 601, 0x10C : 7400, 0x112 : 7447…) */

void mac9_demarrer(void);           /* Toolbox, emplacement de l'application, AltiVec */
void pascal_mac(const char *s, Str255 p);   /* UTF-8 -> chaîne Pascal MacRoman (écran) */
long pf_ascii(const char *s, long n, char *d);   /* 0.17 : UTF-8 -> ASCII pur, '\n' -> '\r' (d : 3 n octets) */
void mac9_infos(Texte *t);          /* la machine, au journal */
unsigned long mac9_us(void);        /* r29 : microsecondes, 32 bits du bas */

/* r23 : un seul journal par lancement, « Gaia-r23-AAMMJJHHMMSS.txt » (25 caractères), tous les essais à la suite.
   pf_ecrire("GaiaVoyage journal.txt", …) (animation, performance max) y récrit sa partie ; le banc y ajoute ses lignes. */
extern char mac9_journal[32];
void mac9_journal_nommer(const char *repris);        /* nom d'après l'horloge, ou celui d'un lancement repris */
int mac9_sssi(char *e, int max);                    /* la ligne 'SSSi' de l'émulateur ; 0 sur un vrai Mac */
int mac9_classic(char *macosx, int max);            /* r29 : 1 dans Classic ; la version de Mac OS X, si elle se lit */
int mac9_identite(char *e, int max);                /* r29 : l'émulateur, avec ses mots : 'SSSi' (SSS), ou la première ligne
                                                       de « Ptolemy-Ports.txt » sur le volume Unix (PP) ; 0 : aucun */
void mac9_entete(Texte *t);                          /* r29 : machine, système, émulateur, écran : une ligne « # » chacun */
int mac9_eclat3d(void);                              /* r32 : « 3D brightness » de SSS, en pour cent ; 0 : rien */
int mac9_machine(char *m);                           /* r31 : la machine en un mot (24 caractères) : Sr79pro13tde, Classic */
extern const char *mac9_prefixe;                     /* r29 : devant le nom du journal (« 68k ») */
#define MAC9_RESUME 118                              /* largeur d'une ligne du résumé (r27) */
long mac9_journal_taille(void);                      /* où finira la prochaine ligne ajoutée */
void mac9_journal_ligne_a(long position, const char *t);   /* récrit sur place une ligne du résumé */
void mac9_journal_ajouter(const char *t, long n);    /* du texte à la fin ; la partie suivante commence après lui */
int mac9_existe(const char *nom);                    /* r30 : ce fichier est-il dans le dossier du journal ? */

/* r30 (la sonde seulement) : lance f(arg) ; si f plante, la main revient quand même (essayer.c). Rend 0, ou le numéro de
   l'exception ; « mots » (100 caractères) la dit en une ligne ; t (ou 0) reçoit les registres, pour le journal. */
int mac9_essayer(void (*f)(void *), void *arg, char *mots, Texte *t);
char *mac9_rave(const char *nom);                    /* une fonction de RAVE, cherchée à l'exécution (essai_rave.c) */
int mac9_opengl(long *erreur);                       /* r36 : OpenGL pour Mac OS 9 est-il installé (OpenGLLibrary) ? */
int mac9_composants(Texte *manque, Texte *inutile, Texte *noms);      /* r36 : composants.c : le bilan du Dossier Système */
int rave_prevoir(char *par);                         /* r36 : visuel_rave.c : qui va dessiner, en clair (120 caractères) ; 1 : RAVE */
int rave_dessiner(int (*f)(void), char *par);        /* r36 : f par RAVE si un moteur marche, sinon par le processeur */
void gaia_etape(const char *quoi);                   /* r30 : ce qui commence, dans « Gaia etat.txt » : après un arrêt brutal, on sait où */
/* r30 : le moteur RAVE « RAVEOGL » d'Apple (vendeur 1, moteur 16) ferme l'application dans Classic : les essais le
   laissent de côté (0) ; le dernier essai avant le visuel, à part, le tente (1). */
extern int mac9_raveogl;
int mac9_est_raveogl(const char *nom);

#endif
