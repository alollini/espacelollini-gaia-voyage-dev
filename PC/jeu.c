/* GaiaVoyage (Windows, Linux) — jeux de données « NOM.dataset » (conteneur GVDS, version 1 : disposition en tête de
   Outils/faire_dataset.py). r23 : les données ne sont plus dans le paquet de l'application ; elle lit le jeu posé à
   côté d'elle (TEST, MINIMAL, MEDIUM ou ENORME) et ses règles (entrée « regles » : cadence, halos, complément).
   Même lecture que Sources/Jeu.swift. */
#include "gv.h"
#include <stdlib.h>
#include <string.h>

const char *const JEUX_NOMS[JEUX_N] = { "TEST", "MINIMAL", "MEDIUM", "ENORME" };

static uint32_t table_crc[256];
static uint32_t crc32_suite(uint32_t c, const uint8_t *p, size_t n) {
    if (!table_crc[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            table_crc[i] = v;
        }
    c = ~c;
    while (n--) c = table_crc[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return ~c;
}
static uint32_t u32(const uint8_t *b) { return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
static uint64_t u64(const uint8_t *b) { return u32(b) | (uint64_t)u32(b + 4) << 32; }

static int aller(FILE *f, uint64_t pos) {
#ifdef _WIN32
    return _fseeki64(f, (long long)pos, SEEK_SET);
#else
    return fseeko(f, (off_t)pos, SEEK_SET);
#endif
}
static uint64_t taille_fichier(FILE *f) {
#ifdef _WIN32
    if (_fseeki64(f, 0, SEEK_END)) return 0;
    long long t = _ftelli64(f);
#else
    if (fseeko(f, 0, SEEK_END)) return 0;
    off_t t = ftello(f);
#endif
    return t > 0 ? (uint64_t)t : 0;
}

static const JeuEntree *entree(const Jeu *j, const char *nom) {
    for (int i = 0; i < j->n; i++) if (!strcmp(j->e[i].nom, nom)) return &j->e[i];
    return 0;
}

uint8_t *jeu_lire(const Jeu *j, const char *nom, const char *format, size_t *taille) {
    const JeuEntree *e = entree(j, nom);
    *taille = 0;
    if (!e || (format && strcmp(e->format, format)) || e->taille == 0 || e->taille > (uint64_t)(SIZE_MAX / 2)) return 0;
    FILE *f = fopen(j->chemin, "rb");
    if (!f) return 0;
    uint8_t *b = malloc((size_t)e->taille);
    int ok = b && !aller(f, e->pos) && fread(b, 1, (size_t)e->taille, f) == (size_t)e->taille
             && crc32_suite(0, b, (size_t)e->taille) == e->crc;
    fclose(f);
    if (!ok) { free(b); return 0; }
    *taille = (size_t)e->taille;
    return b;
}

/* règles par défaut : celles de MEDIUM (tout Gaia DR4 « 14M », 30 images/s) */
static void regles_defaut(Jeu *j) {
    j->cadenceMax = 30; j->haloBV = 0.85; j->haloAbsolue = -99; j->haloMag = 3; j->complement = 1;
    j->compMag = 99; j->compSoleil = 0; j->compAbsolue = -99; j->compBulle = 0; j->nbulles = 0;
}

static void regles_lire(Jeu *j, const char *t, size_t n) {
    size_t i = 0;
    while (i < n) {
        char l[160];
        size_t k = 0;
        while (i < n && t[i] != '\n') { if (k < sizeof l - 1) l[k++] = t[i]; i++; }
        i++;
        l[k] = 0;
        char *d = strchr(l, '#');
        if (d) *d = 0;
        char cle[40];
        double a, b, c;
        int lus = sscanf(l, " %39[a-z_] = %lf %lf %lf", cle, &a, &b, &c);
        if (lus < 2) continue;
        if (!strcmp(cle, "bulle")) {
            if (lus == 4 && j->nbulles < JEU_BULLES_MAX) {
                float *q = j->bulles[j->nbulles++];
                q[0] = (float)a; q[1] = (float)b; q[2] = (float)c;
            }
        } else if (!strcmp(cle, "cadence_max")) j->cadenceMax = a;
        else if (!strcmp(cle, "halo_bv")) j->haloBV = a;
        else if (!strcmp(cle, "halo_absolue")) j->haloAbsolue = a;
        else if (!strcmp(cle, "halo_mag")) j->haloMag = a;
        else if (!strcmp(cle, "complement")) j->complement = a;
        else if (!strcmp(cle, "complement_mag")) j->compMag = a;
        else if (!strcmp(cle, "complement_soleil_pc")) j->compSoleil = a;
        else if (!strcmp(cle, "complement_absolue")) j->compAbsolue = a;
        else if (!strcmp(cle, "complement_bulle_pc")) j->compBulle = a;
    }
}

/* 0 : bon. 1 : absent. 2 : pas un jeu, abîmé ou incomplet. 3 : révision trop ancienne. 4 : pas de catalogue lisible
   par cette application (entrée « ciel » au format ciel-5). */
int jeu_ouvrir(Jeu *j, const char *chemin) {
    memset(j, 0, sizeof *j);
    regles_defaut(j);
    snprintf(j->chemin, sizeof j->chemin, "%s", chemin);
    FILE *f = fopen(chemin, "rb");
    if (!f) return 1;
    uint8_t b[64 + 64 * JEU_ENTREES_MAX];
    uint64_t reel = taille_fichier(f);
    int ok = !aller(f, 0) && fread(b, 1, 64, f) == 64 && !memcmp(b, "GVDS", 4) && u32(b + 4) == 1;
    int n = ok ? (int)u32(b + 8) : 0;
    ok = ok && n > 0 && n <= JEU_ENTREES_MAX && fread(b + 64, 1, 64 * (size_t)n, f) == 64 * (size_t)n;
    fclose(f);
    if (!ok) return 2;
    uint32_t crc = u32(b + 56);
    memset(b + 56, 0, 4);
    if (crc32_suite(0, b, 64 + 64 * (size_t)n) != crc || u64(b + 48) != reel) return 2;      /* abîmé, ou tronqué */
    j->revision = (int)u32(b + 12);
    memcpy(j->nom, b + 16, 32);
    j->mo = (double)reel / 1e6;
    j->n = n;
    for (int i = 0; i < n; i++) {
        const uint8_t *t = b + 64 + 64 * i;
        JeuEntree *e = &j->e[i];
        memcpy(e->nom, t, 24); memcpy(e->format, t + 24, 12);
        e->pos = u64(t + 40); e->taille = u64(t + 48); e->crc = u32(t + 56);
        if (e->pos > reel || e->taille > reel - e->pos) return 2;
    }
    if (j->revision < JEU_REVISION_MIN) return 3;
    const JeuEntree *c = entree(j, "ciel");
    if (!c || strcmp(c->format, "ciel-5")) return 4;
    size_t tr;
    uint8_t *r = jeu_lire(j, "regles", "texte", &tr);
    if (!r) return 2;
    regles_lire(j, (const char *)r, tr);
    free(r);
    return 0;
}

/* Les quatre jeux possibles, à côté du programme : présents ? lisibles ? */
void jeux_chercher(const char *dossier, JeuVu vus[JEUX_N]) {
    for (int i = 0; i < JEUX_N; i++) {
        Jeu j;
        char c[1200];
        snprintf(c, sizeof c, "%s/%s.dataset", dossier, JEUX_NOMS[i]);
        vus[i].etat = jeu_ouvrir(&j, c);
        vus[i].mo = j.mo;
    }
}

/* Choix sans question (économiseur, ou un seul jeu) : le jeu voulu pour ce niveau de qualité (0 à 9), sinon le plus
   proche plus petit, sinon le plus proche plus grand. -1 : aucun jeu lisible. */
int jeu_automatique(const JeuVu vus[JEUX_N], int niveau) {
    int voulu = niveau >= 9 ? 3 : (niveau >= 6 ? 2 : (niveau >= 3 ? 1 : 0));     /* r24 : nouvelle échelle (commun.c) */
    for (int i = voulu; i >= 0; i--) if (vus[i].etat == 0) return i;
    for (int i = voulu + 1; i < JEUX_N; i++) if (vus[i].etat == 0) return i;
    return -1;
}

/* dernier jeu choisi dans la fenêtre de choix (jeu.txt, à côté du programme) : -1 si aucun */
int jeu_dernier(const char *dossier) {
    char c[1200], nom[40] = "";
    snprintf(c, sizeof c, "%s/jeu.txt", dossier);
    FILE *f = fopen(c, "r");
    if (!f) return -1;
    if (fscanf(f, " %39[A-Z]", nom) != 1) nom[0] = 0;
    fclose(f);
    for (int i = 0; i < JEUX_N; i++) if (!strcmp(nom, JEUX_NOMS[i])) return i;
    return -1;
}
void jeu_retenir(const char *dossier, int i) {
    char c[1200];
    snprintf(c, sizeof c, "%s/jeu.txt", dossier);
    FILE *f = fopen(c, "w");
    if (!f) return;
    fprintf(f, "%s\n", JEUX_NOMS[i]);
    fclose(f);
}

/* App : faut-il poser la question ? Rend 0 à 3 : un seul jeu et rien d'abîmé, on part avec lui sans question ;
   -1 : montrer la fenêtre (plusieurs jeux lisibles, un fichier abîmé, ou aucun jeu). *defaut : le jeu proposé
   (touche Entrée) : le dernier choisi s'il est toujours là, sinon MINIMAL ou le plus proche. */
int jeux_question(const JeuVu vus[JEUX_N], const char *dossier, int *defaut) {
    int bons = 0, autres = 0, seul = -1;
    for (int i = 0; i < JEUX_N; i++) {
        if (vus[i].etat == 0) { bons++; seul = i; }
        else if (vus[i].etat != 1) autres++;
    }
    int d = jeu_dernier(dossier);
    *defaut = d >= 0 && vus[d].etat == 0 ? d : jeu_automatique(vus, 1);
    return bons == 1 && autres == 0 ? seul : -1;
}

/* pourquoi un fichier présent est refusé (etat 2, 3 ou 4), dans la langue courante */
const char *jeu_raison(int etat) {
    return etat == 3 ? L("trop ancien pour cette version : télécharger la révision actuelle")
           : (etat == 4 ? L("ce jeu ne contient pas de catalogue pour GaiaVoyage")
              : L("fichier abîmé ou incomplet : le télécharger de nouveau"));
}

/* Lignes à montrer (fenêtre de choix, message d'erreur) : le titre, une ligne par jeu présent, puis les touches ou
   l'explication. Rend le nombre de lignes ; *nvalides : jeux lisibles. ligneJeu[k] : jeu de la ligne k, ou -1. */
int jeux_lignes(const JeuVu vus[JEUX_N], int defaut, char lignes[][160], int ligneJeu[], int *nvalides) {
    int n = 0, valides = 0, presents = 0;
    snprintf(lignes[n], 160, "GaiaVoyage %s  -  %s", GV_VERSION_PC, L("Jeu de données"));
    ligneJeu[n++] = -1;
    lignes[n][0] = ' '; lignes[n][1] = 0; ligneJeu[n++] = -1;
    for (int i = 0; i < JEUX_N; i++) {
        if (vus[i].etat == 1) continue;
        presents++;
        char mo[32];
        nombre(mo, sizeof mo, floor(vus[i].mo + 0.5));
        if (vus[i].etat == 0) {
            valides++;
            snprintf(lignes[n], 160, "%d     %s  -  %s %s", i + 1, JEUX_NOMS[i], mo, L("Mo"));
        } else
            snprintf(lignes[n], 160, "       %s  -  %s", JEUX_NOMS[i], jeu_raison(vus[i].etat));
        ligneJeu[n++] = vus[i].etat == 0 ? i : -1;
    }
    if (presents) { lignes[n][0] = ' '; lignes[n][1] = 0; ligneJeu[n++] = -1; }
    if (valides == 0) {
        if (!presents) { snprintf(lignes[n], 160, "%s", L("Aucun jeu de données à côté de GaiaVoyage.")); ligneJeu[n++] = -1; }
        snprintf(lignes[n], 160, "%s", L("Télécharger MINIMAL.dataset ou MEDIUM.dataset :")); ligneJeu[n++] = -1;
        snprintf(lignes[n], 160, "github.com/alollini/espacelollini-gaia-voyage-dev  (Releases)"); ligneJeu[n++] = -1;
        snprintf(lignes[n], 160, "%s", L("puis le poser dans le dossier de GaiaVoyage et relancer.")); ligneJeu[n++] = -1;
        lignes[n][0] = ' '; lignes[n][1] = 0; ligneJeu[n++] = -1;
        snprintf(lignes[n], 160, "%s", L("Échap ou clic : quitter.")); ligneJeu[n++] = -1;
    } else {
        snprintf(lignes[n], 160, "%s", L("Choisir : touche du chiffre, ou clic sur la ligne.")); ligneJeu[n++] = -1;
        if (defaut >= 0 && vus[defaut].etat == 0) Lf(lignes[n], 160, "Entrée : %1. Échap : quitter.", JEUX_NOMS[defaut], 0, 0);
        else snprintf(lignes[n], 160, "%s", L("Échap : quitter."));
        ligneJeu[n++] = -1;
    }
    *nvalides = valides;
    return n;
}
