/* GaiaVoyage — noyau portable : fonctions mathématiques (voir maths.h). */
#include "maths.h"

typedef union { float f; unsigned int u; } FU;      /* même ordre d'octets que le flottant, sur tout processeur */

float m_abs(float x) { return x < 0.0f ? -x : x; }

float m_floor(float x) {
    int i = (int)x;                                  /* tronque vers zéro */
    return (float)(x < (float)i ? i - 1 : i);
}

/* Racine carrée : estimation par les bits (méthode de Quake III), puis 3 pas de Newton. Les G3 et G4 n'ont pas
   d'instruction de racine carrée ; sur x86, le processeur en a une, plus rapide et exacte. */
float m_sqrt(float x) {
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
    float r;
    __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x));     /* instruction du processeur, sans bibliothèque */
    return x <= 0.0f ? 0.0f : r;
#else
    FU v;
    float y;
    if (x <= 0.0f) return 0.0f;
    v.f = x;
    v.u = 0x5f3759dfu - (v.u >> 1);                  /* 1/racine(x), à 3 % près */
    y = v.f;
    y = y * (1.5f - 0.5f * x * y * y);
    y = y * (1.5f - 0.5f * x * y * y);
    y = y * (1.5f - 0.5f * x * y * y);
    return x * y;
#endif
}

/* 2^x : entier le plus proche dans l'exposant, reste (entre -0,5 et 0,5) par un polynôme de degré 6 (erreur < 2e-7) */
float m_exp2(float x) {
    FU v;
    float f, p;
    int i;
    if (x > 127.0f) x = 127.0f;
    if (x < -126.0f) return 0.0f;
    i = (int)m_floor(x + 0.5f);
    f = x - (float)i;
    p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * (0.00133336f
        + f * 0.00015404f)))));
    v.f = p;
    v.u += (unsigned int)i << 23;
    return v.f;
}

/* log2(x) : exposant, puis la mantisse ramenée autour de 1 (polynôme en (m-1)/(m+1), erreur < 1e-6) */
float m_log2(float x) {
    FU v;
    int e;
    float m, t, t2;
    if (x <= 0.0f) return -126.0f;
    v.f = x;
    e = (int)((v.u >> 23) & 0xFF) - 127;
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;         /* mantisse dans [1, 2[ */
    m = v.f;
    if (m > 1.41421356f) { m *= 0.5f; e += 1; }      /* dans [0,71 ; 1,41] */
    t = (m - 1.0f) / (m + 1.0f); t2 = t * t;
    return (float)e + t * (2.88539008f + t2 * (0.96179669f + t2 * (0.57707801f + t2 * 0.41220947f)));
}

float m_exp(float x) { return m_exp2(x * 1.44269504f); }
float m_log10(float x) { return m_log2(x) * 0.30102999f; }
float m_pow(float x, float y) { return x <= 0.0f ? 0.0f : m_exp2(y * m_log2(x)); }

/* sinus : ramené dans [-pi, pi], puis dans [-pi/2, pi/2], polynôme de degré 9 (erreur < 1e-6) */
float m_sin(float x) {
    float x2;
    x = x - 6.28318531f * m_floor(x * 0.15915494f + 0.5f);
    if (x > 1.57079633f) x = 3.14159265f - x;
    else if (x < -1.57079633f) x = -3.14159265f - x;
    x2 = x * x;
    return x * (1.0f + x2 * (-0.16666667f + x2 * (0.00833333f + x2 * (-0.00019841f + x2 * 0.0000027526f))));
}
float m_cos(float x) { return m_sin(x + 1.57079633f); }
float m_tan(float x) { float c = m_cos(x); return m_sin(x) / (m_abs(c) < 1e-9f ? 1e-9f : c); }

/* arctangente sur [0, 1] (polynôme, erreur < 1e-5), étendue aux quatre quadrants */
static float atan01(float t) {
    float t2 = t * t;
    return t * (0.99997726f + t2 * (-0.33262347f + t2 * (0.19354346f + t2 * (-0.11643287f + t2 * (0.05265332f
           + t2 * -0.01172120f)))));
}
float m_atan2(float y, float x) {
    float ax = m_abs(x), ay = m_abs(y), a;
    if (ax < 1e-30f && ay < 1e-30f) return 0.0f;
    a = ax >= ay ? atan01(ay / ax) : 1.57079633f - atan01(ax / ay);
    if (x < 0.0f) a = 3.14159265f - a;
    return y < 0.0f ? -a : a;
}
float m_asin(float x) {
    if (x >= 1.0f) return 1.57079633f;
    if (x <= -1.0f) return -1.57079633f;
    return m_atan2(x, m_sqrt(1.0f - x * x));
}
