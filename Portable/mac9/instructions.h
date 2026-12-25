/* GaiaVoyage — sonde 0.15, Mac OS 9 (PowerPC) : banc d'instructions (demande du fil ShapeShiftShaver).
   Chaque essai : une boucle déroulée 8 fois, valeurs dans les registres ; f(n) fait n tours et rend une empreinte
   (CRC-32 des registres de résultat, et du FPSCR ou du VSCR). Le temps est mesuré par banc_sss.c. */
#ifndef GV_INSTRUCTIONS_H
#define GV_INSTRUCTIONS_H

typedef struct {
    const char *nom;            /* sans espace : « fpu.fadd.denorm », « av.vmaddfp.nj0 »… */
    unsigned long (*f)(long n);
    short k;                    /* instructions (ou séquences) mesurées par tour */
    short var;                  /* opérandes : bit 0 dénormaux ; bit 1 VSCR[NJ] = 1 (AltiVec) */
    short fam;                  /* 0 entiers, branchements, mémoire ; 1 FPU double ; 2 FPU simple ;
                                   3 AltiVec flottant ; 4 AltiVec entier et mémoire */
    const char *unite;          /* ce que compte k : « instr », « seq » (séquence décrite par le nom) */
    long ia, ib;                /* valeurs de départ (essais entiers) */
} Instr;

int instr_liste(const Instr **liste);
void instr_preparer(const Instr *t);        /* opérandes, VSCR (NJ) selon la variante */
void instr_finir(void);                     /* FPSCR et VSCR rendus tels qu'au lancement */
void instr_sauver(void);                    /* au lancement : FPSCR et VSCR d'origine */
unsigned long instr_vide(long n);           /* la boucle seule (mtctr, bdnz) */
extern unsigned long instr_etat;            /* r29 : si non nul, remplace le FPSCR dans l'empreinte (résultat seul) */
unsigned long instr_fpscr(void);
extern int instr_altivec;                        /* 1 si le processeur a AltiVec (rempli par banc_sss.c) */

#endif
