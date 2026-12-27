/* Gaia r27 — l'essai RAVECHECK : RaveCheck 3 du fil ShapeShiftShaver (sss/ravecheck.c, copié sans un octet changé),
   dans le journal unique : les mêmes 20 scènes par chaque moteur RAVE, les points attendus, la comparaison au
   moteur logiciel d'Apple. Ses lignes (SCENE, EXPECT, COMPARE, ENGINE) sont gardées telles quelles.
   Comment : ravecheck.c est inclus ici, son « main » renommé (jamais appelé). On n'écrit aucun fichier : ni
   RaveCheck.txt (son texte va au journal, scène par scène), ni les images .ppm.
   Ecart voulu : RaveCheck finit en laissant un contexte et une texture non détruits (le moteur doit les lâcher à la
   fin du programme) ; ici d'autres essais suivent dans le même programme, donc rien n'est laissé. */
#include "commun_mac9.h"
#include "../noyau.h"
#include "../plateforme.h"
#define main ravecheck_main_d_origine
#define volApp rc_vol_inutile                  /* ses deux variables de dossier : même nom que les nôtres */
#define dirApp rc_dir_inutile
#define pow rc_pow                             /* la bibliothèque mathématique n'est pas liée : la nôtre suffit pour 256 tons */
#include "../maths.h"
#include "sss/ravecheck.c"
#undef pow
#undef main
#undef volApp
#undef dirApp

double rc_pow(double a, double b) { return a > 0 ? (double)m_exp2((float)b * m_log2((float)a)) : 0.0; }
static int compte(const char *mot) {             /* combien de fois « mot » dans le texte en attente */
    long i, j;
    int n = 0;
    for (i = 0; i < nJournal; i++) {
        for (j = 0; mot[j] && i + j < nJournal && journal[i + j] == mot[j]; j++) ;
        if (!mot[j]) n++;
    }
    return n;
}

/* Fait RaveCheck dans la fenêtre plein écran de Gaia (scènes de 256 x 256 au milieu de l'écran).
   Rend le nombre de scènes faites ; « verdict » (100 caractères au moins) : une ligne du résumé. */
int ravecheck_essai(WindowPtr fen, char *verdict) {
    GDHandle gd = GetMainDevice();
    int s, e, i, n = 0, bons = 0, differents = 0, connus = 0, scenesFaites = 0;
    Texte v;
    const char *arret = 0;
    Rect noir;
    verdict[0] = 0;
    nJournal = 0;
    win = fen;
    dev.type = 1; dev.m[0] = (long)gd; dev.m[1] = dev.m[2] = dev.m[3] = dev.m[4] = 0;
    place.left = ((**gd).gdRect.right - (**gd).gdRect.left - W) / 2;
    place.top = ((**gd).gdRect.bottom - (**gd).gdRect.top - H) / 2;
    place.right = place.left + W; place.bottom = place.top + H;
    j_txt("RaveCheck " VERSION " - the same scenes by every RAVE engine (ShapeShiftShaver) - in Gaia " GV_VERSION); j_end();
    j_txt("Screen: "); j_nb((**(**gd).gdPMap).pixelSize); j_txt(" bits per point ; scenes of 256 x 256 at "); j_nb(place.left); j_txt(","); j_nb(place.top); j_end();
    nEng = 0; apple = -1;
    if (!bind_rave()) { j_txt("No RAVE library (QuickDraw 3D Accelerator) in this Mac OS."); j_end(); arret = "RAVE absent : rien fait"; }
    else {
        make_textures();
        list_engines();
        e = brightness();
        if (e) { j_txt("ShapeShiftShaver's 3D brightness, undone for the comparison: "); j_nb(e); j_txt(" %"); j_end(); }
        if (nEng == 0) { j_txt("No RAVE engine for the main screen."); j_end(); arret = "aucun moteur RAVE : rien fait"; }
        else if (apple < 0) { j_txt("Apple's software engine is not among them: no comparison, only the expected points."); j_end(); }
        for (e = 0; e < nEng; e++) {
            if (!mac9_est_raveogl(eng[e].name) || mac9_raveogl) { n++; continue; }
            j_txt("ENGINE "); j_nb(e + 1); j_txt(" has its own test, RAVEOGL, at the end."); j_end();
        }
    }
    mac9_journal_ajouter(journal, nJournal);
    nJournal = 0;
    for (s = 0; !arret && s < SCENES && !pf_interrompu(); s++) {
        for (e = 0; e < nEng; e++) {
            drawn[e] = 0;
            if (mac9_est_raveogl(eng[e].name) && !mac9_raveogl) continue;        /* r30 : à part, à la fin */
            if (s == 0 || mac9_raveogl) {
                Texte q;
                t_init(&q, 128);
                t_ajout(&q, "RaveCheck, scene "); t_entier(&q, s + 1); t_ajout(&q, ", "); t_ajout(&q, eng[e].name);
                gaia_etape(q.b);
                pf_free(q.b);
            }
            run_scene(s, e);
            i = compte("DIFFERENT");
            if (drawn[e]) check_expected(s, e);
            if (e == apple) connus += compte("DIFFERENT") - i;     /* r37 : le logiciel d'Apple, toujours les deux mêmes points (texa32, texdecal) */
        }
        for (e = 0; e < nEng; e++)
            if (apple >= 0 && e != apple && drawn[e] && drawn[apple]) compare(s, e);
        bons += compte(" ; ok");
        differents += compte("DIFFERENT");
        mac9_journal_ajouter(journal, nJournal);         /* scène par scène : après une panne, les précédentes y sont */
        nJournal = 0;
        scenesFaites++;
    }
    if (!arret) {
        for (e = 0; e < nEng; e++) if (!mac9_est_raveogl(eng[e].name) || mac9_raveogl) { check_levels(e); check_memory(e); }
        bons += compte(" ; ok");
        differents += compte("DIFFERENT");
        j_txt("Nothing left undeleted here (other tests follow in the same program)."); j_end();
        j_txt("Normal end."); j_end();
        mac9_journal_ajouter(journal, nJournal);
        nJournal = 0;
    }
    {                                            /* la dernière scène s'efface */
        GrafPtr avant;
        GetPort(&avant); SetPort((GrafPtr)fen);
        SetRect(&noir, (short)place.left, (short)place.top, (short)place.right, (short)place.bottom);
        ForeColor(blackColor); PaintRect(&noir);
        SetPort(avant);
    }
    t_init(&v, 128);
    if (arret) t_ajout(&v, arret);
    else {
        t_entier(&v, scenesFaites); t_ajout(&v, " scenes, "); t_entier(&v, n); t_ajout(&v, n > 1 ? " moteurs ; points : " : " moteur ; points : ");
        t_entier(&v, bons); t_ajout(&v, " bons, "); t_entier(&v, differents - connus); t_ajout(&v, differents > connus ? " DIFFERENT" : " different");
        if (connus) { t_ajout(&v, " (+ "); t_entier(&v, connus); t_ajout(&v, " du logiciel d'Apple, connus)"); }
        if (apple < 0) t_ajout(&v, " ; pas de moteur Apple");
    }
    for (i = 0; i < 99 && i < v.n; i++) verdict[i] = v.b[i];
    verdict[i] = 0;
    pf_free(v.b);
    return scenesFaites;
}
