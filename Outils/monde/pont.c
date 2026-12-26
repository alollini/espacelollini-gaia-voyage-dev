/* Monde calculé : monde.c appelé depuis Python (fabriquer_monde.py) et essayé en ligne de commande (essai_monde.c). */
#include "monde.h"
#include "plateforme.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
void *pf_alloc(unsigned long n) { return calloc(1, n); }
void pf_free(void *p) { free(p); }
double pf_secondes(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
int pont_carte(const u8 *m, long n, u8 *sortie, u32 *empreintes) {
    static Ciel c;
    MondeBilan b;
    int e = monde_creer(&c, m, n, 1, 0, &b);
    if (e) return e;
    empreintes[2] = b.e_etoiles; empreintes[3] = b.e_carte; empreintes[5] = b.e_nebules;
    monde_detruire(&c);
    e = monde_creer(&c, m, n, 0, 0, &b);
    if (e) return e;
    empreintes[0] = b.e_etoiles; empreintes[1] = b.e_carte; empreintes[4] = b.e_nebules;
    memcpy(sortie, c.carte, (unsigned long)c.cw * c.ch * 3);
    monde_detruire(&c);
    return 0;
}
