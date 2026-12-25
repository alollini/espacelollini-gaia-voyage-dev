/* Sonde 68k — les vitesses : cinq boucles dont on connaît le nombre d'instructions par tour. */
#ifndef VITESSE68K_H
#define VITESSE68K_H
typedef struct {
    const char *nom, *quoi;
    unsigned int instr;                /* instructions 68k par tour */
    unsigned int octets;               /* octets traités par tour (0 : sans objet) */
    unsigned int (*f)(unsigned int tours);   /* rend une empreinte */
    unsigned int attendu;              /* l'empreinte de 1 000 tours */
} Vitesse;
int v68_liste(const Vitesse **l);
void v68_preparer(unsigned char *m64k);      /* 64 Ko de travail */
#endif
