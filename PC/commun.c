/* GaiaVoyage (Windows, Linux) — réglages, langues, nombres, destinations, échelle de qualité.
   Traduction de Reglages.swift, Langue.swift, Ciel.swift (destinations) et Materiel.swift. */
#include "gv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ================================================================ aléatoire (xorshift64*) */
static uint64_t etat_alea = 0x9E3779B97F4A7C15ull;
void alea_graine(uint64_t g) { etat_alea = g ? g : 0x9E3779B97F4A7C15ull; }
double alea01(void) {
    etat_alea ^= etat_alea >> 12; etat_alea ^= etat_alea << 25; etat_alea ^= etat_alea >> 27;
    return (double)((etat_alea * 2685821657736338717ull) >> 11) * (1.0 / 9007199254740992.0);
}

/* ================================================================ lecture de fichiers texte */
static char *lire_texte(const char *chemin) {
    FILE *f = chemin ? fopen(chemin, "rb") : 0;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *s = n >= 0 ? malloc((size_t)n + 1) : 0;
    if (s && fread(s, 1, (size_t)n, f) == (size_t)n) s[n] = 0; else { free(s); s = 0; }
    fclose(f);
    return s;
}

static char *rogner(char *s) {                       /* espaces (et retour chariot) retirés aux deux bouts */
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}

/* nombre écrit avec une virgule ou un point ; 0 si ce n'est pas un nombre */
static int lire_nombre(const char *s, double *v) {
    char t[64];
    size_t n = strlen(s);
    if (n == 0 || n >= sizeof t) return 0;
    for (size_t i = 0; i <= n; i++) t[i] = s[i] == ',' ? '.' : s[i];
    char *fin;
    *v = strtod(t, &fin);
    return fin != t && *rogner(fin) == 0;
}

/* ================================================================ réglages */
void reglages_defaut(Reglages *r) {
    memset(r, 0, sizeof *r);
    r->magnitudeLimite = 10; r->gainDiffus = 100; r->sigmaCoeur = 0.605;
    r->halo1Poids = 0.040; r->halo1Sigma = 3.6; r->halo2Poids = 0.0060; r->halo2Sigma = 16.8;
    r->haloLum = 0.35; r->haloLumRef = 3; r->haloLumMax = 8; r->contraste = 1.06; r->saturation = 1.6;
    r->rougeur = 0.5; r->diametreMax = 5; r->tailleRefAL = 3; r->seuil = 0.001; r->champ = 60; r->luminosite = 6;
    strcpy(r->langue, "en");
    r->imagesParSeconde = 0; r->qualite = 0; r->definitionMax = 1200; r->etoilesMax = 0; r->tachesMax = 2000000;
    r->aigrettes = 0.002; r->aigrettesLongueur = 14; r->aigrettesMagnitude = 0; r->aigrettesAngle = 45;
    r->saturationHalos = 1; r->trainee = 1; r->halosJeu = 1;
    r->poidsEtoiles = 3; r->poidsCielProfond = 2; r->poidsTrousNoirs = 1; r->poidsSystemes = 1;
    r->reflets = 0.0084; r->refletsMagnitude = -1.5;
    r->complement = 1; r->complementRayonAL = 300; r->complementCelluleAL = 30; r->extinctionKpc = 0.7;
    r->voieLactee = 25.6; r->centreGalactique = 1; r->voieLacteeCouleur = 0.75; r->voieLacteeDecalage = -2;
    r->voieLacteeRayonAL = 35000; r->halpha = 0.10;
    r->etoilesResolues = 1; r->tailleEtoiles = 1; r->opaciteGlobe = 0.9; r->globeBrule = 1;
    r->trousNoirs = 1; r->trousNoirsStyle = 0; r->trousNoirsEclat = 1;
    r->bandeau = 1; r->bandeauMesures = 0; r->nebuleuses = 12; r->nebuleusesPas = 128; r->nebuleusesGaz = 1;
    r->obturateur = 1; r->vitesseDepartAL = 0.7; r->vitesseMaxAL = 275; r->acceleration = 0.46;
    r->dureeContemplation = 20; r->dureeVirage = 6; r->ralentiEtoiles = 0.25; r->lointains = 1;
    r->texte = 1; r->tailleTexte = 17;
    r->arcMax = 12; r->inclinaison = 0.8;
}

#define CHAMP(nom, membre) { nom, offsetof(Reglages, membre) }
static const struct { const char *nom; size_t o; } NOMS_REGLAGES[] = {
    CHAMP("rougeur", rougeur), CHAMP("qualite", qualite), CHAMP("halpha", halpha),
    CHAMP("etoiles_resolues", etoilesResolues), CHAMP("taille_etoiles", tailleEtoiles),
    CHAMP("opacite_globe", opaciteGlobe), CHAMP("globe_brule", globeBrule), CHAMP("trous_noirs", trousNoirs), CHAMP("trous_noirs_style", trousNoirsStyle),
    CHAMP("trous_noirs_eclat", trousNoirsEclat), CHAMP("magnitude_limite", magnitudeLimite),
    CHAMP("gain_diffus", gainDiffus), CHAMP("sigma_coeur", sigmaCoeur), CHAMP("halo1_poids", halo1Poids),
    CHAMP("halo1_sigma", halo1Sigma), CHAMP("halo2_poids", halo2Poids), CHAMP("halo2_sigma", halo2Sigma),
    CHAMP("halo_lum", haloLum), CHAMP("halo_lum_ref", haloLumRef), CHAMP("halo_lum_max", haloLumMax),
    CHAMP("contraste", contraste), CHAMP("saturation", saturation), CHAMP("diametre_max", diametreMax),
    CHAMP("taille_ref_AL", tailleRefAL), CHAMP("seuil", seuil), CHAMP("champ", champ), CHAMP("luminosite", luminosite),
    CHAMP("images_par_seconde", imagesParSeconde), CHAMP("definition_max", definitionMax),
    CHAMP("etoiles_max", etoilesMax), CHAMP("taches_max", tachesMax), CHAMP("aigrettes", aigrettes),
    CHAMP("aigrettes_longueur", aigrettesLongueur), CHAMP("aigrettes_magnitude", aigrettesMagnitude),
    CHAMP("aigrettes_angle", aigrettesAngle), CHAMP("saturation_halos", saturationHalos), CHAMP("trainee", trainee), CHAMP("halos_jeu", halosJeu),
    CHAMP("poids_etoiles", poidsEtoiles), CHAMP("poids_ciel_profond", poidsCielProfond),
    CHAMP("poids_trous_noirs", poidsTrousNoirs), CHAMP("poids_systemes", poidsSystemes), CHAMP("reflets", reflets),
    CHAMP("reflets_magnitude", refletsMagnitude), CHAMP("complement", complement),
    CHAMP("complement_rayon_AL", complementRayonAL), CHAMP("complement_cellule_AL", complementCelluleAL),
    CHAMP("extinction_kpc", extinctionKpc), CHAMP("nebuleuses", nebuleuses), CHAMP("nebuleuses_pas", nebuleusesPas), CHAMP("nebuleuses_gaz", nebuleusesGaz),
    CHAMP("voie_lactee", voieLactee), CHAMP("centre_galactique", centreGalactique),
    CHAMP("voie_lactee_couleur", voieLacteeCouleur), CHAMP("voie_lactee_rayon_AL", voieLacteeRayonAL),
    CHAMP("voie_lactee_decalage", voieLacteeDecalage), CHAMP("bandeau", bandeau), CHAMP("bandeau_mesures", bandeauMesures),
    CHAMP("obturateur", obturateur), CHAMP("vitesse_depart_AL", vitesseDepartAL), CHAMP("vitesse_max_AL", vitesseMaxAL),
    CHAMP("acceleration", acceleration), CHAMP("duree_contemplation", dureeContemplation),
    CHAMP("duree_virage", dureeVirage), CHAMP("ralenti_etoiles", ralentiEtoiles), CHAMP("lointains", lointains),
    CHAMP("texte", texte), CHAMP("taille_texte", tailleTexte), CHAMP("arc_max", arcMax),
    CHAMP("inclinaison", inclinaison) };

void reglages_lire(Reglages *r, const char *chemin) {
    reglages_defaut(r);
    char *s = lire_texte(chemin);
    if (!s) return;
    for (char *ligne = strtok(s, "\n"); ligne; ligne = strtok(0, "\n")) {
        char *diese = strchr(ligne, '#');
        if (diese) *diese = 0;
        char *egal = strchr(ligne, '=');
        if (!egal) continue;
        *egal = 0;
        char *cle = rogner(ligne), *val = rogner(egal + 1);
        if (strcmp(cle, "langue") == 0) {                    /* seul réglage en lettres */
            snprintf(r->langue, sizeof r->langue, "%s", val);
            continue;
        }
        double v;
        if (!lire_nombre(val, &v)) continue;
        for (size_t k = 0; k < sizeof NOMS_REGLAGES / sizeof NOMS_REGLAGES[0]; k++)
            if (strcmp(cle, NOMS_REGLAGES[k].nom) == 0) { *(double *)((char *)r + NOMS_REGLAGES[k].o) = v; break; }
    }
    free(s);
}

void reglages_enregistrer(const char *chemin, const char *cle, const char *valeur, const char *commentaire) {
    char *s = lire_texte(chemin);
    if (!s) return;
    char nouvelle[512], gauche[128];
    snprintf(gauche, sizeof gauche, "%-15s= %s", cle, valeur);
    snprintf(nouvelle, sizeof nouvelle, "%-*s# %s", (int)(strlen(gauche) + 1 > 29 ? strlen(gauche) + 1 : 29), gauche,
             commentaire);
    size_t n = strlen(s), lc = strlen(cle);
    char *sortie = malloc(n + strlen(nouvelle) + 4);
    if (!sortie) { free(s); return; }
    size_t o = 0;
    int remplace = 0;
    for (char *p = s; *p; ) {
        char *fin = strchr(p, '\n');
        size_t l = fin ? (size_t)(fin - p) : strlen(p);
        int c = !remplace && strncmp(p, cle, lc) == 0 && (p[lc] == ' ' || p[lc] == '\t' || p[lc] == '=');
        if (c) { memcpy(sortie + o, nouvelle, strlen(nouvelle)); o += strlen(nouvelle); remplace = 1; }
        else { memcpy(sortie + o, p, l); o += l; }
        if (fin) sortie[o++] = '\n';
        p = fin ? fin + 1 : p + l;
    }
    if (!remplace) {
        if (o > 0 && sortie[o - 1] != '\n') sortie[o++] = '\n';
        memcpy(sortie + o, nouvelle, strlen(nouvelle)); o += strlen(nouvelle);
        sortie[o++] = '\n';
    }
    FILE *f = fopen(chemin, "wb");
    if (f) { fwrite(sortie, 1, o, f); fclose(f); }
    free(sortie);
    free(s);
}

/* ================================================================ langues */
static const char *CODES[5] = { "en", "fr", "es", "de", "it" };
static const char *NOMS_LANGUES[5] = { "English", "Fran\xc3\xa7" "ais", "Espa\xc3\xb1ol", "Deutsch", "Italiano" };
static int courante = 0;
typedef struct { char *t[5]; } Traduction;
static Traduction *table = 0;
static int ntable = 0;
static char *texte_langues = 0;

void langue_charger(const char *chemin) {
    char *s = lire_texte(chemin);
    if (!s) return;
    free(table); free(texte_langues);
    table = 0; ntable = 0; texte_langues = s;
    int cap = 0;
    for (char *ligne = strtok(s, "\n"); ligne; ligne = strtok(0, "\n")) {
        if (ligne[0] == '#') continue;
        char *c[5]; int k = 0;
        char *p = ligne;
        while (k < 5) {
            c[k++] = p;
            char *barre = strchr(p, '|');
            if (!barre) break;
            *barre = 0;
            p = barre + 1;
        }
        if (k != 5) continue;
        for (int i = 0; i < 5; i++) c[i] = rogner(c[i]);
        if (!c[1][0]) continue;
        if (ntable == cap) { cap = cap ? 2 * cap : 128; table = realloc(table, (size_t)cap * sizeof *table); }
        for (int i = 0; i < 5; i++) table[ntable].t[i] = c[i];
        ntable++;
    }
}

void langue_choisir(const char *code) {
    char c[8];
    snprintf(c, sizeof c, "%s", strcmp(code, "auto") == 0 ? pf_langue_systeme() : code);
    for (char *p = c; *p; p++) *p = (char)tolower((unsigned char)*p);
    courante = 0;
    for (int i = 0; i < 5; i++) if (strncmp(c, CODES[i], 2) == 0) courante = i;
}
void langue_suivante(void) { courante = (courante + 1) % 5; }
const char *langue_code(void) { return CODES[courante]; }
const char *langue_nom(void) { return NOMS_LANGUES[courante]; }

const char *L(const char *fr) {
    for (int i = 0; i < ntable; i++)
        if (strcmp(table[i].t[1], fr) == 0) return table[i].t[courante][0] ? table[i].t[courante] : fr;
    return fr;
}

char *Lf(char *out, size_t n, const char *fr, const char *a1, const char *a2, const char *a3) {
    const char *s = L(fr), *a[3] = { a1, a2, a3 };
    size_t o = 0;
    for (; *s && o + 1 < n; s++) {
        if (s[0] == '%' && s[1] >= '1' && s[1] <= '3' && a[s[1] - '1']) {
            const char *v = a[s[1] - '1'];
            while (*v && o + 1 < n) out[o++] = *v++;
            s++;
        } else out[o++] = *s;
    }
    out[o] = 0;
    return out;
}

/* nombres à la façon de la langue (NumberFormatter de macOS) : séparateurs des milliers et décimal */
static char *formater(char *out, size_t n, double x, int decimales, int exactes) {
    static const char *milliers[5] = { ",", "\xe2\x80\xaf", ".", ".", "." };   /* fr : espace fine insécable */
    static const char decimal[5] = { '.', ',', ',', ',', ',' };
    int neg = x < 0;
    if (neg) x = -x;
    double m = pow(10, decimales);
    double v = floor(x * m + 0.5);
    unsigned long long entier = (unsigned long long)(v / m);
    unsigned long long frac = (unsigned long long)(v - (double)entier * m + 0.5);
    char e[32], g[64];
    snprintf(e, sizeof e, "%llu", entier);
    size_t le = strlen(e), o = 0;
    int grouper = le > 3 && !(courante == 2 && le <= 4);   /* espagnol : pas de séparateur sous 10 000 */
    for (size_t i = 0; i < le; i++) {
        g[o++] = e[i];
        size_t reste = le - 1 - i;
        if (grouper && reste > 0 && reste % 3 == 0) { const char *s = milliers[courante]; while (*s) g[o++] = *s++; }
    }
    g[o] = 0;
    char f[16] = "";
    if (decimales > 0) {
        char d[16];
        snprintf(d, sizeof d, "%0*llu", decimales, frac);
        int l = decimales;
        if (!exactes) while (l > 0 && d[l - 1] == '0') l--;
        if (l > 0) { f[0] = decimal[courante]; memcpy(f + 1, d, (size_t)l); f[l + 1] = 0; }
    }
    snprintf(out, n, "%s%s%s", neg ? "-" : "", g, f);
    return out;
}
char *nombre(char *out, size_t n, double x) { return formater(out, n, x, x < 10 ? 2 : (x < 100 ? 1 : 0), 0); }
char *nombre1(char *out, size_t n, double x) { return formater(out, n, x, 1, 1); }

char *texte_grand(char *out, size_t n, double x) {
    char a[48];
    if (x >= 1e9) {
        double v = floor(x / 1e8 + 0.5) / 10;
        return Lf(out, n, v < 2 ? "%1 milliard de" : "%1 milliards de", nombre(a, sizeof a, v), 0, 0);
    }
    if (x >= 1e6) {
        double v = floor(x / 1e5 + 0.5) / 10;
        return Lf(out, n, v < 2 ? "%1 million de" : "%1 millions de", nombre(a, sizeof a, v), 0, 0);
    }
    return nombre(out, n, floor(x + 0.5));
}

char *texte_al(char *out, size_t n, double x) {
    char a[64];
    if (x >= 0.01 || x == 0) { snprintf(out, n, "%s %s", nombre(a, sizeof a, x), L("AL")); return out; }
    double ua = x * 63241.077;
    if (ua >= 0.01) { snprintf(out, n, "%s %s", nombre(a, sizeof a, ua), L("UA")); return out; }
    snprintf(out, n, "%s km", texte_grand(a, sizeof a, ua * 149597870.7));
    return out;
}

char *texte_duree(char *out, size_t n, double jours) {
    char a[48];
    if (jours < 730) return Lf(out, n, "%1 jours", nombre(a, sizeof a, floor(jours + 0.5)), 0, 0);
    return Lf(out, n, "%1 ans", nombre(a, sizeof a, floor(jours / 365.25 * 10 + 0.5) / 10), 0, 0);
}

/* ================================================================ destinations */
double fraction_etoile(double masse, double taille) {
    return borne(0.12 * pow(masse > 0.05 ? masse : 0.05, 0.25), 0.06, 0.30) * borne(taille, 0.2, 3);
}
double fraction_ombre(double masse) { return borne(0.02 * pow((masse > 1 ? masse : 1) / 6, 1.1), 0.012, 0.16); }
double rayon_trou_noir(double masse) { return 1e-5 * (masse > 1 ? masse : 1) * PC_PAR_AL; }
int style_trou_noir(double masse, double reglage) {
    int r = (int)floor(reglage + 0.5);
    if (r >= 1 && r <= 3) return r;
    return masse < 7.5 ? 3 : (masse < 25 ? 2 : 1);
}

double mv_ensemble(const Destination *d) {
    if (d->ncomp == 0 || d->mv >= 50) return d->mv;
    double f = pow(10, -0.4 * d->mv);
    for (int k = 0; k < d->ncomp; k++) f += pow(10, -0.4 * d->comp[k].mv);
    return -2.5 * log10(f);
}
int est_systeme(const Destination *d) { return strcmp(d->type, "etoile") == 0 && d->ncomp > 0; }

const char *libelle(const Destination *d) {
    const char *t = d->type;
    if (!strcmp(t, "etoile")) return d->ncomp == 0 ? "\xc3\xa9toile" : (d->ncomp == 1 ? "\xc3\xa9toile double" : "\xc3\xa9toile triple");
    if (!strcmp(t, "trou_noir")) return "trou noir dormant";
    if (!strcmp(t, "amas_ouvert")) return "amas ouvert";
    if (!strcmp(t, "amas_globulaire")) return "amas globulaire";
    if (!strcmp(t, "nebuleuse_emission")) return "n\xc3\xa9" "buleuse en \xc3\xa9mission";
    if (!strcmp(t, "nebuleuse_planetaire")) return "n\xc3\xa9" "buleuse plan\xc3\xa9taire";
    if (!strcmp(t, "nebuleuse_sombre")) return "nuage sombre";
    if (!strcmp(t, "reste_supernova")) return "reste de supernova";
    if (!strcmp(t, "extremite")) return "limite du catalogue";
    return t;
}

void positions_systeme(const Destination *d, const V3 *dirs, int ndirs, V3 *pos) {
    double masses[3];
    int n = 1;
    pos[0] = v3(0, 0, 0);
    masses[0] = d->masse > 0.1 ? d->masse : 0.1;
    for (int k = 0; k < d->ncomp; k++) {
        const Composante *c = &d->comp[k];
        double mg = 0, mc = c->masse > 0.05 ? c->masse : 0.05;
        V3 g = v3(0, 0, 0);
        for (int j = 0; j < n; j++) { mg += masses[j]; g = v3_add(g, v3_mul(pos[j], masses[j])); }
        g = v3_mul(g, 1 / mg);
        V3 r = v3_mul(k < ndirs ? dirs[k] : v3(1, 0, 0), c->a * 215.032);
        for (int j = 0; j < n; j++) pos[j] = v3_sub(pos[j], v3_mul(r, mc / (mg + mc)));
        pos[n] = v3_add(g, v3_mul(r, mg / (mg + mc)));
        masses[n++] = mc;
    }
    V3 gs = v3(0, 0, 0);
    double ms = 0;
    for (int j = 0; j < n; j++)
        if (j == 0 || d->comp[j - 1].serree) { gs = v3_add(gs, v3_mul(pos[j], masses[j])); ms += masses[j]; }
    gs = v3_mul(gs, 1 / (ms > 1e-9 ? ms : 1e-9));
    for (int j = 0; j < n; j++) pos[j] = v3_sub(pos[j], gs);
}

double etendue_systeme(const Destination *d) {
    double e = d->rayon, masseGroupe = d->masse > 0.1 ? d->masse : 0.1, rayonGroupe = 0;
    for (int k = 0; k < d->ncomp; k++) {
        const Composante *c = &d->comp[k];
        if (!c->serree) continue;
        double mc = c->masse > 0.05 ? c->masse : 0.05, a = c->a * 215.032;
        double rg = a * mc / (masseGroupe + mc), rc = a * masseGroupe / (masseGroupe + mc);
        rayonGroupe += rg;
        double m = e + rg;
        if (rc + c->rayon > m) m = rc + c->rayon;
        if (rayonGroupe + d->rayon > m) m = rayonGroupe + d->rayon;
        e = m;
        masseGroupe += mc;
    }
    return e;
}

static int sexagesimal(const char *s0, double *v) {          /* "05:35:17.3" ou "-05:23:28" */
    char s[48];
    snprintf(s, sizeof s, "%s", s0);
    char *t = rogner(s);
    int neg = t[0] == '-';
    double p[3] = { 0, 0, 0 };
    int np = 0;
    for (char *c = strtok(t, ":"); c && np < 3; c = strtok(0, ":")) {
        while (*c == '+' || *c == '-' || *c == ' ') c++;
        if (!lire_nombre(c, &p[np])) return 0;
        np++;
    }
    if (np == 0) return 0;
    *v = p[0] + p[1] / 60 + p[2] / 3600;
    if (neg) *v = -*v;
    return 1;
}

static int decouper(char *ligne, char **c, int max) {          /* champs séparés par « ; », rognés */
    int n = 0;
    char *p = ligne;
    while (n < max) {
        char *pv = strchr(p, ';');
        if (pv) *pv = 0;
        c[n++] = rogner(p);
        if (!pv) break;
        p = pv + 1;
    }
    return n;
}

int destinations_lire(const char *chemin, double champ, double taille, Destination **out) {
    static const double A_G[3][3] = {                         /* équatorial (ICRS) -> galactique */
        { -0.0548755604162154, -0.8734370902348850, -0.4838350155487132 },
        {  0.4941094278755837, -0.4448296299600112,  0.7469822444972189 },
        { -0.8676661490190047, -0.1980763734312015,  0.4559837761750669 } };
    *out = 0;
    char *s = lire_texte(chemin);
    if (!s) return 0;
    double champRad = borne(champ, 10, 150) * M_PI / 180;
#define DEMI_ANGLE(f) atan((f) * tan(0.5 * champRad))
    int n = 0, cap = 0;
    Destination *l = 0;
    for (char *ligne = s, *suite; ligne; ligne = suite) {   /* (pas de strtok ici : sexagesimal s'en sert) */
        suite = strchr(ligne, '\n');
        if (suite) *suite++ = 0;
        if (ligne[0] == '#') continue;
        char *t = rogner(ligne);
        char *c[12];
        if (t[0] == '+') {                                     /* compagnon de l'étoile de la ligne d'avant */
            int k = decouper(t + 1, c, 12);
            double R, bv, M, m, a, per = 0;
            if (n == 0) continue;
            Destination *d = &l[n - 1];
            if (strcmp(d->type, "etoile") || d->rayon <= 0 || d->ncomp >= 2 || k < 6) continue;
            if (!lire_nombre(c[1], &R) || !lire_nombre(c[2], &bv) || !lire_nombre(c[3], &M) || !lire_nombre(c[4], &m)
                || !lire_nombre(c[5], &a) || R <= 0 || a <= 0) continue;
            if (k > 6) lire_nombre(c[6], &per);
            Composante *cp = &d->comp[d->ncomp++];
            memset(cp, 0, sizeof *cp);
            snprintf(cp->nom, sizeof cp->nom, "%s", c[0]);
            cp->rayon = R; cp->bv = bv; cp->mv = M; cp->masse = m; cp->a = a; cp->periode = per;
            cp->vuePropre = R * RSOL_PC / sin(DEMI_ANGLE(fraction_etoile(m, taille)));
            cp->serree = a * 215.032 < 40 * d->rayon;
            int serre = 0;
            for (int j = 0; j < d->ncomp; j++) serre |= d->comp[j].serree;
            if (d->vueAuto && serre) {
                double v = etendue_systeme(d) * RSOL_PC / sin(DEMI_ANGLE(0.40 * borne(taille, 0.2, 3)));
                d->vue = d->vuePropre > v ? d->vuePropre : v;
            }
            continue;
        }
        int k = decouper(t, c, 12);
        double ad, de, dist;
        if (k < 6 || !sexagesimal(c[2], &ad) || !sexagesimal(c[3], &de) || !lire_nombre(c[4], &dist)) continue;
        if (n == cap) { cap = cap ? 2 * cap : 64; l = realloc(l, (size_t)cap * sizeof *l); }
        Destination *d = &l[n++];
        memset(d, 0, sizeof *d);
        snprintf(d->nom, sizeof d->nom, "%s", c[0]);
        snprintf(d->type, sizeof d->type, "%s", c[1]);
        d->bv = 0.65; d->mv = 99; d->mCatalogue = 99;
        double x;
        if (!strcmp(d->type, "etoile")) {
            if (k > 6 && lire_nombre(c[6], &x)) d->rayon = x;
            if (k > 7 && lire_nombre(c[7], &x)) d->bv = x;
            if (k > 8 && lire_nombre(c[8], &x)) d->mv = x;
            if (k > 9 && lire_nombre(c[9], &x)) d->masse = x;
        }
        if (!strcmp(d->type, "trou_noir")) {
            d->masse = 10; d->bv = 0.7;
            if (k > 6 && lire_nombre(c[6], &x)) d->masse = x;
            if (k > 7) snprintf(d->compagnon, sizeof d->compagnon, "%s", c[7]);
            if (k > 8 && lire_nombre(c[8], &x)) d->bv = x;
            if (k > 9 && lire_nombre(c[9], &x)) d->periode = x;
        }
        double vue;
        int vueDonnee = lire_nombre(c[5], &x);
        if (vueDonnee) vue = (x > 1e-12 ? x : 1e-12) * PC_PAR_AL;
        else if (!strcmp(d->type, "etoile") && d->rayon > 0 && d->masse > 0)
            vue = d->rayon * RSOL_PC / sin(DEMI_ANGLE(fraction_etoile(d->masse, taille)));
        else if (!strcmp(d->type, "etoile") && d->rayon > 0) vue = 9 * d->rayon * RSOL_PC;
        else if (!strcmp(d->type, "trou_noir"))
            vue = 2.598 / sin(DEMI_ANGLE(fraction_ombre(d->masse))) * rayon_trou_noir(d->masse);
        else vue = PC_PAR_AL;
        double a = ad * 15 * M_PI / 180, dd = de * M_PI / 180;
        double u[3] = { cos(dd) * cos(a), cos(dd) * sin(a), sin(dd) };
        double kpc = dist * PC_PAR_AL;
        d->centre = v3((A_G[0][0] * u[0] + A_G[0][1] * u[1] + A_G[0][2] * u[2]) * kpc,
                       (A_G[1][0] * u[0] + A_G[1][1] * u[1] + A_G[1][2] * u[2]) * kpc,
                       (A_G[2][0] * u[0] + A_G[2][1] * u[1] + A_G[2][2] * u[2]) * kpc);
        d->distanceAL = dist;
        d->vue = vue;
        d->vuePropre = vue;
        d->vueAuto = !vueDonnee;
    }
#undef DEMI_ANGLE
    free(s);
    *out = l;
    return n;
}

/* ================================================================ échelle de qualité (Materiel.swift) */
/* r24 (ordre fixé par Alex le 19 déc.) : d'abord la définition de l'écran ; si 30 images/s ne tiennent pas, moins
   d'étoiles (niveaux 9 à 4) ; à 0,1 million d'étoiles, 20 images/s sont admises (niveau 3) ; ensuite seulement
   moins de lignes (niveaux 2 à 0). NIVEAU_20 : dernier niveau où 20 images/s suffisent. */
const Niveau NIVEAUX[10] = {
    { 0, 1.0e5, 540,  0,   180, 24,  0, 0, 0,   0 },     /* r26 : nuages des nébuleuses dès le niveau 0 (180 lignes, 24 pas) */
    { 1, 1.0e5, 720,  0,   270, 48,  0, 1, 0,   1 },
    { 2, 1.0e5, 900,  0,   360, 64,  1, 1, 150, 1 },
    { 3, 1.0e5, 1080, 0.5, 450, 96,  1, 1, 250, 2 },
    { 4, 2.0e5, 1080, 0.5, 450, 96,  1, 1, 250, 2 },
    { 5, 4.0e5, 1080, 1,   540, 128, 1, 1, 400, 2 },
    { 6, 1.0e6, 1080, 1,   540, 128, 1, 1, 600, 3 },
    { 7, 2.5e6, 1080, 1,   540, 128, 1, 1, 600, 3 },
    { 8, 6.0e6, 1080, 1,   720, 160, 1, 1, 600, 3 },
    { 9, 1.6e7, 1080, 1,   900, 192, 1, 1, 600, 3 } };

/* Puissance relative au M4 à 10 cœurs graphiques (environ : téraflops / 5), d'après le nom du processeur graphique
   (GL_RENDERER ou nom de l'adaptateur DXGI). Estimations à ±50 % : le filet de sécurité du rendu corrige ensuite. */
double puissance_estimee(const char *nomGPU) {
    static const struct { const char *cle; double p; } T[] = {
        { "llvmpipe", 0.02 }, { "softpipe", 0.01 }, { "basic render", 0.02 }, { "warp", 0.02 },
        { "firepro d300", 0.40 }, { "firepro d500", 0.45 }, { "firepro d700", 0.70 }, { "tahiti", 0.70 },
        { "hd 7970", 0.75 }, { "r9 280", 0.75 }, { "r9 290", 1.0 }, { "rx 470", 0.9 }, { "rx 480", 1.1 },
        { "rx 570", 1.0 }, { "rx 580", 1.2 }, { "rx 5500", 1.0 }, { "rx 5600", 1.4 }, { "rx 5700", 1.8 },
        { "rx 6400", 0.7 }, { "rx 6500", 0.9 }, { "rx 6600", 1.8 }, { "rx 6650", 1.9 }, { "rx 6700", 2.4 },
        { "rx 6750", 2.5 }, { "rx 6800", 3.2 }, { "rx 6900", 4.0 }, { "rx 6950", 4.2 }, { "rx 7600", 2.2 },
        { "rx 7700", 3.0 }, { "rx 7800", 3.5 }, { "rx 7900", 5.0 }, { "rx 9060", 2.8 }, { "rx 9070", 5.0 },
        { "vega 8", 0.25 }, { "vega 11", 0.35 }, { "radeon(tm) graphics", 0.35 }, { "radeon graphics", 0.35 },
        { "gt 710", 0.05 }, { "gt 1030", 0.2 }, { "gtx 750", 0.3 }, { "gtx 950", 0.4 }, { "gtx 960", 0.5 },
        { "gtx 970", 0.8 }, { "gtx 980", 1.0 }, { "gtx 1050", 0.4 }, { "gtx 1060", 0.9 }, { "gtx 1070", 1.3 },
        { "gtx 1080", 1.8 }, { "gtx 1650", 0.6 }, { "gtx 1660", 1.0 }, { "rtx 2060", 1.3 }, { "rtx 2070", 1.5 },
        { "rtx 2080", 2.0 }, { "rtx 3050", 1.5 }, { "rtx 3060", 2.5 }, { "rtx 3070", 3.5 }, { "rtx 3080", 5.0 },
        { "rtx 3090", 6.0 }, { "rtx 4060", 3.0 }, { "rtx 4070", 4.5 }, { "rtx 4080", 7.0 }, { "rtx 4090", 10.0 },
        { "rtx 50", 6.0 }, { "hd graphics 4000", 0.08 }, { "hd graphics 5", 0.10 }, { "hd graphics 6", 0.10 },
        { "uhd graphics", 0.12 }, { "iris plus", 0.15 }, { "iris xe", 0.35 }, { "arc a3", 0.8 }, { "arc a5", 1.5 },
        { "arc a7", 2.5 }, { "arc b5", 2.5 }, { "arc(tm) graphics", 0.8 } };
    char n[256];
    size_t i = 0;
    for (; nomGPU[i] && i + 1 < sizeof n; i++) n[i] = (char)tolower((unsigned char)nomGPU[i]);
    n[i] = 0;
    int meilleur = -1;
    size_t lm = 0;
    for (size_t k = 0; k < sizeof T / sizeof T[0]; k++)
        if (strstr(n, T[k].cle) && strlen(T[k].cle) > lm) { meilleur = (int)k; lm = strlen(T[k].cle); }
    if (meilleur >= 0) return T[meilleur].p;
    if (strstr(n, "nvidia") || strstr(n, "geforce") || strstr(n, "quadro")) return 1.0;
    if (strstr(n, "radeon") || strstr(n, "amd")) return 0.8;
    if (strstr(n, "intel")) return 0.12;
    return 0.3;
}

int niveau_depart(double puissance) {
    int n = (int)floor(8 + 1.5 * log2(puissance > 0.01 ? puissance : 0.01) + 0.5);     /* r24 : échelle décalée de 2 */
    if (puissance < 0.15) return 0;                    /* r26 : machine faible : on part de 540 lignes */
    return n < 0 ? 0 : (n > 9 ? 9 : n);
}

/* ================================================================ images par seconde et régulateur (r40 ; voir gv.h) */
/* Les niveaux qu'Alex lit à l'écran vont de 1 à 10 (ici 0 à 9). Sa demande : « 50 ou 60 au niveau 7 ou plus, 24 à 30 de 3 à 6, au moins 20
   aux niveaux 1 et 2, 15 au niveau zéro ». Le niveau zéro n'existait pas : c'est ici le niveau -1, le niveau 1 de l'écran (540 lignes) qui
   n'a plus à tenir que 15 images par seconde. */
double cadence_classe(int niveau) { return niveau >= 6 ? 60 : (niveau >= 2 ? 30 : (niveau >= 0 ? 20 : 15)); }
static const Niveau *regul_niveau(int n) { return &NIVEAUX[n < 0 ? 0 : (n > 9 ? 9 : n)]; }

/* Le diviseur du rythme de l'écran qui convient à la classe : d'abord le plus haut entre le minimum de la classe (48 pour 60,
   24 pour 30) et la nominale (60 Hz : 60, 30, 20, 15 ; 50 Hz : 50, 25) ; sinon le plus bas jusqu'à 25 % au-dessus (75 Hz : 75 et
   non 37,5 ; 50 Hz : 25 pour 20) ; sinon le plus haut jusqu'à 28 % en dessous (30 Hz : 15 pour 20) ; écran plus lent que la
   classe : son rythme (4K en HDMI à 30 Hz) ; rien ne convient : la nominale, tenue par un sommeil, comme avant la r39. */
double cadence_ecran(double nominale, double hz) {
    if (!(hz > 0) || !(nominale > 0)) return nominale;
    double mini = nominale >= 25 ? 0.8 * nominale : 0.97 * nominale, r1 = 0, r2 = 0, r3 = 0;
    for (int n = 1; n <= 40; n++) {
        double c = hz / n;
        if (c > 1.25 * nominale) continue;
        if (c > 1.03 * nominale) { if (r2 == 0 || c < r2) r2 = c; }
        else if (c >= mini) { if (c > r1) r1 = c; }
        else if (c >= 0.72 * nominale && c > r3) r3 = c;
    }
    return r1 > 0 ? r1 : (r2 > 0 ? r2 : (r3 > 0 ? r3 : (hz < nominale ? hz : nominale)));
}

/* Les plages d'étoiles de deux niveaux voisins se recouvrent (plancher : la moitié du plafond du niveau d'en dessous) : une machine
   qui tient 60 images par seconde avec 0,7 million d'étoiles reste au niveau 7, au lieu de retomber à 30 avec 1 million. */
double regul_plancher(int n) { return n > 0 ? fmax(0.5 * regul_niveau(n - 1)->etoiles, NIVEAUX[0].etoiles) : NIVEAUX[0].etoiles; }
static void regul_aller(Regulateur *g, int n, double plafond, double t) {
    g->niveau = n < -1 ? -1 : (n > 9 ? 9 : n);
    g->plafond = borne(plafond, regul_plancher(g->niveau), regul_niveau(g->niveau)->etoiles);
    g->basses = g->lentes = g->aisees = 0; g->essai = 0; g->finEchauffement = t + 3;
}
void regul_depart(Regulateur *g, int niveau, double plafond, double halos) {      /* rien d'appris : on part du plancher, sans à-coup, et on monte par essais */
    memset(g, 0, sizeof *g);
    regul_aller(g, niveau, plafond > 0 ? plafond : 0, 0);
    g->halos = borne(halos, 0, 3);
    g->finEchauffement = 0; g->attentePlafond = 40; g->attenteNiveau = 60; g->monteeDepuis = -1e9;
}

int regul_seconde(Regulateur *g, double t, double ips, double cible, double lues) {
    if (t <= g->finEchauffement || !(cible > 0)) { g->basses = g->lentes = g->aisees = 0; return 0; }
    /* trois jugements : « basse » (sous 93 % du voulu) : moins d'étoiles ; « lente » : sous le minimum de la classe (24 pour 30,
       sinon 90 %) : au plancher, elle fait descendre d'un niveau ; « aisée » (97 %) : on peut essayer mieux */
    double classe = cadence_classe(g->niveau), minimum = classe == 30 ? fmin(0.9 * cible, 24.3) : 0.9 * cible;
    g->basses = ips < 0.93 * cible ? g->basses + 1 : 0;
    g->lentes = ips < minimum ? g->lentes + 1 : 0;
    g->aisees = ips >= 0.97 * cible ? g->aisees + 1 : 0;
    int presse = ips < 0.75 * cible;                      /* très en dessous : on n'attend pas la deuxième seconde */
    double maxi = regul_niveau(g->niveau)->etoiles, plancher = regul_plancher(g->niveau);
    if (g->essai) {                                       /* essai de 25 % d'étoiles en plus (1), ou d'un demi-cran de halos en plus (2) */
        if (g->basses >= 2 || presse) {                   /* il ne tient pas : retour, et on attendra deux fois plus */
            if (g->essai == 1) g->plafond = g->essaiAvant; else g->halos = g->essaiAvant;
            g->essai = 0; g->attentePlafond = fmin(2 * g->attentePlafond, 600);
            g->basses = g->lentes = g->aisees = 0; g->finEchauffement = t + 2;
        } else if (t - g->essaiDepuis > 8) { g->essai = 0; g->attentePlafond = 40; return 1; }
        return 0;
    }
    if (g->basses >= 2 || presse) {
        /* r40 (Alex : « il faut réduire les halos en nombre, question de performance disponible ») : avec les étoiles, un demi-cran de
           halos en moins ; au plancher d'étoiles, les halos d'abord, avant de descendre d'un niveau */
        double hal = g->halos;
        g->halos = fmin(3, g->halos + 0.5);
        if (!(g->plafond > 1.001 * plancher) && g->halos > hal) { g->basses = g->lentes = g->aisees = 0; g->finEchauffement = t + 2; return 1; }
        if (g->plafond > 1.001 * plancher) {
            /* moins d'étoiles, d'après ce qui a vraiment été lu et le retard pris (15 à 40 % de moins : avec la cadence exacte, le
               retard se lit par crans, 60 puis 30, et dit mal de combien on déborde) */
            double vues = fmin(g->plafond, lues > 0 ? lues : g->plafond);
            g->plafond = fmax(plancher, vues * borne(ips / cible, 0.62, 0.85) * 0.97);
            g->basses = g->lentes = g->aisees = 0; g->finEchauffement = t + 2;
            return 1;
        }
        if (g->lentes < 2 || g->niveau < 0) return 0;
        /* au plancher et sous le minimum : le niveau d'en dessous. Même classe : autant d'étoiles ; classe plus lente : le temps
           d'une image s'allonge, les étoiles suivent. Redescendu peu après être monté : on attendra deux fois plus pour remonter */
        double autre = cadence_classe(g->niveau - 1);
        g->attenteNiveau = t - g->monteeDepuis < 900 ? fmin(2 * g->attenteNiveau, 1200) : 60;
        regul_aller(g, g->niveau - 1, t - g->monteeDepuis < 900 && autre != classe ? g->avantMontee : g->plafond * classe / autre * 0.9, t);
        return 1;
    }
    int limite = lues >= 0.85 * g->plafond;               /* le plafond limite vraiment (champ dense) */
    if (g->halos > 0) {                                   /* tout tient : d'abord rendre des halos, par essais */
        if (g->aisees >= g->attentePlafond) {
            g->essai = 2; g->essaiDepuis = t; g->essaiAvant = g->halos;
            g->halos = fmax(0, g->halos - 0.5);
            g->basses = g->lentes = g->aisees = 0; g->finEchauffement = t + 1;
        }
    } else if (g->plafond < maxi && limite) {
        if (g->aisees >= g->attentePlafond) {
            g->essai = 1; g->essaiDepuis = t; g->essaiAvant = g->plafond;
            g->plafond = fmin(maxi, 1.25 * g->plafond);
            g->basses = g->lentes = g->aisees = 0; g->finEchauffement = t + 1;
        }
    } else if (g->niveau < 9 && g->aisees >= g->attenteNiveau) {
        /* tout tient, plafond atteint ou sans effet : le niveau au-dessus. Classe plus rapide : on y entre avec moins d'étoiles
           (le temps d'une image raccourcit), elles remonteront par essais */
        double autre = cadence_classe(g->niveau + 1);
        g->monteeDepuis = t; g->avantMontee = g->plafond;
        regul_aller(g, g->niveau + 1, fmin(g->plafond, lues > 0 ? lues : g->plafond) * (autre != classe ? 0.6 : 1), t);
    }
    return 0;
}

/* ================================================================ cadence (r39 ; voir gv.h) */
int cadence_pas(Cadence *c, double iv) {
    double x = c->hz > 0 && iv > 0 ? c->hz * iv : 0;        /* rafraîchissements de l'écran par image voulue */
    int n = x < 1.5 ? 1 : (int)floor(x + 0.5);
    c->exact = c->hz > 0 && !c->libre && (x < 1.05 || (n >= 2 && n <= 4 && fabs(x - n) <= 0.05 * n));
    c->pas = c->exact ? n : 1;
    return c->pas;
}

double cadence_attente(Cadence *c, double iv, double t, double dansEchange) {
    c->images++;
    c->echange += dansEchange;
    if (c->depuis == 0) c->depuis = t;
    if (t - c->depuis >= 1) {                               /* l'échange attend-il l'écran, et pas plus que prévu ? */
        double d = t - c->depuis, ips = c->images / d, voulu = c->hz / (c->pas > 0 ? c->pas : 1);
        if (c->exact && ips > 1.15 * voulu) c->libre = 1;
        if (c->exact && c->pas > 1 && d < 3 && ips < 0.85 * voulu && c->echange > 0.5 * d) c->libre = 2;
        c->images = 0; c->depuis = t; c->echange = 0;
    }
    if (c->exact || iv <= 0) { c->prochaine = t; return 0; }
    c->prochaine += iv;
    if (c->prochaine < t - iv) c->prochaine = t;
    return c->prochaine - t > 0.002 ? c->prochaine - t - 0.002 : 0;
}

/* ================================================================ niveau de qualité retenu, par processeur graphique
   niveaux-r40.txt (r40 : les niveaux fixent maintenant les images par seconde, les anciens niveaux-r24.txt ne sont plus lus), à côté du
   programme : une ligne « nom du GPU = niveau (comme à l'écran, 0 à 10) plafond d'étoiles crans de halos » (comme UserDefaults sur le Mac).
   pf_lire_niveau rend le niveau de -1 à 9, ou -2 si rien n'est noté. */
#define FICHIER_NIVEAUX "niveaux-r40.txt"
int pf_lire_niveau(const char *gpu, double *plafond, double *halos) {
    char c[1200], l[512];
    snprintf(c, sizeof c, "%s/" FICHIER_NIVEAUX, pf_dossier());
    FILE *f = fopen(c, "r");
    *plafond = 0; *halos = 1;
    if (!f) return -2;
    int n = -1;                                           /* le niveau est noté comme à l'écran : de 0 à 10 */
    size_t lg = strlen(gpu);
    while (fgets(l, sizeof l, f))
        if (strncmp(l, gpu, lg) == 0 && strncmp(l + lg, " = ", 3) == 0) {
            char *fin;
            n = (int)strtol(l + lg + 3, &fin, 10);
            *plafond = strtod(fin, &fin);
            *halos = strtod(fin, 0);
        }
    fclose(f);
    if (n < 0 || n > 10) { *plafond = 0; return -2; }
    return n - 1;
}

void pf_ecrire_niveau(const char *gpu, int n, double plafond, double halos) {
    char c[1200], l[512];
    snprintf(c, sizeof c, "%s/" FICHIER_NIVEAUX, pf_dossier());
    char *garde = 0;
    size_t lg = strlen(gpu), o = 0, place = 0;
    FILE *f = fopen(c, "r");
    if (f) {                                          /* les lignes des autres processeurs graphiques sont gardées */
        while (fgets(l, sizeof l, f)) {
            if (strncmp(l, gpu, lg) == 0 && strncmp(l + lg, " = ", 3) == 0) continue;
            size_t k = strlen(l);
            if (o + k + 1 > place) { place = 2 * (o + k + 1); char *t = realloc(garde, place); if (!t) break; garde = t; }
            memcpy(garde + o, l, k); o += k; garde[o] = 0;
        }
        fclose(f);
    }
    f = fopen(c, "w");
    if (f) {
        if (garde) fputs(garde, f);
        fprintf(f, "%s = %d %.0f %.1f\n", gpu, n + 1, plafond, halos);
        fclose(f);
    }
    free(garde);
}
