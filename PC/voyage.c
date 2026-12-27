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

/* ---------------------------------------------------------------- 0.20 : trajectoire en arc (voir Voyage.swift)
   Courbe de Bézier du second degré (une parabole : un seul arc, jamais de S), écrite depuis l'arrivée pour garder
   toute la précision tout près d'une étoile. Longueur par Gauss-Legendre à 8 points, table de 64 nœuds, puis Newton :
   la distance qui reste donne le point. */
static const double GLX[4] = { 0.1834346424956498, 0.5255324099163290, 0.7966664774136267, 0.9602898564975363 };
static const double GLW[4] = { 0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763 };

static V3 arc_derivee(const Trajet *c, double w) {                     /* dB/dw (dirigée vers le départ) */
    return v3_add(v3_mul(c->a, 2 * w), v3_mul(c->b, 2 * (1 - 2 * w)));
}
static double arc_integrale(const Trajet *c, double w0, double w1) {   /* longueur de l'arc entre w0 et w1 */
    double m = 0.5 * (w0 + w1), h = 0.5 * (w1 - w0), x = 0;
    for (int i = 0; i < 4; i++)
        x += GLW[i] * (v3_len(arc_derivee(c, m - h * GLX[i])) + v3_len(arc_derivee(c, m + h * GLX[i])));
    return x * h;
}
static void arc_creer(Trajet *c, V3 S, V3 C, V3 E) {
    c->E = E; c->a = v3_sub(S, E); c->b = v3_sub(C, E);
    c->table[0] = 0;
    for (int k = 0; k < 64; k++) c->table[k + 1] = c->table[k] + arc_integrale(c, k / 64.0, (k + 1) / 64.0);
    c->longueur = c->table[64];
}
static double arc_w(const Trajet *c, double reste) {                   /* w où il reste « reste » jusqu'à l'arrivée */
    if (!(reste > 0)) return 0;
    if (reste >= c->longueur) return 1;
    int lo = 0, hi = 64;
    while (hi - lo > 1) { int m = (lo + hi) / 2; if (c->table[m] <= reste) lo = m; else hi = m; }
    double w0 = lo / 64.0, w1 = (lo + 1) / 64.0, L0 = c->table[lo], dL = c->table[lo + 1] - L0;
    double w = dL > 0 ? w0 + (reste - L0) / dL / 64.0 : w0;
    for (int i = 0; i < 3; i++) {
        double d = v3_len(arc_derivee(c, w));
        if (!(d > 0)) break;
        w = borne(w - (L0 + arc_integrale(c, w0, w) - reste) / d, w0, w1);
    }
    return w;
}
/* point de l'arc, direction du mouvement T et vecteur courbure K (vers le centre du virage, 1/pc) */
static V3 arc_etat(const Trajet *c, double w, V3 *T, V3 *K) {
    V3 d = arc_derivee(c, w);
    double l = v3_len(d);
    V3 dd = v3_sub(v3_mul(c->a, 2), v3_mul(c->b, 4));                /* d²B/dw² (constante) */
    if (l > 0) {
        V3 u = v3_mul(d, 1 / l);
        *T = v3_mul(u, -1);
        *K = v3_mul(v3_sub(dd, v3_mul(u, v3_dot(dd, u))), 1 / (l * l));
    } else { *T = v3(1, 0, 0); *K = v3(0, 0, 0); }
    return v3_add(c->E, v3_add(v3_mul(c->a, w * w), v3_mul(c->b, 2 * w * (1 - w))));
}

/* roulis : la caméra penche vers l'intérieur du virage, comme un avion (phi > 0 : vers la droite) */
static void rouler(Camera *c, double phi) {
    if (phi == 0) return;
    double co = cos(phi), si = sin(phi);
    V3 d = c->droite, h = c->haut;
    c->droite = v3_sub(v3_mul(d, co), v3_mul(h, si));
    c->haut = v3_add(v3_mul(h, co), v3_mul(d, si));
}

static int est(const Destination *d, const char *type) { return strcmp(d->type, type) == 0; }

static void viser(Voyage *v, V3 p) {
    V3 a = v3_sub(p, v->cam.pos);
    if (v3_len(a) <= 1e-12) return;
    v->cam.avant = v3_norm(a);
    base(&v->cam);
    v->droiteBase = v->cam.droite;
}

static V3 cote_par_defaut(V3 c) { return v3_len(c) < 1e-12 ? v3(0.3, -0.5, 0.2) : c; }

static int nebuleuse(const Destination *d) { return strncmp(d->type, "nebuleuse", 9) == 0 || est(d, "reste_supernova"); }

/* r36 : une nébuleuse se regarde du côté de la Terre, d'où sa forme est connue (de travers, la Tête de Cheval n'en est plus une). Direction du
   regard à l'arrivée, en venant de S : à 12° de la ligne de la Terre, du côté d'où l'on vient ; l'orbite (orbiteSens) passe ensuite par
   cette ligne. Autres destinations : droit devant, comme avant. */
static V3 regard(Voyage *v, int i, V3 S) {
    const Destination *d = &v->dest[i];
    V3 c = v3_norm(v3_mul(cote_par_defaut(v3_sub(S, d->centre)), -1));
    v->orbiteSens = 1;
    if (!nebuleuse(d)) return c;
    V3 w = v3_norm(d->centre), axe = v3_norm(v3_sub(NORD, v3_mul(w, v3_dot(NORD, w))));
    double q = v3_dot(c, v3_cross(axe, w));
    v->orbiteSens = (fabs(q) < 0.1 ? alea01() < 0.5 : q > 0) ? -1 : 1;
    return v3_tourner(w, axe, -12 * M_PI / 180 * v->orbiteSens);
}

V3 voyage_normale_disque(Voyage *v, int i) {
    if (v->aNormale[i]) return v->normales[i];
    V3 o = v3_norm(cote_par_defaut(v3_sub(v->cam.pos, v->dest[i].centre)));
    V3 w = v3_sub(NORD, v3_mul(o, v3_dot(NORD, o)));
    if (v3_len(w) < 1e-3) w = v3_sub(v3(1, 0, 0), v3_mul(o, o.x));
    V3 n = v3_norm(v3_add(v3_mul(o, 0.1736), v3_mul(v3_norm(w), 0.9848)));   /* sin 10°, cos 10° */
    v->normales[i] = n; v->aNormale[i] = 1;
    return n;
}

static void fixer_plan_orbite_depuis(Voyage *v, int i, V3 p) {   /* 0.20 : vu de p (point d'arrivée) */
    if (!est_systeme(&v->dest[i])) return;
    V3 o = v3_norm(cote_par_defaut(v3_sub(p, v->dest[i].centre)));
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
static void fixer_plan_orbite(Voyage *v, int i) { fixer_plan_orbite_depuis(v, i, v->cam.pos); }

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
        V3 c = v->dest[i].centre, q = v3_sub(c, v->cam.pos);                /* r36 : jamais une nébuleuse par l'arrière */
        if (nebuleuse(&v->dest[i]) && v3_dot(q, c) < -0.17 * v3_len(q) * v3_len(c)) poids[i] = 0;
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

static double profil(const Voyage *v, double d, double v0);

/* 0.20 (demande d'Alex) : arc du prochain voyage, depuis la position actuelle : écart alpha à la ligne droite au
   départ et à l'arrivée (tiré entre la moitié et la totalité de arc_max), virage surtout à gauche ou à droite (un peu
   vers le haut ou le bas). Tangente d'arrivée dirigée vers la destination : on arrive en la regardant, à sa distance
   de vue. Traversée : ligne droite (on frôle le Soleil). */
static void preparer_arc(Voyage *v) {
    const Destination *d = &v->dest[v->suivante];
    V3 cible = d->centre;
    double arret = d->vue;
    if (v->traverseeActive) { cible = est(d, "extremite") ? d->centre : v->pointSoleil; arret = 0; }
    V3 S = v->cam.pos, u = v3_sub(cible, S);
    double dist = v3_len(u), alpha = 0;
    if (dist < 1e-12) u = v->cam.avant;
    u = v3_norm(u);
    if (dist <= arret) {                      /* déjà à la distance de vue : un arc minuscule, dans l'axe */
        arc_creer(&v->arc, S, v3_add(S, v3_mul(u, 0.5e-12)), v3_add(S, v3_mul(u, 1e-12)));
        v->alphaArc = 0; v->arretVoyage = arret; v->arcPret = 1;
        return;
    }
    if (!v->traverseeActive) {                /* r36 : le regard d'arrivée est donné pour une nébuleuse : l'arc s'y plie */
        V3 t1 = regard(v, v->suivante, S), E = v3_sub(cible, v3_mul(t1, arret)), corde = v3_sub(E, S);
        double L = v3_len(corde), co = L > 1e-12 ? borne(v3_dot(corde, t1) / L, -1, 1) : 1;
        if (nebuleuse(d) && co > -0.17) {
            arc_creer(&v->arc, S, v3_sub(E, v3_mul(t1, 0.5 * L / fmax(co, 0.5))), E);
            v->alphaArc = fmin(acos(co), borne(v->r.arcMax, 0, 40) * M_PI / 180); v->arretVoyage = arret; v->arcPret = 1;
            return;
        }
        v->orbiteSens = 1;
    }
    if (!v->traverseeActive && v->r.arcMax > 0 && dist > 1.5 * arret)
        alpha = borne(v->r.arcMax, 0, 40) * (0.5 + 0.5 * alea01()) * M_PI / 180;
    V3 h = v3_cross(u, NORD);
    if (v3_len(h) < 1e-6) h = v3_cross(u, v3(1, 0, 0));
    h = v3_norm(h);
    double beta = (2 * alea01() - 1) * 25 * M_PI / 180, signe = alea01() < 0.5 ? -1 : 1;
    V3 n = v3_norm(v3_add(v3_mul(h, signe * cos(beta)), v3_mul(v3_cross(h, u), sin(beta))));
    V3 E = cible;
    for (int it = 0; it < 4; it++) {          /* l'arrivée dépend de la tangente d'arrivée, et réciproquement */
        V3 t1 = v3_sub(v3_mul(u, cos(alpha)), v3_mul(n, sin(alpha)));
        E = v3_sub(cible, v3_mul(t1, arret));
        V3 corde = v3_sub(E, S);
        if (v3_len(corde) < 1e-12) break;
        u = v3_norm(corde);
        n = v3_norm(v3_sub(n, v3_mul(u, v3_dot(n, u))));
    }
    double L = v3_len(v3_sub(E, S));
    V3 t0 = v3_add(v3_mul(u, cos(alpha)), v3_mul(n, sin(alpha)));
    arc_creer(&v->arc, S, v3_add(S, v3_mul(t0, 0.5 * L / cos(alpha))), E);
    v->alphaArc = alpha;
    v->arretVoyage = arret;
    v->arcPret = 1;
}

static void commencer_voyage(Voyage *v) {
    const Destination *d = &v->dest[v->suivante];
    if (!v->arcPret) preparer_arc(v);
    v->arcPret = 0;
    V3 E = v->arc.E;
    if (!v->traverseeActive && est(d, "trou_noir")) {   /* vu presque par la tranche, depuis le point d'arrivée */
        V3 o = v3_norm(cote_par_defaut(v3_sub(E, d->centre)));
        V3 w = v3_sub(NORD, v3_mul(o, v3_dot(NORD, o)));
        if (v3_len(w) < 1e-3) w = v3_sub(v3(1, 0, 0), v3_mul(o, o.x));
        v->normales[v->suivante] = v3_norm(v3_add(v3_mul(o, 0.1736), v3_mul(v3_norm(w), 0.9848)));
        v->aNormale[v->suivante] = 1;
    }
    if (!v->traverseeActive && est_systeme(d)) fixer_plan_orbite_depuis(v, v->suivante, E);
    v->longueur = v->arc.longueur;
    v->s = 0;
    double v0 = v->r.vitesseDepartAL * PC_PAR_AL;
    v->v0a = v0;
    v->v0b = v0 < 0.5 * d->vue ? v0 : 0.5 * d->vue;
    v->sansArret = 0;
    if (v->traverseeActive) { v->v0a = v0; v->v0b = v0; v->sansArret = !est(d, "extremite"); }
    /* roulis : proportionnel à la vitesse de virage (vitesse × courbure vers la droite), réglé pour que le plus fort
       vaille inclinaison × alpha ; nul au repos */
    v->omegaPic = 0;
    for (int k = 1; k < 200 && v->alphaArc > 0; k++) {
        double s = v->longueur * k / 200, reste = v->longueur - s;
        double a = profil(v, s, v->v0a), b = profil(v, reste, v->v0b);
        V3 T, K;
        arc_etat(&v->arc, arc_w(&v->arc, reste), &T, &K);
        V3 dr = v3_cross(T, NORD);
        if (v3_len(dr) < 1e-6) continue;
        double om = fabs((a < b ? a : b) * v3_dot(K, v3_norm(dr)));
        if (om > v->omegaPic) v->omegaPic = om;
    }
    v->roulisMax = borne(v->r.inclinaison, 0, 3) * v->alphaArc;
    v->phase = PH_VOYAGE; v->t = 0;
    V3 T, K;
    arc_etat(&v->arc, 1, &T, &K);
    v->cam.avant = T;
    v->cam.droite = v->droiteBase;
    base(&v->cam);
    v->droiteBase = v->cam.droite;
}

/* Virage : le regard pivote vers le départ de l'arc du voyage qui suit, autour d'un axe fixe. Demi-tour (cible juste
   derrière) : autour de la verticale de l'écran, comme on tourne la tête. */
static void commencer_virage(Voyage *v) {
    preparer_arc(v);
    V3 T, K;
    arc_etat(&v->arc, 1, &T, &K);
    v->avant0 = v->cam.avant;
    v->avant1 = T;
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
    v->droiteBase = v->cam.droite;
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
    v->cam.pos = v3_sub(d[v->ici].centre, v3_mul(regard(v, v->ici, v3(0, 0, 0)), d[v->ici].vue));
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
    v->cam.pos = v3_sub(d->centre, v3_mul(regard(v, v->suivante, v->cam.pos), d->vue));
    v->saut = 1; v->vitesse = 0; v->arcPret = 0;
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
        v->suivante = i; v->enSaut = 1; v->dureeArrivee = duree; v->arcPret = 0;
        commencer_voyage(v);
        return;
    }
    v->cam.pos = v3_sub(d->centre, v3_mul(regard(v, i, v->cam.pos), d->vue));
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
    commencer_virage(v);
}

static void etape_suivante(Voyage *v) {
    v->ici = v->suivante;
    v->etapeT = (v->etapeT + 1) % 4;
    v->suivante = v->etapesT[v->etapeT];
    if (est(&v->dest[v->ici], "extremite")) commencer_virage(v);                    /* au bord : demi-tour */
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
    v->ici = a; v->etapeT = 1; v->suivante = v->etapesT[1]; v->arcPret = 0;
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
        v->orbiteAngle += 1.5 * M_PI / 180 * rampe * dt * v->orbiteSens;     /* 1,5°/s, départ et arrêt en douceur (3 s) */
        v->cam.pos = v3_add(v->dest[v->ici].centre, v3_tourner(v->orbiteDepart, v->orbiteAxe, v->orbiteAngle));
        viser(v, v->dest[v->ici].centre);
        if (v->t >= v->dureeIci) {
            v->suivante = choisir_suivante(v);
            commencer_virage(v);
        }
    } else if (v->phase == PH_VIRAGE) {
        double x = lisse(v->t / (v->r.dureeVirage > 0.1 ? v->r.dureeVirage : 0.1));
        double c = borne(v3_dot(v->avant0, v->avant1), -1, 1), ang = acos(c);
        v->cam.avant = ang < 1e-6 ? v->avant1 : v3_tourner(v->avant0, v->axeVirage, ang * x);
        base(&v->cam);
        v->droiteBase = v->cam.droite;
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
        V3 T, K;
        v->cam.pos = arc_etat(&v->arc, arc_w(&v->arc, v->longueur - v->s), &T, &K);
        v->cam.avant = T;
        v->cam.droite = v->droiteBase;
        base(&v->cam);
        v->droiteBase = v->cam.droite;
        if (v->omegaPic > 0) rouler(&v->cam, v->roulisMax * borne(v->vitesse * v3_dot(K, v->cam.droite) / v->omegaPic, -1.2, 1.2));
        double tol = v->arretVoyage > 0 ? fmin(fmax(1e-7 * v->longueur, 1e-6), 1e-3 * v->arretVoyage) : fmax(1e-7 * v->longueur, 1e-6);
        if (v->longueur - v->s < tol) {
            v->vitesse = 0;
            if (v->traverseeActive) etape_suivante(v);
            else if (v3_len(v3_sub(v->cam.pos, ds->centre)) < 0.5 * ds->vue) {
                /* traversée arrêtée en route vers un bord : rien à contempler là, on repart ailleurs */
                v->ici = v->suivante; v->suivante = choisir_suivante(v);
                commencer_virage(v);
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
