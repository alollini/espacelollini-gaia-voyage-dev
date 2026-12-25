/* Sonde 68k — voir jit_labo.sh : le processeur 68k de Basilisk II (interpreteur ou JIT) execute nu68k.c, sans systeme. */
#include "sysdeps.h"
#include "cpu_emulation.h"
#include "main.h"
#include "prefs.h"
#include "emul_op.h"
#include "m68k.h"
#include "memory.h"
#include "readcpu.h"
#include "newcpu.h"
extern uint8 *RAMBaseHost; extern uint32 RAMSize; extern uintptr MEMBaseDiff; extern bool UseJIT;
#include <sys/mman.h>
#include <signal.h>
#include <ucontext.h>
int CPUType=4; bool CPUIs68060=false; int FPUType=0; bool TwentyFourBitAddressing=false; uint32 InterruptFlags=0;
extern bool quit_program;
void EmulOp(uint16 op, struct M68kRegisters *r) { fprintf(stderr,"EmulOp %x\n",op); exit(2); }
uint16 emulated_ticks=0; void cpu_do_check_ticks(void) { }
void idle_resume(void) {} void idle_wait(void) {}
static void lire(const char *n, uint32 a) { FILE *f=fopen(n,"rb"); long k=fread(RAMBaseHost+a,1,4000000,f); fclose(f); if (a==0x200000) put_long(0x1ffffc,k); }
extern void m68k_compile_execute(void); static const char *sortief;
static void fini(const char *nom) { uint32 n=get_long(0x3ffffc); FILE *f=fopen(nom,"wb"); fwrite(RAMBaseHost+0x400000,1,n,f); fclose(f); fprintf(stderr,"%u octets, fini %d\n",n,get_long(0x3ffff8)); }
static void mort(int s) { signal(s,SIG_DFL); fprintf(stderr,"SIGNAL %d (%s)\n",s,strsignal(s)); fini(sortief); _exit(3); }
int main(int c, char **v) { sortief=v[3];
    RAMSize=16<<20; RAMBaseHost=(uint8*)mmap(0,RAMSize+65536,3,MAP_PRIVATE|MAP_ANON|MAP_32BIT,-1,0); signal(SIGSEGV,mort); signal(SIGFPE,mort); signal(SIGILL,mort); signal(SIGABRT,mort); MEMBaseDiff=(uintptr)RAMBaseHost; 
    if (c>5) CPUType=atoi(v[5]);
    if (c>6) FPUType=atoi(v[6]);
    Init680x0(); fprintf(stderr,"JIT %d\n",UseJIT);
    lire(v[1],0x10000); lire(v[2],0x200000);
    m68k_reset();
    m68k_areg(regs,7)=0x9000; m68k_setpc(strtoul(v[4],0,16)); regs.s=1; regs.intmask=7; MakeSR(); regs.vbr=0;
    for (int i=2;i<64;i++) { put_long(4*i,0x8000+4*i); put_word(0x8000+4*i,0x7100); }
    put_long(0x3ffff0,FPUType);
    quit_program=false;
    extern void set_cache_state(int); if (UseJIT) { set_cache_state(1); m68k_compile_execute(); } else m68k_execute();
    fini(v[3]); return 0;
}
bool PrefsFindBool(const char *n) { if (!strcmp(n,"jitdebug")) return false; if (!strcmp(n,"jitfpu")) return !getenv("SANSFPU"); if (!strcmp(n,"jit")) return !getenv("SANSJIT"); return true; }
int32 PrefsFindInt32(const char *n) { return 8192; }
const char *PrefsFindString(const char *n, int i) { return 0; }
