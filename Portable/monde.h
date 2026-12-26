/* Gaia r32 : le monde calculé. Au lieu d'un catalogue, des mesures (Monde.bin, 130 Ko : populations et amas mesurés dans Gaia,
   nos grands nuages, les étoiles les plus brillantes) et des procédures : le même monde à chaque lancement et sur toute machine.
   docs/manual.txt § 12. */
#ifndef GV_MONDE_H
#define GV_MONDE_H
#include "noyau.h"

typedef struct {
    long nebules;                                   /* nébuleuses, dont T.nm vraies */
    long vraies, champ, amas, d_amas, complexes;    /* étoiles vraies, calculées, d'amas ; amas ; pouponnières */
    double t_etoiles, t_carte;                      /* secondes */
    u32 e_nebules;
    u32 e_etoiles, e_carte;                         /* empreintes (CRC-32) : les mêmes partout, ou le processeur calcule faux */
    long octets;                                    /* mémoire gardée */
} MondeBilan;

/* Remplit c (étoiles, feuilles, branches, carte) d'après Monde.bin (gros : 0 = réglage courant ; 1 = petit, pour l'essai rapide et
   les machines sans mémoire). avance(pour cent) est appelée pendant le calcul ; elle peut rendre 1 pour arrêter.
   0 : bien ; 1 : Monde.bin illisible ; 2 : mémoire ; 3 : arrêté. */
int monde_creer(Ciel *c, const u8 *mesures, long taille, int petit, int (*avance)(int), MondeBilan *b);
void monde_detruire(Ciel *c);
/* sonde.c : le ciel commun à tous les essais, fait une fois (0 : bien) ; sonde_ciel_rendre avant de le refaire */
int sonde_ciel(Ciel *c, const char **source, int petit, int (*avance)(int), MondeBilan *b);
void sonde_ciel_rendre(void);
u32 monde_attendu(int petit, int quoi);             /* quoi : 0 étoiles, 1 carte, 2 nébuleuses ; les empreintes justes (Monde.bin ; calculées sur x86, vérifiées sur PowerPC) */
#endif
