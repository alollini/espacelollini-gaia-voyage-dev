/* Gaia r32 — la création du monde calculé, chronométrée (idée d'Alex, 26 déc. 2026). r36 (Alex) : toujours faite, en premier, sans case
   à cocher : on ne peut rien afficher sans monde, et l'orbite, l'animation et le visuel dessinent tous celui-ci. Deux mesures du même calcul, en petit (5 passages, le meilleur) puis en grand (une fois, gardé) ; les
   empreintes disent si le processeur calcule juste (entiers et flottants simples, sans fmadd). Lignes « NIVEAU » : pour
   Outils/niveau.py ; leurs noms ne changent jamais. */
#include <MacTypes.h>
#include "commun_mac9.h"
#include "../monde.h"
#include "../plateforme.h"

int gaia_tout_arreter(void);                                /* main_sonde_mac9.c */
static int dernier = -1, depart, part;
static int avance(int pc) {
    pc = depart + pc * part / 100;
    if (pc != dernier) {
        Texte t;
        dernier = pc;
        t_init(&t, 100);
        t_ajout(&t, "Création d'un monde calculé d'après Gaia DR4 : "); t_entier(&t, pc); t_ajout(&t, " %");
        pf_message(t.b);
        pf_free(t.b);
    }
    return gaia_tout_arreter();
}
static void hexa(Texte *t, u32 v) {
    char s[9];
    int i;
    for (i = 7; i >= 0; i--) { s[i] = "0123456789abcdef"[v & 15]; v >>= 4; }
    s[8] = 0;
    t_ajout(t, s);
}
static int juste(Texte *t, const char *quoi, u32 lue, u32 attendue) {
    t_ajout(t, "# empreinte "); t_ajout(t, quoi); t_ajout(t, " : "); hexa(t, lue);
    if (lue == attendue) { t_ligne(t, " juste"); return 1; }
    t_ajout(t, " FAUSSE, attendue "); hexa(t, attendue); t_ligne(t, " : ce processeur calcule faux");
    return 0;
}
static void niveau(Texte *t, const char *nom, double v, const char *unite) {
    t_ajout(t, "NIVEAU "); t_ajout(t, nom); t_ajout(t, " "); t_reel(t, v, v < 10.0 ? 3 : v < 1000.0 ? 1 : 0); t_ajout(t, " "); t_ligne(t, unite);
}
int monde_essai(char *verdict) {
    unsigned char *m = 0;
    long n = pf_lire_integre(&m);
    Texte t;
    MondeBilan b;
    Ciel c;
    const char *source;
    double te = 1e9, tc = 1e9;
    int i, e = 1, bon = 1;
    t_init(&t, 3000);
    t_ajout(&t, "Aucun catalogue : "); t_entier(&t, n); t_ligne(&t, " octets de mesures (Gaia DR4, amas de Hunt et Reffert 2024, photos de 17 nebuleuses), le reste est calcule, toujours pareil");
    if (n > 0) for (i = 0; i < 5; i++) {                       /* le petit monde : 69 381 étoiles, carte 256 x 128 */
        depart = i * 3; part = 3;
        e = monde_creer(&c, m, n, 1, avance, &b);
        if (e) break;
        if (b.t_etoiles < te) te = b.t_etoiles;
        if (b.t_carte < tc) tc = b.t_carte;
        if (i == 4 || b.e_etoiles != monde_attendu(1, 0) || b.e_carte != monde_attendu(1, 1)) {
            bon &= juste(&t, "petit monde, etoiles", b.e_etoiles, monde_attendu(1, 0));
            bon &= juste(&t, "petit monde, carte  ", b.e_carte, monde_attendu(1, 1));
        }
        if (i == 4) {
            niveau(&t, "monde.etoiles", te > 0 ? (double)c.ne / te * 1.0e-3 : 0.0, "ketoiles/s");
            niveau(&t, "monde.carte", tc > 0 ? (double)c.cw * (double)c.ch / tc * 1.0e-6 : 0.0, "Mpixels/s");
        }
        monde_detruire(&c);
    }
    if (m) pf_free(m);
    if (!e) {
        depart = 15; part = 85;
        sonde_ciel_rendre();
        b.vraies = 0;
        e = sonde_ciel(&c, &source, 0, avance, &b);
    }
    if (!e) {
        int entier = c.cw == 1024;
        t_entier(&t, (long)c.ne); t_ajout(&t, " etoiles : "); t_entier(&t, b.vraies); t_ajout(&t, " vraies (les plus brillantes de Gaia), ");
        t_entier(&t, b.champ); t_ajout(&t, " du champ, "); t_entier(&t, b.amas); t_ajout(&t, " dans "); t_entier(&t, b.d_amas);
        t_ajout(&t, " amas et "); t_entier(&t, b.complexes); t_ajout(&t, " pouponnieres ; "); t_entier(&t, b.nebules); t_ajout(&t, " nebuleuses, dont "); t_entier(&t, (long)c.nmod); t_ligne(&t, " vraies");
        t_entier(&t, (long)c.nf); t_ajout(&t, " feuilles, "); t_entier(&t, (long)c.nb); t_ajout(&t, " branches ; carte "); t_entier(&t, c.cw); t_ajout(&t, " x ");
        t_entier(&t, c.ch); t_ajout(&t, " ; memoire "); t_reel(&t, (double)b.octets * 1e-6, 1); t_ajout(&t, " Mo ; etoiles en "); t_reel(&t, b.t_etoiles, 2);
        t_ajout(&t, " s, carte en "); t_reel(&t, b.t_carte, 2); t_ligne(&t, " s");
        bon &= juste(&t, "monde entier, etoiles", b.e_etoiles, monde_attendu(!entier, 0));
        bon &= juste(&t, "monde entier, carte  ", b.e_carte, monde_attendu(!entier, 1));
        bon &= juste(&t, "nebuleuses           ", b.e_nebules, monde_attendu(!entier, 2));
        if (!entier) t_ligne(&t, "Memoire insuffisante pour le monde entier : le petit sert aux essais suivants.");
        n = t.n;
        t_reel(&t, b.t_etoiles + b.t_carte, 1); t_ajout(&t, " s pour "); t_entier(&t, (long)c.ne); t_ajout(&t, " etoiles");
        t_ajout(&t, bon ? " ; empreintes justes" : " ; EMPREINTE FAUSSE"); if (!entier) t_ajout(&t, " ; petit monde");
    } else {
        t_ajout(&t, "erreur "); t_entier(&t, e); t_ligne(&t, " (1 : mesures illisibles ; 2 : memoire ; 3 : arrete)");
        n = t.n;
        t_ajout(&t, e == 3 ? "arrete" : e == 2 ? "ECHEC : memoire insuffisante" : "ECHEC : mesures illisibles");
    }
    for (i = 0; i < 99 && n + i < t.n; i++) verdict[i] = t.b[n + i];
    verdict[i] = 0;
    mac9_journal_ajouter(t.b, n);
    pf_free(t.b);
    return e ? e : bon ? 0 : 4;
}
