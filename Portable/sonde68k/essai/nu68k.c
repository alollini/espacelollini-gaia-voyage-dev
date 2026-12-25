/* Sonde 68k — le cœur sans système (« nu »), pour un processeur simulé : adresse 0x10000, cas68k.dat à 0x200000 (sa
   taille à 0x1FFFFC), blocs à 0x300000, texte produit à 0x400000 (sa longueur à 0x3FFFFC), 1 à 0x3FFFF8 à la fin ;
   0x3FFFF0 : non nul s'il y a un coprocesseur. Départ : l'adresse de _start (m68k-linux-gnu-nm).
     m68k-linux-gnu-gcc -O2 -m68020 -ffreestanding -fno-builtin -nostdlib -static -Wl,-Ttext=0x10000,--build-id=none,-N \
        essai/nu68k.c coeur68k.c -o nu.elf ; m68k-linux-gnu-objcopy -O binary nu.elf nu.bin      (-DS68_CHAUD=1 : plus vite) */
#include "../coeur68k.h"
void principal(void);
#define MOT(a) (*(volatile u32 *)(a))
void s68_sortie(const char *t, long n) { u8 *d = (u8 *)0x400000 + MOT(0x3FFFFC); MOT(0x3FFFFC) += (u32)n; while (n--) *d++ = (u8)*t++; }
void s68_code_neuf(void *p, long n) { (void)p; (void)n; MOT(0x3FFFF4) = MOT(0x3FFFF4) + 1; }
int s68_arret(void) { return 0; }
u32 s68_us(void) { return 0; }
__asm__("    .section .text.debut,\"ax\"\n    .globl _start\n_start:\n    move.l #0x9000,%sp\n    jsr principal\n    move.l #1,0x3FFFF8\n1:  .short 0x7100\n    bra 1b\n");
static void ecrire(const char *s) { long n = 0; while (s[n]) n++; s68_sortie(s, n); }
void principal(void) {
    const S68Groupe *g;
    int i, k;
    MOT(0x3FFFFC) = 0;
    ecrire("# ShapeShift Probe 68k 1.0\n# processeur simule\n");
    if (s68_ouvrir((const u8 *)0x200000, (long)MOT(0x1FFFFC), (u8 *)0x300000) < 0) { ecrire("# cas illisibles\n"); return; }
    k = s68_groupes(&g);
    s68_fpu = MOT(0x3FFFF0) != 0;                                         /* posé par le simulateur */
    for (i = 0; i < k; i++) s68_groupe(i);
    ecrire("# done\n");
}
