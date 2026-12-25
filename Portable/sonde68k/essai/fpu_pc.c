/* Sonde 68k 3 — les empreintes attendues des vitesses du coprocesseur, par le même source sur un PC (80 bits du x87) :
     gcc -O1 essai/fpu_pc.c fpu68k.c -o /tmp/fpu_pc -lm && /tmp/fpu_pc
   et sous qemu : m68k-linux-gnu-gcc -O2 -m68020 -static -DS68_SANS_VECTEURS essai/fpu_pc.c fpu68k.c -o /tmp/fpu_q ; qemu-m68k -cpu m68040 /tmp/fpu_q
   Code 1 si une empreinte n'est pas celle du source. */
#include <stdio.h>
#include "../fpu68k.h"
int main(void) {
    const Vitesse *l;
    int n = f68_liste(&l), i, faux = 0;
    for (i = 0; i < n; i++) {
        unsigned int e = l[i].f(1000);
        printf("%-12s %08x attendu %08x\n", l[i].nom, e, l[i].attendu);
        if (l[i].attendu && e != l[i].attendu) faux = 1;
    }
    printf("bits %d\n", f68_bits());
#ifdef __m68k__
    for (i = 0; i < f68_fonctions(); i++) { long m; const char *q = f68_fonction(i, &m); printf("%s %ld milliemes\n", q, m); }
#endif
    return faux;
}
