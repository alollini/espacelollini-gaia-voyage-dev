/* Monde calculé, prototype : les mêmes vues avec GaiaPetit.bin et avec le monde calculé, par le noyau de Gaia, inchangé.
   gcc -O2 -ffp-contract=off -w -IPortable Outils/monde/vues.c Outils/monde/monde_etoiles.c Portable/noyau.c Portable/maths.c -o /tmp/vues
   /tmp/vues Portable/GaiaPetit.bin DOSSIER/carte.raw 0.08   -> vueN_reel.ppm, vueN_calc.ppm dans le dossier courant */
#include "noyau.h"
#include "plateforme.h"
#include "maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int monde_etoiles(Ciel *c, int K, float finesse, u32 graine, long mf, long me);
void *pf_alloc(unsigned long n) { return calloc(1, n); } void pf_free(void *p) { free(p); }
double pf_secondes(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + 1e-9 * t.tv_nsec; }
static u32 crc(const void *p, long n) { u32 c = ~0u; const u8 *b = p; while (n--) { int i; c ^= *b++; for (i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c; }
static void compte(const Ciel *c, const char *nom) {
    long h[12] = {0}; u32 i, k; for (i = 0; i < c->nf; i++) for (k = 0; k < c->f[i].n; k++) { const Etoile *e = &c->e[c->f[i].debut + k]; float s = c->f[i].h / 32767.f, x = c->f[i].c[0] + e->q[0] * s, y = c->f[i].c[1] + e->q[1] * s, z = c->f[i].c[2] + e->q[2] * s;
        float m = e->m / 8.f - 14.f + 5.f * (m_log10(m_sqrt(x * x + y * y + z * z) + 1e-3f) - 1.f); int j; if (c->f[i].drap) continue; for (j = 0; j < 12; j++) if (m <= j + 1) h[j]++; }
    printf("%s : %u feuilles, %u etoiles ; vues du Soleil, magnitude <= 2..10 :", nom, c->nf, c->ne); for (i = 1; i < 10; i++) printf(" %ld", h[i]); printf("\n"); }
int main(int ac, char **av) {
    Ciel vrai, calc; FILE *f = fopen(av[1], "rb"); long n; u8 *b; Rendu r; Params p; Camera cam; Temps t; int v, q; double t0;
    fseek(f, 0, 2); n = ftell(f); rewind(f); b = malloc(n); fread(b, 1, n, f); fclose(f);
    if (ciel_ouvrir(&vrai, b, n)) return 1;
    calc = vrai; t0 = pf_secondes(); q = monde_etoiles(&calc, 16, (float)atof(av[3]), 2027, 400000, 6000000); t0 = pf_secondes() - t0;
    { u8 *carte = malloc(1024 * 512 * 3); FILE *g = fopen(av[2], "rb"); fread(carte, 1, 1024 * 512 * 3, g); fclose(g); calc.carte = carte; }
    compte(&vrai, "reel  "); compte(&calc, "calcule"); printf("amas %d ; temps %.3f s ; empreinte etoiles %08x\n", q, t0, crc(calc.e, calc.ne * 8L));
    memset(&p, 0, sizeof p); p.W = 960; p.H = 540; p.champ = 75; p.magLimite = 8.6f; p.budget = 600000; p.K = 16; p.ciel = 1; p.lueurs = 1;
    { static const float vues[6][5] = {{0, 0, 0, 0, 0}, {0, 0, 0, 80, 0}, {0, 0, 0, 205, -15}, {0, 0, 0, 290, -5}, {0, 0, 0, 150, 40}, {600, -500, 250, 45, -20}};
      for (v = 0; v < 6; v++) for (q = 0; q < 2; q++) { char nom[64]; float pos[3]; int i; Rendu rr; memset(&rr, 0, sizeof rr); if (rendu_creer(&rr, &p)) return 2;
        for (i = 0; i < 3; i++) pos[i] = vues[v][i]; camera_direction(&cam, pos, vues[v][3], vues[v][4]); for (i = 0; i < 4; i++) rendu_image(&rr, q ? &calc : &vrai, &cam, &t);
        sprintf(nom, "vue%d_%s.ppm", v, q ? "calc" : "reel"); f = fopen(nom, "wb"); fprintf(f, "P6 960 540 255\n"); for (i = 0; i < 960 * 540; i++) { u32 c = rr.image[i]; fputc(c >> 16 & 255, f); fputc(c >> 8 & 255, f); fputc(c & 255, f); } fclose(f); rendu_detruire(&rr); } }
    (void)r; (void)ac; return 0; }
