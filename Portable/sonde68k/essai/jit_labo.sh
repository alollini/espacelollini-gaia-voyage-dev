#!/bin/bash
# Sonde 68k — le traducteur (JIT) de Basilisk II sans Mac ni ROM : son vrai source, avec un petit main (jit_labo.cpp).
#   bash jit_labo.sh <depot ShapeShiftShaver> <dossier de travail>          (Linux x86-64, g++, m68k-linux-gnu-gcc)
#   puis, dans ce dossier : ./labj nu.bin cas68k.dat sortie.txt $(cat deb) 4 1      (SANSJIT=1 devant : l'interpreteur)
# et compare.py des deux sorties. Avec la r79 : 217 cas instables et un arret (abort), exactement comme chez Alex.
set -e
ici=$(cd "$(dirname "$0")" && pwd); S=$1/BasiliskII/src; mkdir -p "$2"; cd "$2"
cp -r $S/uae_cpu/* . ; cp -r $S/include inc; cp $S/CrossPlatform/vm_alloc.* $S/Unix/sysdeps.h $S/Unix/user_strings_unix.h .; cp "$ici/jit_labo.cpp" labj.cpp
cat > config.h <<'C'
#define HAVE_UNISTD_H 1
#define HAVE_FCNTL_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TIME_H 1
#define TIME_WITH_SYS_TIME 1
#define SIZEOF_SHORT 2
#define SIZEOF_INT 4
#define SIZEOF_LONG 8
#define SIZEOF_LONG_LONG 8
#define SIZEOF_VOID_P 8
#define SIZEOF_FLOAT 4
#define SIZEOF_DOUBLE 8
#define SIZEOF_LONG_DOUBLE 16
#define HAVE_LOFF_T 1
#define HAVE_CADDR_T 1
#define HAVE_CLOCK_GETTIME 1
#define DIRECT_ADDRESSING 1
#define ENABLE_VOSF 1
#define FPU_IEEE 1
#define FPU_UAE 0
#define HOST_FLOAT_FORMAT IEEE_FLOAT_FORMAT
#define X_DISPLAY_MISSING 1
#define HAVE_MMAP_VM 1
#define HAVE_MMAP_ANON 1
#define HAVE_SYS_MMAN_H 1
C
D="-DOS_linux -DHAVE_CONFIG_H -DUNALIGNED_PROFITABLE -DX86_64_ASSEMBLY -DOPTIMIZED_FLAGS -DUSE_JIT -DUSE_JIT_FPU -DDATADIR=\"x\""
I="-I. -Iinc -Icompiler -Ifpu"; CX="g++ -g -O2 -fwrapv -fno-strict-aliasing -fpermissive -w -std=gnu++14 $D $I"
[ -f comptbl.h ] || { gcc -w $D $I -o b68k build68k.c; ./b68k < table68k > cpudefs.cpp
$CX -c cpudefs.cpp readcpu.cpp; $CX -x c++ -c gencpu.c -o gencpu.o; $CX -x c++ -c compiler/gencomp.c -o gencomp.o
g++ -o gencpu gencpu.o readcpu.o cpudefs.o; ./gencpu; g++ -o gencomp gencomp.o readcpu.o cpudefs.o; ./gencomp; }
[ -f cpustbl_nf.o ] || { $CX -c cpustbl.cpp & $CX -DNOFLAGS -c cpustbl.cpp -o cpustbl_nf.o; $CX -c compstbl.cpp; wait
for p in 1 2 3 4 5 6 7 8; do echo "$CX -DPART_$p -c cpuemu.cpp -o cpuemu$p.o"; echo "$CX -DPART_$p -DNOFLAGS -c cpuemu.cpp -o cpuemu${p}_nf.o"; echo "$CX -DPART_$p -c compemu.cpp -o compemu$p.o"; done | xargs -P 2 -I{} sh -c '{}'; }
for f in newcpu.cpp basilisk_glue.cpp compiler/compemu_support.cpp compiler/compemu_fpp.cpp fpu/fpu_ieee.cpp vm_alloc.cpp labj.cpp; do o=$(basename $f .cpp).o; [ $o -nt $f ] && [ $o -nt compiler/codegen_x86.cpp ] || $CX -c $f -o $o; done
g++ -no-pie -o labj *cpuemu?.o cpuemu?_nf.o compemu?.o cpustbl.o cpustbl_nf.o compstbl.o cpudefs.o readcpu.o newcpu.o basilisk_glue.o compemu_support.o compemu_fpp.o fpu_ieee.o vm_alloc.o labj.o 2>&1 | sort -u | grep -o "undefined reference.*\|multiple.*" | sort | uniq -c | head -40
python3 -I "$ici/../gen_cases.py" .
sed 's/(void)p; (void)n; MOT/(void)p; (void)n; __asm__ volatile (".short 0xf4f8"); MOT/; s#"../coeur68k.h"#"coeur68k.h"#' "$ici/nu68k.c" > nu.c
m68k-linux-gnu-gcc -I"$ici/.." -O2 -m68020 -msoft-float -ffreestanding -fno-builtin -nostdlib -static -Wl,-Ttext=0x10000,--build-id=none,-N nu.c "$ici/../coeur68k.c" -o nu.elf
m68k-linux-gnu-objcopy -O binary nu.elf nu.bin; m68k-linux-gnu-nm nu.elf | grep ' _start$' | cut -d' ' -f1 > deb
