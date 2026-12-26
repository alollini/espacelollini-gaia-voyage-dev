/* Gaia r32 — essai du monde calculé sans Mac : temps, empreintes (à comparer entre processeurs), comptes, contrôle des branches.
   gcc -O2 -ffp-contract=off -IPortable Outils/monde/essai_monde.c Outils/monde/pont.c Portable/monde.c Portable/maths.c -o /tmp/essai_monde
   /tmp/essai_monde Portable/Monde.bin   (PowerPC : powerpc-linux-gnu-gcc -static -mcpu=7400, puis qemu-ppc) */
#include "monde.h"
#include "maths.h"
#include <stdio.h>
#include <stdlib.h>
static int dit(int pc) { static int d = -1; if (pc < 0) { d = -1; return 0; } if (pc < d && d < 200) { printf("AVANCE RECULE %d %d\n", d, pc); d = 1000; } if (d < 200) d = pc; return 0; }
int main(int ac, char **av) {
    static u8 m[400000];
    FILE *f = fopen(ac > 1 ? av[1] : "Portable/Monde.bin", "rb");
    long n = f ? (long)fread(m, 1, sizeof m, f) : 0, h[12] = {0}, vides = 0;
    int petit, k;
    for (petit = 1; petit >= 0; petit--) {
        Ciel c; MondeBilan b; u32 i, j;
        int e = (dit(-1), monde_creer(&c, m, n, petit, dit, &b));
        if (e) { printf("erreur %d\n", e); return 1; }
        printf("%s : %u feuilles, %u branches, %u etoiles (%ld vraies, %ld du champ, %ld de %ld amas, %ld pouponnieres), %ld nebuleuses %08x, %.1f Mo ; etoiles %08x en %.2f s ; carte %08x en %.2f s\n",
               petit ? "petit " : "entier", c.nf, c.nb, c.ne, b.vraies, b.champ, b.amas, b.d_amas, b.complexes, b.nebules, b.e_nebules, b.octets / 1e6, b.e_etoiles, b.t_etoiles, b.e_carte, b.t_carte);
        if (b.e_etoiles != monde_attendu(petit, 0) || b.e_carte != monde_attendu(petit, 1) || b.e_nebules != monde_attendu(petit, 2)) printf("EMPREINTE FAUSSE\n");
        for (i = 0; i < c.nb; i++) {               /* chaque branche contient ses feuilles, et sa suite la dépasse */
            const Branche *q = &c.b[i];
            if (q->suite <= i || q->suite > c.nb || q->fin <= q->debut || (i + 1 < q->suite && (c.b[i + 1].debut < q->debut || c.b[q->suite - 1].fin > q->fin))) { printf("BRANCHE %u FAUSSE\n", i); return 1; }
        }
        for (i = 0; i < c.nf; i++) {
            const Feuille *q = &c.f[i];
            if (!q->n) vides++;
            for (j = 1; j < q->n; j++) if (c.e[q->debut + j].m < c.e[q->debut + j - 1].m) { printf("FEUILLE %u MAL RANGEE\n", i); return 1; }
            if (!petit) for (j = 0; j < q->n; j++) {
                const Etoile *s = &c.e[q->debut + j];
                float a = q->h / 32767.f, x = q->c[0] + s->q[0] * a, y = q->c[1] + s->q[1] * a, z = q->c[2] + s->q[2] * a, M = s->m / 8.f - 14.f + 2.5f * m_log10(x * x + y * y + z * z + 1e-6f) - 5.f;
                for (k = 0; k < 12; k++) if (M <= k + 1) h[k]++;
            }
        }
        monde_detruire(&c);
    }
    printf("vues du Soleil, magnitude <= 2 a 10 :"); for (k = 1; k < 10; k++) printf(" %ld", h[k]); printf(" ; feuilles vides %ld\n", vides);
    return 0;
}
