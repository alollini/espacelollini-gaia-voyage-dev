/* GaiaVoyage — banc d'essai, Mac OS 9 : calcul vectoriel AltiVec (G4, G5), compilé à part avec -maltivec et appelé
   seulement si le système annonce AltiVec (Gestalt 'ppcf'). Même essai que SSE sous Windows : 4 chaînes de
   vecteurs de 4 flottants, multiplication puis addition : 32 opérations par tour. */
#include "../plateforme.h"

typedef float v4 __attribute__((vector_size(16)));

double vecteurs_altivec(long n) {
    v4 a = { 1.0f, 1.1f, 0.9f, 1.05f }, b = a, c = a, d = a;
    v4 k1 = { 0.999999f, 0.999999f, 0.999999f, 0.999999f }, k2 = { 0.000001f, 0.000001f, 0.000001f, 0.000001f };
    long i, tours = 1000;
    double t = 0.0;
    volatile float puits;
    (void)n;
    for (;;) {
        double t0 = pf_secondes();
        for (i = 0; i < tours; i++) { a = a * k1 + k2; b = b * k1 + k2; c = c * k1 + k2; d = d * k1 + k2; }
        t = pf_secondes() - t0;
        if (t > 0.3 || tours > 400000000L) break;
        tours *= 4;
    }
    puits = a[0] + b[1] + c[2] + d[3];
    (void)puits;
    return t > 0 ? 32.0 * (double)tours / t / 1.0e6 : 0.0;
}
