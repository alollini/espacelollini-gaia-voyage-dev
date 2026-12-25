/* Sonde 68k — le cœur sous Linux 68k (qemu-m68k), sans le groupe des exceptions ni ceux nommés à la suite (qemu 8.2 n'a
   pas CAS2 en mode utilisateur, et se plante sur PACK) :
     m68k-linux-gnu-gcc -O2 -m68020 -DS68_SANS_VECTEURS -static essai/linux68k.c coeur68k.c -o /tmp/s68/linux68k
     qemu-m68k -cpu m68040 /tmp/s68/linux68k /tmp/s68/cas68k.dat multi > /tmp/s68/qemu.txt */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include "../coeur68k.h"
void s68_sortie(const char *t, long n) { fwrite(t, 1, (size_t)n, stdout); }
void s68_code_neuf(void *p, long n) { __builtin___clear_cache((char *)p, (char *)p + n); }
int s68_arret(void) { return 0; }
u32 s68_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u32)t.tv_sec * 1000000u + (u32)(t.tv_nsec / 1000); }
int main(int c, char **v) {
    static u8 dat[2000000];
    const S68Groupe *g;
    long n = (long)fread(dat, 1, sizeof dat, fopen(v[1], "rb"));
    static u8 m[S68_MEMOIRE];                                 /* (adresse basse, comme sur un Mac : drapeau N de move.l a0,(a0)+) */
    mprotect((void *)((unsigned long)m & ~8191UL), S68_MEMOIRE + 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
    int i, k;
    n = s68_ouvrir(dat, n, m);
    s68_fpu = 1;
    printf("# ShapeShift Probe 68k 1.0\n# processeur qemu-m68k (utilisateur)\n# start cases=%ld crc=%08x\n", n, s68_crc());
    if (n < 0) return 1;
    k = s68_groupes(&g);
    for (i = 0; i < k; i++) {
        int j, sauter = g[i].risque & 2;
        for (j = 2; j < c; j++) if (!strcmp(v[j], g[i].nom)) sauter = 1;
        if (!sauter) fprintf(stderr, "%s : %ld instables\n", g[i].nom, s68_groupe(i));
    }
    fflush(stdout); printf("# done\n");
    return 0;
}
