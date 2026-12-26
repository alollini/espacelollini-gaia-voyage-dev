/* Laboratoire du traducteur x86-64 de Ptolemy-Ports (PP), sans Mac OS ni Mac (25 déc. 2026, demandes 2 et 4 à PP).
   1. lswi et stswi sur une page que rien d'autre n'a touchée, puis la même après un lwz (corrigé par PP dans la p5 ;
      ma correction, fausse après une faute de page, est retirée : leur essai est ports/lab/lswi-test.c).
   2. sc et twi 31 (les appels de Classic au noyau) : l'aller-retour vers le vecteur et rfi.
   Depuis un clone de PP (rien n'est installé) :
   gcc -std=gnu11 -O2 -w -DPP_G4 -include ports/compat/pp_compat.h -Iports/compat -iquote include -iquote epicycle -iquote src \
     -iquote ports CHEMIN/labo_pp.c ports/translator.c ports/fma-bits.c ports/g4.c ports/nohv.c epicycle/interp.c \
     epicycle/mmu.c epicycle/altivec.c -o /tmp/labo_pp -pthread -lm && PP_SOFT_FMA=1 /tmp/labo_pp */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
enum { RAM = 16 << 20 };
#define X(d, a, b, xo) (31u << 26 | (d) << 21 | (a) << 16 | (b) << 11 | (xo) << 1)
#define SPR(n) (((n) & 31) << 16 | ((n) >> 5) << 11)
#define MFSPR(d, n) (31u << 26 | (d) << 21 | SPR(n) | 339 << 1)
#define MTSPR(n, s) (31u << 26 | (s) << 21 | SPR(n) | 467 << 1)
static uint8_t *ram;
static uint32_t ici, code = 0x10000;
static void w(uint32_t x) { wbe32(ram + ici, x); ici += 4; }
static double heure(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int sys_call(CPU *c) { ppc_exception(c, 0xC00, c->pc, 0); return 0; }
static uint32_t arret(CPU *c, int spr, int ecrit, uint32_t v) { (void)spr; (void)ecrit; (void)v; c->halted = 1; return 0; }
/* 8 fois « i1 ; i2 » par tour ; fin : sc avec r0 = DEAD0001, que le vecteur reconnaît (mtdec, donc arret()) */
static void essai(const char *nom, uint32_t ea, uint32_t i1, uint32_t i2, int classic, int tours) {
    static CPU cpu;
    CPU *c = &cpu;
    double t;
    ici = code;
    w(0x7D2903A6);
    for (int i = 0; i < 8; i++) { w(i1); w(i2); }
    w(0x4200FFC0); w(0x3C00DEAD); w(0x60000001); w(0x44000002); w(0x48000000);
    memset(c, 0, sizeof *c);
    c->mem = ram; c->preg[0] = (PRegion){0, RAM, ram, 0}; c->npreg = 1; c->sys = 2; c->spr[287] = 0x80030102u; c->env_spr = arret;
    c->msr = MSR_FP | MSR_VEC | MSR_ME;
    if (classic) { c->spr[528] = c->spr[536] = 0x1FF; c->spr[529] = c->spr[537] = 2; c->msr |= MSR_IR | MSR_DR | MSR_PR; }
    c->pc = code; c->gpr[9] = tours; c->gpr[3] = ea;
    code += 0x1000;
    t = heure(); jit_run(c); t = heure() - t;
    printf("%-46s %9.1f ns\n", nom, t / tours / 8 * 1e9);
}
int main(void) {
    static const uint32_t lwz = 32u << 26 | 5 << 21 | 3 << 16, stw = 36u << 26 | 5 << 21 | 3 << 16, addi = 0x38C60001;
    ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    pt_jit_count = 0;
    for (int k = 0; k < 2; k++) {                 /* vecteurs 0x700 (twi : SRR0 + 4) et 0xC00 (sc) */
        ici = k ? 0xC00 : 0x700;
        w(MTSPR(272, 11)); w(0x3D60DEAD); w(0x616B0001); w(0x7C005800); w(0x4182001C); w(MFSPR(11, 26));
        w(k ? 0x60000000 : 0x396B0004); w(MTSPR(26, 11)); w(MFSPR(11, 272)); w(0x4C000064); w(0x60000000); w(MTSPR(22, 11)); w(0x48000000);
    }
    essai("lswi, stswi 16 octets, page neuve", 0x400060, X(5, 3, 16, 597), X(5, 3, 16, 725), 0, 200000);
    essai("lwz, stw, cette page", 0x400060, lwz, stw, 0, 200000);
    essai("lswi, stswi, la meme page ensuite", 0x400060, X(5, 3, 16, 597), X(5, 3, 16, 725), 0, 200000);
    essai("sc et retour, programme (BAT)", 0, addi, 0x44000002, 1, 200000);
    essai("twi 31 et retour, programme (BAT)", 0, addi, 0x0FE00000, 1, 200000);
    return 0;
}
