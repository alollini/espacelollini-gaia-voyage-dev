/* GaiaVoyage — banc d'essai (0.13) : mesure ce que la machine sait faire, domaine par domaine, puis le rendu des
   étoiles à plusieurs définitions et plusieurs budgets ; écrit « GaiaVoyage journal.txt » à côté du programme,
   complété après chaque étape (si la machine plante en route, le début du journal reste).
   Durée : quelques dizaines de secondes sur un Mac récent, quelques minutes sur un G4 ou dans un émulateur (chaque
   essai s'arrête à 1,5 s ; un budget plus gros n'est pas essayé si une image prend déjà plus de 2 s). */
#include "noyau.h"
#include "maths.h"
#include "plateforme.h"

#define JOURNAL "GaiaVoyage journal.txt"

static Texte J;
static void ecrire(void) { pf_ecrire(JOURNAL, J.b, J.n); }

/* entier avec espaces entre les milliers : 411 298 */
static void t_milliers(Texte *t, long v) {
    char s[32];
    int i = 30, k = 0;
    unsigned long u = v < 0 ? (unsigned long)(-v) : (unsigned long)v;
    s[31] = 0;
    do {
        if (k && k % 3 == 0) s[i--] = ' ';
        s[i--] = (char)('0' + (int)(u % 10)); u /= 10; k++;
    } while (u && i > 1);
    if (v < 0) s[i--] = '-';
    t_ajout(t, s + i + 1);
}
/* colonne : texte complété par des espaces jusqu'à n caractères (UTF-8 : les accents comptent pour un) */
static void t_col(Texte *t, const char *s, int n) {
    int k = 0;
    const char *p;
    t_ajout(t, s);
    for (p = s; *p; p++) if (((unsigned char)*p & 0xC0) != 0x80) k++;
    while (k++ < n) t_ajout(t, " ");
}
static void t_reel_col(Texte *t, double v, int d, int n) {   /* nombre aligné à droite sur n caractères */
    Texte x;
    int k;
    t_init(&x, 32);
    t_reel(&x, v, d);
    for (k = (int)x.n; k < n; k++) t_ajout(t, " ");
    t_ajout(t, x.b);
    pf_free(x.b);
}

/* ------------------------------------------------------------------ calcul */
static volatile u32 puits_u;
static volatile float puits_f;
static volatile double puits_d;
static u32 *memA, *memB;
#define MEM_MOTS (1L << 18)                         /* 1 Mo */

static double essai_entiers(long n) {
    u32 x = 12345u, y = 1u, z = 0u;
    long i;
    double t = pf_secondes();
    for (i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; y ^= x >> 7; z += y & 0xFFu; }   /* 6 opérations */
    puits_u = x + y + z;
    return pf_secondes() - t;
}
static double essai_flottants(long n) {             /* 4 chaînes indépendantes : 8 opérations par tour */
    float a = 1.0f, b = 1.1f, c = 0.9f, d = 1.05f, k1 = 0.999999f, k2 = 0.000001f;
    long i;
    double t = pf_secondes();
    for (i = 0; i < n; i++) { a = a * k1 + k2; b = b * k1 + k2; c = c * k1 + k2; d = d * k1 + k2; }
    puits_f = a + b + c + d;
    return pf_secondes() - t;
}
static double essai_doubles(long n) {
    double a = 1.0, b = 1.1, c = 0.9, d = 1.05, k1 = 0.999999, k2 = 0.000001;
    long i;
    double t = pf_secondes();
    for (i = 0; i < n; i++) { a = a * k1 + k2; b = b * k1 + k2; c = c * k1 + k2; d = d * k1 + k2; }
    puits_d = a + b + c + d;
    return pf_secondes() - t;
}
static double essai_fonctions(long n) {             /* exp et racine : 2 appels par tour */
    float s = 0.0f, x = 0.5f;
    long i;
    double t = pf_secondes();
    for (i = 0; i < n; i++) { s += m_exp(-x) + m_sqrt(x); x += 0.0001f; if (x > 8.0f) x = 0.5f; }
    puits_f = s;
    return pf_secondes() - t;
}
static double essai_copie(long n) {                 /* n Mo copiés */
    long i, k;
    double t = pf_secondes();
    for (k = 0; k < n; k++) {
        u32 *a = memA, *b = memB;
        for (i = 0; i < MEM_MOTS; i += 4) { b[i] = a[i]; b[i + 1] = a[i + 1]; b[i + 2] = a[i + 2]; b[i + 3] = a[i + 3]; }
        memA[k & 1023] += 1u;
    }
    puits_u = memB[77];
    return pf_secondes() - t;
}
static double essai_lecture(long n) {               /* n Mo lus */
    long i, k;
    u32 s = 0;
    double t = pf_secondes();
    for (k = 0; k < n; k++)
        for (i = 0; i < MEM_MOTS; i += 4) s += memA[i] ^ memA[i + 1] ^ memA[i + 2] ^ memA[i + 3];
    puits_u = s;
    return pf_secondes() - t;
}

/* répète l'essai en quadruplant le nombre de tours jusqu'à 0,3 s ; résultat : millions par seconde */
static double cadence(double (*essai)(long), double par_tour, long n0) {
    long n = n0;
    double t;
    for (;;) {
        t = essai(n);
        if (t > 0.3 || n > 400000000L) break;
        n *= 4;
        if (pf_interrompu()) return -1.0;
    }
    return t > 0.0 ? par_tour * (double)n / t / 1.0e6 : 0.0;
}

static void ligne_mesure(const char *nom, double v, const char *unite) {
    t_ajout(&J, "  "); t_col(&J, nom, 34);
    if (v < 0) t_ajout(&J, "    (interrompu)");
    else { t_reel_col(&J, v, v < 10 ? 2 : 1, 10); t_ajout(&J, " "); t_ajout(&J, unite); }
    t_ajout(&J, "\n");
}

/* ------------------------------------------------------------------ rendu */
typedef struct { const char *nom; float pos[3], cible[3]; float l, b; int vers_cible; } Scene;

static const Scene SCENES[3] = {
    { "Soleil, vers le centre galactique", { 0, 0, 0 }, { 0, 0, 0 }, 0.0f, 0.0f, 0 },
    { "Soleil, vers Orion", { 0, 0, 0 }, { 0, 0, 0 }, 209.0f, -19.4f, 0 },
    { "Pléiades vues de 45 pc", { -81.34f, 19.31f, -36.28f }, { -121.50f, 28.85f, -54.19f }, 0, 0, 1 },
};
static const long BUDGETS[8] = { 2000, 5000, 10000, 20000, 50000, 100000, 200000, 400000 };
static const int DEFS[3][2] = { { 320, 240 }, { 640, 480 }, { 1024, 768 } };

typedef struct { double fps; long budget; } Meilleur;

/* rend l'image tant qu'il le faut (au moins 2 fois, jusqu'à 1,5 s ou 30 images) ; moyennes par étape */
static int essai_rendu(const Ciel *c, Rendu *r, const Camera *cam, Temps *moy, double *fps) {
    Temps t;
    int n = 0;
    double debut = pf_secondes(), aff = 0.0, ta;
    moy->selection = moy->etoiles = moy->lueurs = moy->ciel = moy->ecran = moy->total = 0.0;
    moy->lues = moy->dessinees = moy->taches = 0;
    rendu_image(r, c, cam, &t);                     /* première image : le budget s'ajuste */
    while (n < 30 && (n < 2 || pf_secondes() - debut < 1.5)) {
        rendu_image(r, c, cam, &t);
        ta = pf_secondes();
        pf_afficher(r->image, r->p.W, r->p.H);
        aff += pf_secondes() - ta;
        moy->selection += t.selection; moy->etoiles += t.etoiles; moy->lueurs += t.lueurs;
        moy->ciel += t.ciel; moy->ecran += t.ecran; moy->total += t.total;
        moy->lues = t.lues; moy->dessinees = t.dessinees; moy->taches = t.taches;
        n++;
        if (pf_interrompu()) return 1;
    }
    moy->selection /= n; moy->etoiles /= n; moy->lueurs /= n; moy->ciel /= n; moy->ecran /= n; moy->total /= n;
    aff /= n;
    *fps = 1.0 / (moy->total + aff);
    moy->ecran += aff;                              /* « écran » : courbe de tons + recopie à l'écran */
    return 0;
}

static void ms(double s) { t_reel_col(&J, s * 1000.0, s < 0.01 ? 2 : 1, 8); }

int banc_lancer(void) {
    Ciel ciel;
    unsigned char *bloc = 0;
    const char *source;
    long taille, i;
    int err, s, d, b, interrompu = 0;
    double t0 = pf_secondes(), t, v;
    Meilleur meilleur15[3], meilleur25[3];

    t_init(&J, 16384);
    t_ligne(&J, "GaiaVoyage " GV_VERSION " — banc d'essai (noyau portable, rendu sur le processeur)");
    t_ajout(&J, "Plateforme : "); t_ligne(&J, pf_nom());
    pf_infos(&J);
    t_ajout(&J, "\n");
    ecrire();

    /* ---- 1. données */
    pf_message("Lecture du catalogue réduit…");
    t = pf_secondes();
    source = "GaiaPetit (dans l'application)";               /* 0.13 : Mac OS 9, rangé dans l'application */
    taille = pf_lire_integre(&bloc);
    if (taille < 0) { source = "GaiaPetit.bin"; taille = pf_lire("GaiaPetit.bin", &bloc); }
    if (taille < 0) { source = "GaiaPetit.dat"; taille = pf_lire("GaiaPetit.dat", &bloc); }
    t = pf_secondes() - t;
    t_ligne(&J, "1. Données");
    if (taille < 0) {
        t_ligne(&J, "  Catalogue réduit introuvable : GaiaPetit.bin doit être posé à côté du programme.");
        ecrire(); return 1;
    }
    err = ciel_ouvrir(&ciel, bloc, taille);
    if (err) {
        t_ajout(&J, "  "); t_ajout(&J, source); t_ajout(&J, " illisible (erreur "); t_entier(&J, err); t_ligne(&J, ")."); ecrire(); return 1;
    }
    t_ajout(&J, "  "); t_ajout(&J, source); t_ajout(&J, " : "); t_reel(&J, taille / 1.0e6, 1); t_ajout(&J, " Mo lus en ");
    t_reel(&J, t, 2); t_ajout(&J, " s ("); t_reel(&J, t > 0 ? taille / 1.0e6 / t : 0, 1); t_ajout(&J, " Mo/s) ; ");
    t_milliers(&J, (long)ciel.nf); t_ajout(&J, " feuilles, "); t_milliers(&J, (long)ciel.ne);
    t_ajout(&J, " étoiles ("); t_entier(&J, (long)ciel.K); t_ligne(&J, " au plus par feuille)\n");
    ecrire();

    /* ---- 2. calcul */
    t_ligne(&J, "2. Calcul (millions par seconde ; mémoire : Mo/s)");
    pf_message("Calcul : entiers…");     v = cadence(essai_entiers, 6.0, 20000);   ligne_mesure("entiers (32 bits)", v, "M op/s");
    pf_message("Calcul : flottants…");   v = cadence(essai_flottants, 8.0, 20000); ligne_mesure("flottants, simple précision", v, "M flop/s");
    pf_message("Calcul : doubles…");     v = cadence(essai_doubles, 8.0, 20000);   ligne_mesure("flottants, double précision", v, "M flop/s");
    pf_message("Calcul : fonctions…");   v = cadence(essai_fonctions, 2.0, 5000);  ligne_mesure("fonctions (exponentielle, racine)", v, "M appels/s");
    memA = (u32 *)pf_alloc(sizeof(u32) * MEM_MOTS); memB = (u32 *)pf_alloc(sizeof(u32) * MEM_MOTS);
    if (memA && memB) {
        for (i = 0; i < MEM_MOTS; i++) { memA[i] = (u32)i * 2654435761u; memB[i] = 0; }
        pf_message("Calcul : mémoire…");
        v = cadence(essai_copie, 1.0e6, 1); ligne_mesure("mémoire, copie (1 Mo)", v, "Mo/s");      /* n Mo */
        v = cadence(essai_lecture, 1.0e6, 1); ligne_mesure("mémoire, lecture (1 Mo)", v, "Mo/s");
    }
    if (memA) pf_free(memA);
    if (memB) pf_free(memB);
    t_ajout(&J, "\n");
    ecrire();
    if (pf_interrompu()) { interrompu = 1; goto fin; }

    /* ---- 3. affichage 2D : recopie d'une image à l'écran */
    t_ligne(&J, "3. Affichage 2D (image recopiée à l'écran)");
    for (d = 0; d < 3; d++) {
        Params p;
        Rendu r;
        int n = 0;
        double debut;
        p.W = DEFS[d][0]; p.H = DEFS[d][1]; p.champ = 60; p.magLimite = 10; p.budget = 1000; p.K = 16;
        p.ciel = 1; p.lueurs = 0; p.anim = 0;
        if (rendu_creer(&r, &p)) { t_ligne(&J, "  (mémoire insuffisante)"); break; }
        for (i = 0; i < (long)p.W * p.H; i++) r.image[i] = (u32)((i * 2654435761u) >> 8) & 0x00303030u;
        debut = pf_secondes();
        while (n < 60 && (n < 3 || pf_secondes() - debut < 1.0)) { pf_afficher(r.image, p.W, p.H); n++; }
        t = (pf_secondes() - debut) / n;
        t_ajout(&J, "  "); t_entier(&J, p.W); t_ajout(&J, " × "); t_entier(&J, p.H); t_ajout(&J, " : ");
        t_reel(&J, 1.0 / t, 1); t_ajout(&J, " images/s ("); t_reel(&J, 4.0 * p.W * p.H / t / 1.0e6, 1);
        t_ligne(&J, " Mo/s)");
        rendu_detruire(&r);
        if (pf_interrompu()) { interrompu = 1; break; }
    }
    t_ajout(&J, "\n");
    ecrire();
    if (interrompu) goto fin;

    /* ---- 4. rendu des étoiles */
    t_ligne(&J, "4. Rendu des étoiles (ms par image ; « écran » : courbe de tons et recopie)");
    t_ligne(&J, "   budget   lues  dessinées  taches  sélection  étoiles  lueurs   ciel   écran   total  images/s");
    for (d = 0; d < 3; d++) { meilleur15[d].fps = 0; meilleur15[d].budget = 0; meilleur25[d] = meilleur15[d]; }
    for (s = 0; s < 3 && !interrompu; s++) {
        for (d = 0; d < 3 && !interrompu; d++) {
            Params p;
            Rendu r;
            Camera cam;
            const Scene *sc = &SCENES[s];
            p.W = DEFS[d][0]; p.H = DEFS[d][1]; p.champ = 60; p.magLimite = 10; p.K = (int)ciel.K;
            p.ciel = 1; p.lueurs = 1; p.budget = 1000; p.anim = 0;
            if (rendu_creer(&r, &p)) { t_ligne(&J, "  (mémoire insuffisante pour cette définition)"); break; }
            if (sc->vers_cible) camera_viser(&cam, sc->pos, sc->cible); else camera_direction(&cam, sc->pos, sc->l, sc->b);
            t_ajout(&J, "  "); t_ajout(&J, sc->nom); t_ajout(&J, ", "); t_entier(&J, p.W); t_ajout(&J, " × ");
            t_entier(&J, p.H); t_ajout(&J, "\n");
            for (b = 0; b < 8; b++) {
                Temps m;
                double fps;
                char msg[96];
                Texte tm;
                r.p.budget = (int)BUDGETS[b]; r.ajust = 0.0f;
                t_init(&tm, 96); t_ajout(&tm, "Rendu : "); t_ajout(&tm, sc->nom); t_ajout(&tm, ", budget ");
                t_entier(&tm, BUDGETS[b]);
                for (i = 0; i < tm.n && i < 95; i++) msg[i] = tm.b[i];
                msg[i] = 0; pf_free(tm.b);
                pf_message(msg);
                if (essai_rendu(&ciel, &r, &cam, &m, &fps)) { interrompu = 1; break; }
                t_ajout(&J, "  "); { Texte x; t_init(&x, 24); t_milliers(&x, BUDGETS[b]); t_col(&J, "", 7 - (int)x.n); t_ajout(&J, x.b); pf_free(x.b); }
                { Texte x; t_init(&x, 24); t_milliers(&x, m.lues); t_col(&J, "", 8 - (int)x.n); t_ajout(&J, x.b); pf_free(x.b); }
                { Texte x; t_init(&x, 24); t_milliers(&x, m.dessinees); t_col(&J, "", 11 - (int)x.n); t_ajout(&J, x.b); pf_free(x.b); }
                { Texte x; t_init(&x, 24); t_milliers(&x, m.taches); t_col(&J, "", 8 - (int)x.n); t_ajout(&J, x.b); pf_free(x.b); }
                t_ajout(&J, "   "); ms(m.selection); ms(m.etoiles); ms(m.lueurs); ms(m.ciel); ms(m.ecran);
                ms(1.0 / fps); t_reel_col(&J, fps, 1, 9); t_ajout(&J, "\n");
                if (s == 0) {                                     /* conseil : d'après la première scène */
                    if (fps >= 15.0 && BUDGETS[b] > meilleur15[d].budget) { meilleur15[d].budget = BUDGETS[b]; meilleur15[d].fps = fps; }
                    if (fps >= 25.0 && BUDGETS[b] > meilleur25[d].budget) { meilleur25[d].budget = BUDGETS[b]; meilleur25[d].fps = fps; }
                }
                ecrire();
                if (m.total > 2.0 || m.lues < BUDGETS[b] / 2) break;     /* trop lent, ou plus rien à lire */
            }
            rendu_detruire(&r);
        }
    }
    t_ajout(&J, "\n");
    ecrire();
    if (interrompu) goto fin;

    /* ---- 5. voyage : 60 images, du Soleil vers les Pléiades, au budget conseillé pour 15 images/s en 640 × 480 */
    {
        Params p;
        Rendu r;
        Camera cam;
        Temps tm;
        int k, n = 60;
        double debut;
        long budget = meilleur15[1].budget > 0 ? meilleur15[1].budget : 2000;
        p.W = 640; p.H = 480; p.champ = 60; p.magLimite = 10; p.K = (int)ciel.K; p.ciel = 1; p.lueurs = 1; p.anim = 0;
        p.budget = (int)budget;
        t_ajout(&J, "5. Voyage (60 images, du Soleil vers les Pléiades, 640 × 480, budget ");
        t_milliers(&J, budget); t_ligne(&J, ")");
        pf_message("Voyage vers les Pléiades…");
        if (!rendu_creer(&r, &p)) {
            debut = pf_secondes();
            for (k = 0; k < n; k++) {
                float pos[3], cible[3] = { -121.50f, 28.85f, -54.19f }, a = 0.9f * (float)k / (float)n;
                double ta;
                pos[0] = cible[0] * a; pos[1] = cible[1] * a; pos[2] = cible[2] * a;
                camera_viser(&cam, pos, cible);
                rendu_image(&r, &ciel, &cam, &tm);
                ta = pf_secondes(); pf_afficher(r.image, p.W, p.H); (void)ta;
                if (pf_interrompu()) { interrompu = 1; break; }
            }
            t = pf_secondes() - debut;
            if (!interrompu) {
                t_ajout(&J, "  "); t_reel(&J, n / t, 1); t_ajout(&J, " images/s en moyenne (");
                t_reel(&J, t, 1); t_ligne(&J, " s)");
            }
            rendu_detruire(&r);
        }
        t_ajout(&J, "\n");
        ecrire();
    }
    if (interrompu) goto fin;

    /* ---- 6. conseil */
    t_ligne(&J, "6. Réglage conseillé (d'après « Soleil, vers le centre galactique »)");
    for (d = 0; d < 3; d++) {
        t_ajout(&J, "  "); t_entier(&J, DEFS[d][0]); t_ajout(&J, " × "); t_entier(&J, DEFS[d][1]); t_ajout(&J, " : ");
        if (meilleur25[d].budget) { t_ajout(&J, "25 images/s jusqu'à "); t_milliers(&J, meilleur25[d].budget); t_ajout(&J, " étoiles ; "); }
        if (meilleur15[d].budget) { t_ajout(&J, "15 images/s jusqu'à "); t_milliers(&J, meilleur15[d].budget); t_ligne(&J, " étoiles"); }
        else t_ligne(&J, "moins de 15 images/s même avec 2 000 étoiles");
    }

    /* ---- 7. calcul vectoriel, en dernier : dans un émulateur, c'est l'essai le plus risqué (si la machine
       plante ici, tout le reste est déjà dans le journal) */
    t_ajout(&J, "\n");
    t_ligne(&J, "7. Calcul vectoriel (AltiVec sur G4 et G5, SSE sur PC)");
    ecrire();
    pf_message("Calcul : vecteurs…");
    v = pf_vecteurs(1000000L);
    if (v > 0) ligne_mesure("vecteurs, 4 flottants à la fois", v, "M flop/s");
    else t_ligne(&J, "  absent, ou non mesuré sur cette plateforme");

fin:
    t_ajout(&J, "\n");
    if (interrompu) t_ligne(&J, "(banc interrompu)");
    t_ajout(&J, "Durée du banc : "); t_reel(&J, pf_secondes() - t0, 1); t_ligne(&J, " s");
    ecrire();
    pf_message(interrompu ? "Banc interrompu : journal écrit." : "Banc terminé : GaiaVoyage journal.txt est à côté du programme.");
    ciel_fermer(&ciel);
    if (bloc) pf_free(bloc);
    return 0;
}
