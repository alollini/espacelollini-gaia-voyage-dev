/* GaiaVoyage — coque Linux de la sonde (0.14) : sans fenêtre, pour les essais (journal et images PPM).
   Usage : ./sonde_linux dossier secondes [perf | une]   (le dossier contient GaiaPetit.bin) */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../noyau.h"
#include "../plateforme.h"

static char dossier[512] = ".";
static int nimages = 0;
static double fin = 20.0, debut = -1.0;

void *pf_alloc(unsigned long n) { return malloc(n); }
void pf_free(void *p) { free(p); }
double pf_secondes(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static void chemin(char *c, const char *nom) { snprintf(c, 1024, "%s/%s", dossier, nom); }
long pf_lire_integre(unsigned char **d) { (void)d; return -1; }
long pf_lire(const char *nom, unsigned char **d) {
    char c[1024]; FILE *f; long n;
    chemin(c, nom);
    if (!(f = fopen(c, "rb"))) return -1;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    *d = (unsigned char *)malloc(n);
    if (!*d || fread(*d, 1, n, f) != (size_t)n) { fclose(f); return -1; }
    fclose(f); return n;
}
void pf_effacer(const char *nom) { remove(nom); }
int pf_ecrire(const char *nom, const char *t, long n) {
    char c[1024]; FILE *f;
    chemin(c, nom);
    if (!(f = fopen(c, "wb"))) return 1;
    fwrite(t, 1, n, f); fclose(f); return 0;
}
void pf_afficher(const unsigned int *im, int w, int h) {   /* une image sur 30 enregistrée (PPM) */
    char c[1024], nom[64]; FILE *f; int i;
    if (nimages++ % 30) return;
    snprintf(nom, sizeof nom, "sonde_%03d.ppm", nimages / 30); chemin(c, nom);
    if (!(f = fopen(c, "wb"))) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) { unsigned char p[3] = { im[i] >> 16, im[i] >> 8, im[i] }; fwrite(p, 1, 3, f); }
    fclose(f);
}
void pf_message(const char *t) { fprintf(stderr, "%s\n", t); }
int pf_interrompu(void) { double t = pf_secondes(); if (debut < 0) debut = t; return t - debut > fin; }
const char *pf_nom(void) { return "Linux (essai, sans fenetre)"; }
void pf_infos(void *t) { t_ligne((Texte *)t, "Machine : serveur d'essai"); }
double pf_vecteurs(long n) { (void)n; return 0.0; }
int pf_essais(const Essai **l) { *l = 0; return 0; }
void pf_empreintes(void *t) { (void)t; }
void pf_ecran(int *w, int *h) { *w = 960; *h = 540; }
void pf_ecran_plein(int *w, int *h, int *f) { *w = 960; *h = 600; *f = 2; }     /* comme un écran de 1920 × 1200 */
unsigned int *pf_image(int w, int h, int k) { (void)w; (void)h; (void)k; return 0; }
double pf_secondes2(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
const char *pf_nom_horloge2(void) { return "CLOCK_REALTIME"; }
const char *pf_note_affichage(void) { return ""; }

int main(int argc, char **argv) {
    if (argc > 1) snprintf(dossier, sizeof dossier, "%s", argv[1]);
    if (argc > 2) fin = atof(argv[2]);
    if (argc > 3 && !strcmp(argv[3], "perf")) return sonde_performance();     /* r23 : ./sonde_linux dossier secondes perf */
    if (argc > 3 && !strcmp(argv[3], "une")) sonde_passes_max = 1;            /* une passe, puis fin (enchaînement) */
    return sonde_lancer();
}
