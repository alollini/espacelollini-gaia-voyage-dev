/* GaiaVoyage — coque Linux du noyau portable (0.13) : sans fenêtre ; sert aux essais (journal et images PPM).
   Usage : ./banc_linux [dossier]   (le dossier contient GaiaPetit.bin ; le journal et les images y sont écrits) */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../noyau.h"
#include "../plateforme.h"

static char dossier[512] = ".";
static int nimages = 0;

void *pf_alloc(unsigned long n) { return malloc(n); }
void pf_free(void *p) { free(p); }
double pf_secondes(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static void chemin(char *c, const char *nom) { snprintf(c, 1024, "%s/%s", dossier, nom); }
long pf_lire_integre(unsigned char **d) { (void)d; return -1; }   /* données à côté du programme */
long pf_lire(const char *nom, unsigned char **d) {
    char c[1024]; FILE *f; long n;
    chemin(c, nom);
    if (!(f = fopen(c, "rb"))) return -1;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    *d = (unsigned char *)malloc(n);
    if (!*d || fread(*d, 1, n, f) != (size_t)n) { fclose(f); return -1; }
    fclose(f); return n;
}
int pf_ecrire(const char *nom, const char *t, long n) {
    char c[1024]; FILE *f;
    chemin(c, nom);
    if (!(f = fopen(c, "wb"))) return 1;
    fwrite(t, 1, n, f); fclose(f); return 0;
}
void pf_afficher(const unsigned int *im, int w, int h) {   /* une image sur 25 enregistrée (PPM) */
    char c[1024], nom[64]; FILE *f; int i;
    if (nimages++ % 25) return;
    snprintf(nom, sizeof nom, "image_%03d_%dx%d.ppm", nimages / 25, w, h); chemin(c, nom);
    if (!(f = fopen(c, "wb"))) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) { unsigned char p[3] = { im[i] >> 16, im[i] >> 8, im[i] }; fwrite(p, 1, 3, f); }
    fclose(f);
}
void pf_message(const char *t) { fprintf(stderr, "%s\n", t); }
int pf_interrompu(void) { return 0; }
const char *pf_nom(void) { return "Linux (essai, sans fenêtre)"; }
void pf_infos(void *t) {
    FILE *f = fopen("/proc/cpuinfo", "r"); char l[256];
    if (f) {
        while (fgets(l, sizeof l, f)) if (!strncmp(l, "model name", 10)) { char *p = strchr(l, ':');
            if (p) { l[strcspn(l, "\n")] = 0; t_ajout((Texte *)t, "Processeur :"); t_ligne((Texte *)t, p + 1); } break; }
        fclose(f);
    }
}
double pf_vecteurs(long n) { (void)n; return 0.0; }

int main(int argc, char **argv) {
    if (argc > 1) snprintf(dossier, sizeof dossier, "%s", argv[1]);
    return banc_lancer();
}
