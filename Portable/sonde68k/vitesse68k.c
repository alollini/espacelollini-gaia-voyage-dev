/* Sonde 68k — les vitesses (voir vitesse68k.h). Millions d'instructions par seconde = instr x tours / temps. Le CRC-32 est
   celui de Gaia (../mac9/crc68k.c), dont on a déjà les vitesses partout : 10 instructions par octet. */
#include "vitesse68k.h"
typedef unsigned int u32;
unsigned long crc68k(const unsigned char *p, long n, const unsigned long *table, unsigned long crc);

static unsigned char *zone;
static unsigned long table[256];

void v68_preparer(unsigned char *m) {
    unsigned long i, j, c;
    for (i = 0; i < 256; i++) { c = i; for (j = 0; j < 8; j++) c = c & 1 ? 0xEDB88320ul ^ c >> 1 : c >> 1; table[i] = c; }
    for (i = 0; i < 65536; i++) m[i] = (unsigned char)(i * 131 ^ i >> 5);
    zone = m;
}

static u32 v_crc(u32 n) {                                                /* un tour : 256 octets */
    unsigned long c = 0;
    u32 i;
    for (i = 0; i < n; i++) c = crc68k(zone + (i & 63) * 256, 256, table, c);
    return (u32)c;
}
static u32 v_copie(u32 n) {                                              /* un tour : 32 octets, 10 instructions */
    unsigned long *a, *b;
    u32 k, i;
    for (; n; n -= k) {                                                  /* par morceaux de 32 Ko au plus */
        k = n < 1024 ? n : 1024;
        a = (unsigned long *)zone; b = (unsigned long *)(zone + 32768); i = k;
        __asm__ volatile ("1:  move.l (%0)+,(%1)+\n move.l (%0)+,(%1)+\n move.l (%0)+,(%1)+\n move.l (%0)+,(%1)+\n"
                          "    move.l (%0)+,(%1)+\n move.l (%0)+,(%1)+\n move.l (%0)+,(%1)+\n move.l (%0)+,(%1)+\n"
                          "    subq.l #1,%2\n    bne.s 1b" : "+a"(a), "+a"(b), "+d"(i) : : "cc", "memory");
    }
    return (u32)((unsigned long *)(zone + 32768))[77];
}
static u32 v_appels(u32 n) {                                             /* un appel comme en fait un compilateur : 14 instructions */
    u32 x = 0;
    __asm__ volatile ("    bra.s 2f\n"
                      "1:  link %%a6,#-8\n    move.l %%d3,-(%%sp)\n    move.l 8(%%a6),%%d3\n    addq.l #3,%%d3\n    move.l %%d3,%%d0\n"
                      "    move.l (%%sp)+,%%d3\n    unlk %%a6\n    rts\n"
                      "2:  move.l %0,-(%%sp)\n    bsr.s 1b\n    move.l %%d0,%0\n    addq.l #4,%%sp\n    subq.l #1,%1\n    bne.s 2b"
                      : "+d"(x), "+d"(n) : : "d0", "cc", "memory");
    return x;
}
static u32 v_calcul(u32 n) {                                             /* registres seulement : 16 instructions */
    u32 x = 0x12345678u, y = 0x9E3779B9u, t;
    __asm__ volatile ("1:  move.l %0,%2\n    lsl.l #5,%2\n    eor.l %2,%0\n    add.l %1,%0\n    move.l %0,%2\n    lsr.l #7,%2\n    eor.l %2,%0\n"
                      "    swap %1\n    sub.l %0,%1\n    mulu.w %0,%2\n    add.l %2,%1\n    rol.l #3,%1\n    and.l #0x7ffffffd,%2\n    or.l %2,%0\n"
                      "    subq.l #1,%3\n    bne.s 1b" : "+d"(x), "+d"(y), "=&d"(t), "+d"(n) : : "cc");
    return x ^ y;
}
static u32 v_tableau(u32 n) {                                            /* parcours d'un tableau, branchement selon la donnée : 8 instructions */
    u32 s = 0, i = 0, v;
    __asm__ volatile ("1:  move.l (%5,%1.l*4),%2\n    add.l %2,%0\n    bcc.s 2f\n    addq.l #1,%1\n    bra.s 3f\n"
                      "2:  addq.l #1,%1\n    nop\n3:  and.l #8191,%1\n"
                      "    subq.l #1,%3\n    bne.s 1b" : "+d"(s), "+d"(i), "=&d"(v), "+d"(n) : "0"(s), "a"(zone) : "cc", "memory");
    return s;
}
static const Vitesse LISTE[] = {
    {"crc32", "CRC-32, 10 instructions par octet", 2560, 256, v_crc, 0x5410ef8cu},
    {"copie", "copie de memoire, move.l (a0)+,(a1)+", 10, 32, v_copie, 0x9516ab2cu},
    {"appels", "appel, link, movem, unlk, retour", 14, 0, v_appels, 3000},
    {"calcul", "decalages, ou exclusif, mulu, rotations", 16, 0, v_calcul, 0xd1597ef1u},
    {"tableau", "lecture indexee, addition, branchement", 8, 0, v_tableau, 0x152b82e8u},
};
int v68_liste(const Vitesse **l) { *l = LISTE; return (int)(sizeof LISTE / sizeof LISTE[0]); }
