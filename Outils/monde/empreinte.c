/* Monde calculé, prototype : temps et empreinte de la création (la même partout, sinon le processeur calcule faux).
   cd Outils/monde && gcc -O2 -ffp-contract=off -w -I../../Portable empreinte.c monde_etoiles.c monde_ciel.c ../../Portable/maths.c -o /tmp/e -lm && /tmp/e
   PowerPC : powerpc-linux-gnu-gcc -static -mcpu=7400, puis qemu-ppc. Attendu partout : étoiles 30456939, carte 02bf59c8. */
#include "noyau.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int monde_etoiles(Ciel *c, int K, float finesse, u32 graine, long mf, long me);
void monde_carte(const float *P, int W, int H, u32 graine, const float *guide, int gw, int gh, float *out);
static u32 crc(const void *p, long n) { u32 c = ~0u; const u8 *b = p; while (n--) { int i; c ^= *b++; for (i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c; }
static double s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + 1e-9 * t.tv_nsec; }
int main(int ac, char **av) { Ciel c; static float P[32]; static float o[512 * 256 * 3]; static u8 q[512 * 256 * 3]; static signed short e[4]; long i, n; double t; FILE *f = fopen("reglages_ciel.txt", "r"); u32 h = 0;
    for (n = 0; fscanf(f, "%f", &P[n]) == 1; n++) ; fclose(f);
    if (ac < 2 || av[1][0] == 'e') { t = s(); monde_etoiles(&c, 16, .11f, 2027, 100000, 1500000);  printf("etoiles %u, %.2f s ; ", c.ne, s() - t);
    for (i = 0; i < (long)c.ne; i++) { u8 b[8]; int j; for (j = 0; j < 3; j++) { b[2*j] = (u8)(c.e[i].q[j] >> 8); b[2*j+1] = (u8)c.e[i].q[j]; } b[6] = c.e[i].m; b[7] = c.e[i].c; h = h * 31 + crc(b, 8); } printf("empreinte %08x\n", h); }
    if (ac < 2 || av[1][0] == 'c') { t = s(); monde_carte(P, 512, 256, 1, 0, 0, 0, o); printf("carte 512x256, %.2f s ; ", s() - t); for (i = 0; i < 512 * 256 * 3; i++) { float v = o[i] > 1 ? 1 : o[i]; q[i] = (u8)(__builtin_sqrt(__builtin_sqrt((double)v)) * 255.f + .5f); } printf("empreinte %08x\n", crc(q, sizeof q)); }
    (void)e; return 0; }
