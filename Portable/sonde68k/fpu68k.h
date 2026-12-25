/* Sonde 68k 3 — le coprocesseur 68881, 68882 ou celui du 68040 : là ou non, sa vitesse, sa précision. */
#ifndef FPU68K_H
#define FPU68K_H
#include "vitesse68k.h"
int f68_utilisable(void);              /* une addition, sous notre vecteur 11 : 1 si elle est faite et juste */
int f68_liste(const Vitesse **l);      /* « instr » : opérations du coprocesseur par tour ; attendu 0 : dépend de la puce */
int f68_bits(void);                    /* bits de mantisse (64 sur la vraie puce, 53 si l'émulateur calcule en double) */
int f68_fonctions(void);               /* combien de fonctions transcendantes sont essayées */
const char *f68_fonction(int i, long *milliemes);     /* son nom ; l'erreur, en millièmes du dernier bit */
#endif
