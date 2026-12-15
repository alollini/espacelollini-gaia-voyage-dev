/* GaiaVoyage (Windows, Linux) — choix des voyages, profil de vitesse, caméra et annonces.
   Traduction de Voyage.swift (mêmes phases, mêmes vitesses, même tirage par séries) : voir ce fichier pour le détail. */
#include "gv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const V3 NORD = { 0, 0, 1 };              /* pôle nord galactique : la Voie lactée reste horizontale */

static void base(Camera *c) {
    V3 d = v3_cross(c->avant, NORD);
    if (v3_len(d) < 1e-4) d = v3_sub(c->droite, v3_mul(c->avant, v3_dot(c->droite, c->avant)));   /* regard vers un pôle */
    d = v3_norm(d);
    c->droite = d;
    c->haut = v3_cross(d, c->avant);
}

static double lisse(double x) { double t = borne(x, 0, 1); return t * t * t * (t * (t * 6 - 15) + 10); }

static int est(const Destination *d, const char *type) { return strcmp(d->type, type) == 0; }

static void viser(Voyage *v, V3 p) {
    V3 a = v3_sub(p, v->cam.pos);
    if (v3_len(a) <= 1e-12) return;
    v->cam.avant = v3_norm(a);
    base(&v->cam);
}

static V3 cote_par_defaut(V3 c) { return v3_len(c) < 1e-12 ? v3(0.3, -0.5, 0.2) : c; }

V3 voyage_normale_disque(Voyage *v, int i) {
    if (v->aNormale[i]) return v->normales[i];
    V3 o = v3_norm(cote_par_defaut(v3_sub(v->cam.pos, v->dest[i].centre)));
    V3 w = v3_sub(NORD, v3_mul(o, v3_dot(NORD, o)));
    if (v3_len(w) < 1e-3) w = v3_sub(v3(1, 0, 0), v3_mul(o, o.x));
    V3 n = v3_norm(v3_add(v3_mul(o, 0.1736), v3_mul(v3_norm(w), 0.9848)));   /* sin 10°, cos 10° */
    v->normales[i] = n; v->aNormale[i] = 1;
    return n;
}

static void fixer_plan_orbite(Voyage *v, int i) {
    if (!est_systeme(&v->dest[i])) return;
    V3 o = v3_norm(cote_par_defaut(v3_sub(v->cam.pos, v->dest[i].centre)));
    V3 w = v3_sub(NORD, v3_mul(o, v3_dot(NORD, o)));
    if (v3_len(w) < 1e-3) w = v3_sub(v3(1, 0, 0), v3_mul(o, o.x));
    w = v3_norm(w);
    V3 n = v3_norm(v3_add(v3_mul(o, 0.342), v3_mul(w, 0.940)));          /* sin 20°, cos 20° */
    V3 e2 = v3_norm(v3_add(v3_mul(o, -1), v3_mul(n, 0.342)));
    V3 e1 = v3_cross(e2, n);
    V3 cote = v3_norm(v3_cross(w, o));
    V3 loin = v3_norm(v3_sub(v3_mul(o, -cos(0.21)), v3_mul(cote, sin(0.21))));
    V3 loin2 = v3_norm(v3_add(v3_sub(v3_mul(o, -cos(0.21)), v3_mul(cote, sin(0.21))), v3_mul(w, 0.12)));
    v->plans[i][0] = e1; v->plans[i][1] = e2; v->plans[i][2] = loin; v->plans[i][3] = loin2;
    v->aPlan[i] = 1;
}

int voyage_positions_etoiles(Voyage *v, int i, double temps, V3 *out) {
    const Destination *d = &v->dest[i];
    out[0] = d->centre;
    if (!est_systeme(d)) return 1;
    if (!v->aPlan[i]) fixer_plan_orbite(v, i);
    if (!v->aPlan[i]) return 1;
    V3 dirs[2];
    int nLoin = 0;
    for (int k = 0; k < d->ncomp; k++) {
        if (d->comp[k].serree) {
            double g = fmod(i * 0.618 + k * 0.37, 1.0);
            double tour = 60 + 40 * log10(d->comp[k].periode > 1 ? d->comp[k].periode : 1);
            double a = 2 * M_PI * (g + temps / tour);
            dirs[k] = v3_add(v3_mul(v->plans[i][0], cos(a)), v3_mul(v->plans[i][1], sin(a)));
        } else dirs[k] = v->plans[i][nLoin++ == 0 ? 2 : 3];
    }
    V3 pos[3];
    positions_systeme(d, dirs, d->ncomp, pos);
    for (int k = 0; k <= d->ncomp; k++) out[k] = v3_add(d->centre, v3_mul(pos[k], RSOL_PC));
    return 1 + d->ncomp;
}

static void commencer_contemplation(Voyage *v, int i, double duree) {
    if (!v->aPlan[i]) fixer_plan_orbite(v, i);
    v->ici = i; v->phase = PH_CONTEMPLATION; v->t = 0; v->orbiteAngle = 0; v->enSaut = 0; v->dureeArrivee = -1;
    v->dureeIci = duree >= 0 ? duree : v->r.dureeContemplation;
    v->orbiteDepart = v3_sub(v->cam.pos, v->dest[i].centre);
    V3 o = v3_norm(v->orbiteDepart);
    V3 axe = v3_sub(NORD, v3_mul(o, v3_dot(NORD, o)));                 /* perpendiculaire au rayon, proche du nord */
    if (v3_len(axe) < 1e-3) axe = v3_sub(v3(1, 0, 0), v3_mul(o, o.x));
    v->orbiteAxe = v3_norm(axe);
    if (est(&v->dest[i], "trou_noir")) {                               /* dans le plan du disque (10° au-dessus) */
        V3 n = voyage_normale_disque(v, i);
        if (fabs(v3_dot(n, o)) < 0.9) v->orbiteAxe = n;
    }
    viser(v, v->dest[i].centre);
    if (v->nrecents == 6) { memmove(v->recents, v->recents + 1, 5 * sizeof(int)); v->nrecents = 5; }
    v->recents[v->nrecents++] = i;
}

static int genre(const Destination *d) {
    if (est_systeme(d)) return 3;
    if (est(d, "etoile")) return 0;
    if (est(d, "trou_noir")) return 2;
    if (est(d, "double") || est(d, "triple") || est(d, "systeme")) return 3;
    return 1;                                                           /* nébuleuses, amas, restes de supernova */
}

static int choisir_suivante(Voyage *v) {
    int n = v->ndest;
    double *poids = calloc((size_t)n, sizeof(double)), parGenre[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < n; i++) {
        int recent = 0;
        for (int k = 0; k < v->nrecents; k++) recent |= v->recents[k] == i;
        if (i == v->ici || recent || est(&v->dest[i], "extremite")) continue;
        double dAL = v3_len(v3_sub(v->dest[i].centre, v->cam.pos)) / PC_PAR_AL;
        if (dAL < 20) continue;                                         /* trop près : même région */
        poids[i] = dAL > 6000 ? (v->r.lointains > 0 ? 0.25 : 0) : 1;
        if (est(&v->dest[i], "trou_noir") && v->r.trousNoirs <= 0) poids[i] = 0;
    }
    for (int i = 0; i < n; i++) parGenre[genre(&v->dest[i])] += poids[i];
    double q[4] = { v->r.poidsEtoiles, v->r.poidsCielProfond, v->r.poidsTrousNoirs, v->r.poidsSystemes };
    int quotas[4];
    for (int k = 0; k < 4; k++) { int x = (int)floor(q[k] + 0.5); quotas[k] = x < 0 ? 0 : (x > 15 ? 15 : x); }
    int g = -1;
    for (int essai = 0; essai < 2 && g < 0; essai++) {                 /* la série en cours, puis au plus une neuve */
        while (v->nsac > 0) {
            int k = v->sac[0];
            memmove(v->sac, v->sac + 1, (size_t)(v->nsac - 1) * sizeof(int));
            v->nsac--;
            if (k == 3 && parGenre[3] <= 0) k = 0;                      /* pas de systèmes : une étoile à la place */
            if (parGenre[k] > 0) { g = k; break; }
        }
        if (g >= 0) break;
        v->nsac = 0;
        for (int k = 0; k < 4; k++) for (int j = 0; j < quotas[k]; j++) v->sac[v->nsac++] = k;
        for (int j = v->nsac - 1; j > 0; j--) {                         /* mélange */
            int r = (int)(alea01() * (j + 1));
            int t = v->sac[j]; v->sac[j] = v->sac[r]; v->sac[r] = t;
        }
        if (v->nsac == 0) break;
    }
    if (g >= 0) for (int i = 0; i < n; i++) if (genre(&v->dest[i]) != g) poids[i] = 0;
    double total = 0;
    for (int i = 0; i < n; i++) total += poids[i];
    int choix = -1;
    if (total <= 0) choix = (v->ici + 1) % n;
    else {
        double x = alea01() * total;
        for (int i = 0; i < n && choix < 0; i++) { x -= poids[i]; if (x < 0) choix = i; }
        for (int i = n - 1; i >= 0 && choix < 0; i--) if (poids[i] > 0) choix = i;
        if (choix < 0) choix = 0;
    }
    free(poids);
    return choix;
}

static void commencer_voyage(Voyage *v) {
    const Destination *d = &v->dest[v->suivante];
    V3 cible = d->centre;
    double arret = d->vue;
    if (v->traverseeActive) {                       /* traversée : on frôle le Soleil, on va jusqu'au bord */
        cible = est(d, "extremite") ? d->centre : v->pointSoleil;
        arret = 0;
    } else if (est(d, "trou_noir")) {               /* on le verra presque par la tranche : normale fixée maintenant */
        v->aNormale[v->suivante] = 0;
        V3 o = v3_norm(v3_sub(v->cam.pos, d->centre));
        V3 w = v3_sub(NORD, v3_mul(o, v3_dot(NORD, o)));
        if (v3_len(w) < 1e-3) w = v3_sub(v3(1, 0, 0), v3_mul(o, o.x));
        v->normales[v->suivante] = v3_norm(v3_add(v3_mul(o, 0.1736), v3_mul(v3_norm(w), 0.9848)));
        v->aNormale[v->suivante] = 1;
    }
    if (!v->traverseeActive && est_systeme(d)) fixer_plan_orbite(v, v->suivante);
    v->depart = v->cam.pos;
    v->dir = v3_norm(v3_sub(cible, v->depart));
    v->longueur = v3_len(v3_sub(cible, v->depart)) - arret;
    if (v->longueur < 0) v->longueur = 0;
    v->arretVoyage = arret;
    v->s = 0;
    double v0 = v->r.vitesseDepartAL * PC_PAR_AL;
    v->v0a = v0;
    v->v0b = v0 < 0.5 * d->vue ? v0 : 0.5 * d->vue;
    v->sansArret = 0;
    if (v->traverseeActive) { v->v0a = v0; v->v0b = v0; v->sansArret = !est(d, "extremite"); }
    v->phase = PH_VOYAGE; v->t = 0;
    v->cam.avant = v->dir;
    base(&v->cam);
}

static void commencer_virage(Voyage *v, V3 cible) {
    v->avant0 = v->cam.avant;
    v->avant1 = v3_norm(v3_sub(cible, v->cam.pos));
    V3 axe = v3_cross(v->avant0, v->avant1);
    v->axeVirage = v3_len(axe) < 1e-4 ? v->cam.haut : v3_norm(axe);
    v->phase = PH_VIRAGE; v->t = 0;
}

void voyage_creer(Voyage *v, Destination *d, int n, const Reglages *r) {
    memset(v, 0, sizeof *v);
    static Destination soleil;
    if (n <= 0) {
        memset(&soleil, 0, sizeof soleil);
        strcpy(soleil.nom, "Soleil"); strcpy(soleil.type, "etoile");
        soleil.vue = 0.3 * PC_PAR_AL; soleil.bv = 0.65; soleil.mv = 99; soleil.mCatalogue = 99;
        d = &soleil; n = 1;
    }
    v->dest = d; v->ndest = n; v->r = *r;
    v->cam.pos = v3(0, 0, 0); v->cam.droite = v3(0, -1, 0); v->cam.haut = NORD; v->cam.avant = v3(1, 0, 0);
    v->normales = calloc((size_t)n, sizeof(V3)); v->aNormale = calloc((size_t)n, 1);
    v->plans = calloc((size_t)n, sizeof *v->plans); v->aPlan = calloc((size_t)n, 1);
    v->dureeArrivee = -1;
    v->curseurs[0] = v->curseurs[1] = v->curseurs[2] = -1;
    int departs = 0;
    for (int i = 0; i < n; i++) departs += !est(&d[i], "extremite");
    int k = departs > 0 ? (int)(alea01() * departs) : 0;
    v->ici = 0;
    for (int i = 0; i < n; i++) if (!est(&d[i], "extremite") && k-- == 0) { v->ici = i; break; }
    /* arriver à ici, du côté du Soleil (comme arriverA(_, depuis: nil)) */
    V3 cote = cote_par_defaut(v3_sub(v3(0, 0, 0), d[v->ici].centre));
    if (v3_len(cote) < 1e-9) cote = v3(0.3, -0.5, 0.2);
    v->cam.pos = v3_add(d[v->ici].centre, v3_mul(v3_norm(cote), d[v->ici].vue));
    v->saut = 1;
    commencer_contemplation(v, v->ici, -1);
}

void voyage_liberer(Voyage *v) {
    free(v->normales); free(v->aNormale); free(v->plans); free(v->aPlan);
    v->normales = 0; v->aNormale = 0; v->plans = 0; v->aPlan = 0;
}

void voyage_passer(Voyage *v) {                       /* flèche droite : étape suivante (et fin de la traversée) */
    v->traverseeActive = 0;
    if (v->phase == PH_CONTEMPLATION) { v->t = v->dureeIci; return; }
    const Destination *d = &v->dest[v->suivante];
    v->cam.pos = v3_sub(d->centre, v3_mul(v3_norm(v3_sub(d->centre, v->cam.pos)), d->vue));
    v->saut = 1; v->vitesse = 0;
    commencer_contemplation(v, v->suivante, -1);
}

static void sauter_vers(Voyage *v, int i, double duree) {
    v->traverseeActive = 0;
    const Destination *d = &v->dest[i];
    V3 cote = cote_par_defaut(v3_sub(v->cam.pos, d->centre));
    if (est(d, "etoile") || est(d, "trou_noir")) {    /* on part de 25 AL et on y va : toute l'approche se voit */
        double dist = 25 * PC_PAR_AL > 3 * d->vue ? 25 * PC_PAR_AL : 3 * d->vue;
        v->cam.pos = v3_add(d->centre, v3_mul(v3_norm(cote), dist));
        v->saut = 1; v->vitesse = 0;
        if (est(d, "trou_noir")) v->aNormale[i] = 0;
        v->aPlan[i] = 0;
        v->suivante = i; v->enSaut = 1; v->dureeArrivee = duree;
        commencer_voyage(v);
        return;
    }
    v->cam.pos = v3_add(d->centre, v3_mul(v3_norm(cote), d->vue));
    v->saut = 1; v->vitesse = 0;
    commencer_contemplation(v, i, duree);
}

const char *voyage_aller_suivant(Voyage *v, char famille) {
    int *liste = malloc((size_t)v->ndest * sizeof(int)), n = 0;
    for (int i = 0; i < v->ndest; i++) {
        const Destination *d = &v->dest[i];
        int ok;
        if (famille == 's') ok = est(d, "etoile");
        else if (famille == 'n') ok = est(d, "nebuleuse_emission") || est(d, "nebuleuse_planetaire")
                                      || est(d, "nebuleuse_sombre") || est(d, "reste_supernova")
                                      || est(d, "amas_ouvert") || est(d, "amas_globulaire");
        else ok = est(d, "trou_noir");
        if (ok) liste[n++] = i;
    }
    if (n == 0) { free(liste); return 0; }
    int ref = v->enSaut ? v->suivante : v->ici, f = famille == 's' ? 0 : (famille == 'n' ? 1 : 2), k = -1;
    for (int j = 0; j < n; j++) if (liste[j] == ref) { k = (j + 1) % n; break; }
    if (k < 0) k = (v->curseurs[f] + 1) % n;
    v->curseurs[f] = k;
    int i = liste[k];
    free(liste);
    sauter_vers(v, i, famille == 'n' ? 12 : 20);
    return v->dest[i].nom;
}

void voyage_recommencer(Voyage *v) {
    v->traverseeActive = 0; v->sansArret = 0;
    v->nrecents = 0;
    v->curseurs[0] = v->curseurs[1] = v->curseurs[2] = -1;
    v->recents[v->nrecents++] = v->ici;
    v->suivante = choisir_suivante(v);
    commencer_virage(v, v->dest[v->suivante].centre);
}

static void etape_suivante(Voyage *v) {
    v->ici = v->suivante;
    v->etapeT = (v->etapeT + 1) % 4;
    v->suivante = v->etapesT[v->etapeT];
    if (est(&v->dest[v->ici], "extremite")) commencer_virage(v, v->pointSoleil);   /* au bord : demi-tour */
    else commencer_voyage(v);                                                         /* près du Soleil : tout droit */
}

int voyage_basculer_traversee(Voyage *v) {
    if (v->traverseeActive) { v->traverseeActive = 0; v->sansArret = 0; return 0; }
    int bords[2], nb = 0, soleil = -1;
    for (int i = 0; i < v->ndest; i++) {
        if (est(&v->dest[i], "extremite") && nb < 2) bords[nb++] = i;
        if (soleil < 0 && v->dest[i].distanceAL == 0 && est(&v->dest[i], "etoile")) soleil = i;
    }
    if (nb < 2 || soleil < 0) return 0;
    int a = bords[0], b = bords[1];
    v->etapesT[0] = a; v->etapesT[1] = soleil; v->etapesT[2] = b; v->etapesT[3] = soleil;
    V3 axe = v3_norm(v3_sub(v->dest[b].centre, v->dest[a].centre));
    V3 cote = v3_cross(axe, NORD);
    if (v3_len(cote) < 1e-6) cote = v3_cross(axe, v3(1, 0, 0));
    v->pointSoleil = v3_add(v->dest[soleil].centre, v3_mul(v3_norm(cote), 0.5 * PC_PAR_AL));
    v->traverseeActive = 1;
    v->cam.pos = v->dest[a].centre; v->saut = 1; v->vitesse = 0;
    v->ici = a; v->etapeT = 1; v->suivante = v->etapesT[1];
    commencer_voyage(v);
    return 1;
}

static double profil(const Voyage *v, double d, double v0) {
    double k = v->r.acceleration, vmax = v->r.vitesseMaxAL * PC_PAR_AL;
    double proche = borne((log10(0.1 * PC_PAR_AL) - log10(d > 1e-15 ? d : 1e-15)) / 3, 0, 1);
    double L = v0 + k * (1 + 2 * proche) * d;
    return L / (1 + L / vmax);
}

void voyage_avance(Voyage *v, double dt) {
    v->t += dt;
    if (v->phase == PH_CONTEMPLATION) {
        double rampe = lisse(v->t / 3) < lisse((v->dureeIci - v->t) / 3) ? lisse(v->t / 3) : lisse((v->dureeIci - v->t) / 3);
        v->orbiteAngle += 1.5 * M_PI / 180 * rampe * dt;          /* 1,5°/s, départ et arrêt en douceur (3 s) */
        v->cam.pos = v3_add(v->dest[v->ici].centre, v3_tourner(v->orbiteDepart, v->orbiteAxe, v->orbiteAngle));
        viser(v, v->dest[v->ici].centre);
        if (v->t >= v->dureeIci) {
            v->suivante = choisir_suivante(v);
            commencer_virage(v, v->dest[v->suivante].centre);
        }
    } else if (v->phase == PH_VIRAGE) {
        double x = lisse(v->t / (v->r.dureeVirage > 0.1 ? v->r.dureeVirage : 0.1));
        double c = borne(v3_dot(v->avant0, v->avant1), -1, 1), ang = acos(c);
        v->cam.avant = ang < 1e-6 ? v->avant1 : v3_tourner(v->avant0, v->axeVirage, ang * x);
        base(&v->cam);
        if (v->t >= v->r.dureeVirage) commencer_voyage(v);
    } else {
        const Destination *ds = &v->dest[v->suivante];
        double rf = 0.75 * v->v0b;
        double lent = (est(ds, "etoile") && !v->traverseeActive && v->arretVoyage > 0) ? borne(v->r.ralentiEtoiles, 0.05, 1) : 1;
        for (int k = 0; k < 4; k++) {                               /* 4 sous-pas : intégration stable */
            double h = dt / 4, reste = v->longueur - v->s;
            double arret = v->sansArret ? 1 : sqrt(fmin(reste / (rf > 1e-9 ? rf : 1e-9), 1));
            double fa = 1;
            if (lent < 1) fa = lent + (1 - lent) * lisse(log10((reste + v->arretVoyage) / v->arretVoyage) / 3);
            double a = profil(v, v->s, v->v0a), b = profil(v, reste, v->v0b) * fa;
            v->vitesse = (a < b ? a : b) * arret;
            v->s = fmin(v->s + v->vitesse * h, v->longueur);
        }
        v->cam.pos = v3_add(v->depart, v3_mul(v->dir, v->s));
        double tol = v->arretVoyage > 0 ? fmin(fmax(1e-7 * v->longueur, 1e-6), 1e-3 * v->arretVoyage) : fmax(1e-7 * v->longueur, 1e-6);
        if (v->longueur - v->s < tol) {
            v->vitesse = 0;
            if (v->traverseeActive) etape_suivante(v);
            else if (v3_len(v3_sub(v->cam.pos, ds->centre)) < 0.5 * ds->vue) {
                /* traversée arrêtée en route vers un bord : rien à contempler là, on repart ailleurs */
                v->ici = v->suivante; v->suivante = choisir_suivante(v);
                commencer_virage(v, v->dest[v->suivante].centre);
            } else {
                double duree = v->dureeArrivee;
                v->dureeArrivee = -1;
                commencer_contemplation(v, v->suivante, duree);
            }
        }
    }
}

double voyage_opacite_texte(const Voyage *v) { return v->t < 1 ? v->t : 1; }

void voyage_etape(const Voyage *v, char *out, size_t n) {
    if (v->phase == PH_CONTEMPLATION) snprintf(out, n, "contemplation : %s", v->dest[v->ici].nom);
    else if (v->phase == PH_VIRAGE) snprintf(out, n, "virage vers %s", v->dest[v->suivante].nom);
    else snprintf(out, n, "%s%s -> %s", v->traverseeActive ? "travers\xc3\xa9" "e : " : "voyage : ", v->dest[v->ici].nom,
                  v->dest[v->suivante].nom);
}

/* Annonces (dans la langue choisie). complet = 1 : comme le Mac (app d'essai) ; 0 (économiseur, 0.20, demande
   d'Alex) : le nom de l'objet contemplé, ou celui de la destination et la distance qui reste. */
int voyage_lignes(const Voyage *v, int complet, char l[][160], int max) {
    char a[96], b[96], c[96];
    int n = 0;
#define AJOUT(...) do { if (n < max) snprintf(l[n++], 160, __VA_ARGS__); } while (0)
    if (v->phase == PH_CONTEMPLATION) {
        const Destination *d = &v->dest[v->ici];
        AJOUT("%s", L(d->nom));
        if (!complet) return n;
        char genre[160];
        snprintf(genre, sizeof genre, "%s", L(libelle(d)));
        if ((unsigned char)genre[0] < 128) genre[0] = (char)(genre[0] >= 'a' && genre[0] <= 'z' ? genre[0] - 32 : genre[0]);
        else if ((unsigned char)genre[0] == 0xc3 && (unsigned char)genre[1] >= 0xa0 && (unsigned char)genre[1] <= 0xbe)
            genre[1] = (char)((unsigned char)genre[1] - 0x20);              /* é -> É (latin-1 en UTF-8) */
        if (est(d, "trou_noir") && d->masse > 0 && d->distanceAL > 0)
            AJOUT("%s", Lf(c, sizeof c, "%1 de %2 masses solaires \xc3\xa0 %3 du Soleil", genre, nombre(a, sizeof a, d->masse),
                          texte_al(b, sizeof b, d->distanceAL)));
        else if (d->distanceAL > 0)
            AJOUT("%s", Lf(c, sizeof c, "%1 \xc3\xa0 %2 du Soleil", genre, texte_al(b, sizeof b, d->distanceAL), 0));
        else AJOUT("%s", genre);
        if (est(d, "etoile") && d->rayon > 1.5) AJOUT("%s", Lf(c, sizeof c, "%1 fois le rayon du Soleil", nombre(a, sizeof a, d->rayon), 0, 0));
        for (int k = 0; k < d->ncomp; k++) {
            const Composante *cp = &d->comp[k];
            if (cp->serree && cp->periode > 0)
                AJOUT("%s", Lf(c, sizeof c, "Compagnon : %1, un tour en %2 (acc\xc3\xa9l\xc3\xa9r\xc3\xa9 ici)", L(cp->nom),
                              texte_duree(b, sizeof b, cp->periode), 0));
            else AJOUT("%s", Lf(c, sizeof c, "Compagnon : %1, \xc3\xa0 %2", L(cp->nom), texte_al(b, sizeof b, cp->a / 63241.077), 0));
        }
        if (est(d, "trou_noir")) {
            if (d->periode > 0) AJOUT("%s", Lf(c, sizeof c, "Compagnon : %1, un tour en %2", L(d->compagnon), texte_duree(b, sizeof b, d->periode), 0));
            else AJOUT("%s", Lf(c, sizeof c, "Compagnon : %1", L(d->compagnon), 0, 0));
            AJOUT("%s", L(style_trou_noir(d->masse, v->r.trousNoirsStyle) != 3
                          ? "R\xc3\xa9v\xc3\xa9l\xc3\xa9 par Gaia au mouvement de son compagnon ; taille agrandie, disque imagin\xc3\xa9"
                          : "R\xc3\xa9v\xc3\xa9l\xc3\xa9 par Gaia au mouvement de son compagnon ; taille agrandie"));
        }
        return n;
    }
    const Destination *ds = &v->dest[v->suivante];
    if (v->phase == PH_VIRAGE) {
        double reste = v3_len(v3_sub(ds->centre, v->cam.pos)) / PC_PAR_AL;
        if (!complet) {
            AJOUT("%s", L(ds->nom));
            AJOUT("%s", Lf(c, sizeof c, "Reste : %1", texte_al(b, sizeof b, reste), 0, 0));
            return n;
        }
        AJOUT("%s", Lf(c, sizeof c, "Prochaine destination : %1", L(ds->nom), 0, 0));
        AJOUT("%s", Lf(c, sizeof c, "Distance : %1", texte_al(b, sizeof b, reste), 0, 0));
        return n;
    }
    double vAL = v->vitesse / PC_PAR_AL, reste = (v->longueur - v->s) / PC_PAR_AL;
    if (!complet) {
        AJOUT("%s", L(ds->nom));
        AJOUT("%s", Lf(c, sizeof c, "Reste : %1", texte_al(b, sizeof b, reste), 0, 0));
        return n;
    }
    char vt[128];
    if (vAL >= 0.01) snprintf(vt, sizeof vt, "%s %s/s  (%s c)", nombre(a, sizeof a, vAL), L("AL"), texte_grand(b, sizeof b, vAL * 31557600));
    else if (vAL * 31557600 >= 0.1) snprintf(vt, sizeof vt, "%s km/s  (%s c)", texte_grand(a, sizeof a, vAL * 9.4607e12),
                                             nombre(b, sizeof b, vAL * 31557600));
    else snprintf(vt, sizeof vt, "%s km/s", texte_grand(a, sizeof a, vAL * 9.4607e12));
    AJOUT("%s", Lf(c, sizeof c, v->traverseeActive ? "Travers\xc3\xa9" "e : %1 \xe2\x86\x92 %2" : "Voyage : %1 \xe2\x86\x92 %2",
                   L(v->dest[v->ici].nom), L(ds->nom), 0));
    AJOUT("%s", Lf(c, sizeof c, "Vitesse : %1", vt, 0, 0));
    AJOUT("%s", Lf(c, sizeof c, "Reste : %1", texte_al(b, sizeof b, reste), 0, 0));
#undef AJOUT
    return n;
}
