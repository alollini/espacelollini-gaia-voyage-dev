/* Gaia r27 — l'essai SONDE SSS : la Sonde 1.4 du fil ShapeShiftShaver (sss/probe_mac.c et sss/probe_core.c, copiés
   sans un octet changé), dans le journal unique. Le format de ses lignes est gardé tel quel, de « # ShapeShift
   Probe 1.4 » à « # done » : compare.py lit cette partie comme il lisait son fichier.
   Comment : probe_mac.c est inclus ici ; son « main » est renommé (jamais appelé), et son FSWrite devient l'ajout au
   journal. Tout le reste (banc de vitesse, BlockMoveData, code modifié, les 21 684 cas) est le code de SSS. */
#include <Files.h>
#include <Gestalt.h>
#include <Memory.h>
#include <OSUtils.h>
#include <Processes.h>
#include <Timer.h>
#include "commun_mac9.h"
#include "../noyau.h"
#include "../plateforme.h"

static long sonde_octets = 0;
static OSErr sonde_vers_journal(short ref, long *n, const void *b) {
    (void)ref;
    if (*n > 0) { mac9_journal_ajouter((const char *)b, *n); sonde_octets += *n; }
    return noErr;
}
#define FSWrite sonde_vers_journal
#define main sonde_sss_main_d_origine
#include "sss/probe_mac.c"
#undef main
#undef FSWrite

/* Fait la Sonde entière. Rend le nombre de cas faits ; « verdict » (100 caractères au moins) : une ligne du résumé. */
long sonde_sss_essai(char *verdict) {
    long sysv = 0, mach = 0, cput = 0, ppcf = 0, pclk = 0, bclk = 0, ram = 0, cas = 0;
    int vec, g, erreurs = 0, groupes = 0, i;
    unsigned long toc, t0;
    Ptr mctx, mcode;
    unsigned char *ctx;
    Texte v;
    verdict[0] = 0;
    Gestalt('sysv', &sysv); Gestalt('mach', &mach); Gestalt('cput', &cput); Gestalt('ppcf', &ppcf);
    Gestalt('pclk', &pclk); Gestalt('bclk', &bclk); Gestalt('ram ', &ram);
    vec = (ppcf >> 4) & 1;                       /* gestaltPowerPCHasVectorInstructions */
    g_buf = (char *)NewPtr(BUF_SIZE);
    mctx = NewPtr(CTX_SIZE + 32);
    mcode = NewPtr(RUNNER_VEC_WORDS * 4 + 32);
    if (!g_buf || !mctx || !mcode) {
        const char *m = "PAS FAITE : memoire insuffisante";
        if (g_buf) DisposePtr((Ptr)g_buf);
        if (mctx) DisposePtr(mctx);
        if (mcode) DisposePtr(mcode);
        g_buf = 0;
        for (i = 0; m[i]; i++) verdict[i] = m[i];
        verdict[i] = 0;
        mac9_journal_ajouter("Sonde : memoire insuffisante, essai saute.\n", 43);
        return 0;
    }
    g_len = 0; g_ref[0] = 1; g_ref[1] = 0;       /* un seul « fichier » : le journal */
    sonde_octets = 0; bm_calls = 0; bm_errors = 0;
    ctx = (unsigned char *)(((unsigned long)mctx + 31) & ~31UL);
    g_code = (unsigned char *)(((unsigned long)mcode + 31) & ~31UL);
    if (vec) { BlockMoveData(runner_vec, g_code, RUNNER_VEC_WORDS * 4); g_slot = RUNNER_VEC_SLOT; g_words = RUNNER_VEC_WORDS; }
    else     { BlockMoveData(runner_scl, g_code, RUNNER_SCL_WORDS * 4); g_slot = RUNNER_SCL_SLOT; g_words = RUNNER_SCL_WORDS; }
    flush_code(g_code, RUNNER_VEC_WORDS * 4);
    MakeDataExecutable(g_code, RUNNER_VEC_WORDS * 4);
    __asm__ volatile("mr %0,2" : "=r"(toc));
    g_tv[0] = (unsigned long)g_code;
    g_tv[1] = toc;

    outs("# ShapeShift Probe " VERSION "\r");
    outs("# gestalt"); outkv("sysv", sysv); outkv("mach", mach); outkv("cput", cput); outkv("ppcf", ppcf);
    outkv("pclk", pclk); outkv("bclk", bclk); outkv("ram", ram); outs("\r");
    outs("# start"); outkv("fpscr", read_fpscr()); if (vec) outkv("vscr", read_vscr(toc));
    outs(" cases="); outdec(probe_ncases); outkv("crc", probe_blob_crc()); outs("\r");
    flush_out();
    pf_message("Sonde de SSS : vitesse, BlockMoveData…");
    bench();
    blockmove_test();
    smc_test(toc);
    flush_out();
    probe_init();
    for (g = 0; g < probe_ngroups && !pf_interrompu(); g++) {
        ProbeEnv env;
        long n;
        Texte m;
        env.exec = mac_exec; env.out = out_cb; env.user = 0; env.vec = vec; env.eol = "\r";
        if ((probe_groups[g].flags & PG_VEC) && !vec) continue;
        t_init(&m, 120);
        t_ajout(&m, "Sonde de SSS : groupe "); t_entier(&m, g + 1); t_ajout(&m, " sur "); t_entier(&m, probe_ngroups);
        t_ajout(&m, ", "); t_ajout(&m, probe_groups[g].name); t_ajout(&m, ", "); t_entier(&m, probe_groups[g].count); t_ajout(&m, " cas…");
        if (m.b) { m.b[m.n] = 0; pf_message(m.b); }
        pf_free(m.b);
        outs("## "); outs(probe_groups[g].name); outs("\r");
        flush_out();                         /* si un groupe plante, les précédents sont sur le disque */
        t0 = usec();
        n = probe_run_group(&env, g, ctx);
        outs("# end"); outkv("us", usec() - t0); outs("\r");
        flush_out();
        groupes++;
        if (n < 0) erreurs++; else cas += probe_groups[g].count;
    }
    outs("# done\r");
    flush_out();
    DisposePtr((Ptr)g_buf); DisposePtr(mctx); DisposePtr(mcode);
    g_buf = 0;
    t_init(&v, 128);
    t_entier(&v, cas); t_ajout(&v, " cas, "); t_entier(&v, groupes); t_ajout(&v, " groupes");
    if (erreurs) { t_ajout(&v, ", "); t_entier(&v, erreurs); t_ajout(&v, " EN ERREUR"); }
    t_ajout(&v, " ; BlockMoveData : "); t_entier(&v, bm_errors); t_ajout(&v, " erreur(s) ; ");
    t_entier(&v, sonde_octets / 1024); t_ajout(&v, " ko au journal (a comparer par compare.py)");
    for (i = 0; i < 99 && i < v.n; i++) verdict[i] = v.b[i];
    verdict[i] = 0;
    pf_free(v.b);
    return cas;
}
