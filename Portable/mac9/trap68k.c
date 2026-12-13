/* GaiaVoyage — sonde 0.15 : code 68k (ressource 'GV68' 131) qui appelle des traps en boucle : BlockMove, HLock,
   HUnlock, GetHandleSize, GetResource (A-line, traités par l'émulateur 68k puis par les routines natives). Le
   résultat est refait en PowerPC par la sonde et comparé. */
#include <Memory.h>
#include <Resources.h>
unsigned long trap68k(long n, unsigned char *a, unsigned char *b, Handle h) {
    unsigned long s = 0;
    long i;
    for (i = 0; i < n; i++) {
        Handle r;
        BlockMove(a, b, 64);
        HLock(h);
        HUnlock(h);
        r = GetResource('GV68', 129);
        s = s * 31 + b[i & 63] + (unsigned long)(GetHandleSize(h) & 0xFF) + (r != 0 ? 7 : 0);
        a[i & 63] = (unsigned char)(a[i & 63] + 1);
    }
    return s;
}
