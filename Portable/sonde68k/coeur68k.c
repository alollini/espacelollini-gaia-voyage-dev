/* Sonde 68k — le cœur (voir coeur68k.h). Un lot de 128 cas à la fois : leur code est écrit dans deux blocs de 64 Ko (à
   deux adresses, pour reconnaître dans les résultats ce qui est une adresse), les caches sont vidés une fois, puis
   chaque cas s'exécute une fois dans chaque bloc et S68_CHAUD fois encore dans le premier. Un résultat qui change d'un
   passage à l'autre (l'interpréteur et le traducteur ne sont pas d'accord) est signalé : « instable= ».
   Autour de l'instruction essayée, rien que du 68000 ordinaire (movem, jmp, rts, scc, addx) : ni MOVE vers ou depuis
   CCR, ni CHK, CAS, TAS ou CMP2, puisque ce sont les suspectes. */
#include "coeur68k.h"

#define NCASES 128
#define CASE 128
#define DONNEES 0x4000L
#define NDON 512
#define PILE 0xF000L
#define SOUS 128                       /* octets de pile regardés sous PILE, et au-dessus */
#define SUR 64
#define NZONE (NDON + SOUS + SUR)
enum { X_ = 16, N_ = 8, Z_ = 4, V_ = 2, C_ = 1 };

/* ------------------------------------------------------------------ l'aller et le retour (assembleur) */
u32 s68_sp, s68_case, s68_ea7, s68_entree[15], s68_sort[16], s68_fx, s68_cadre[3];
u8 s68_fl[4];
u16 s68_vu;                            /* 1 : l'exception attendue a eu lieu */
void s68_courir(void), s68_capture(void), s68_piege(void);
int s68_fpu = 0;                       /* la plateforme y met 1 si un coprocesseur 68881 est là */
u32 s68_fe[24], s68_fs[24], s68_fcr, s68_fsr, s68_nul = 0;                            /* FP0 à FP7 avant et après, FPCR, FPSR */
void s68_courir_fpu(void), s68_capture_fpu(void);
/* Les seules instructions du coprocesseur de tout le programme (essai/sans_fpu.py le vérifie à chaque compilation) : un
   68k émulé par un Power Mac n'en a pas. Écrites en nombres : le reste est compilé avec -msoft-float, l'assembleur les
   refuserait. */
__asm__(
    "    .text\n    .even\n    .globl s68_courir_fpu\n    .globl s68_capture_fpu\n"
    "s68_courir_fpu:\n"
    "    .short 0xf239,0xd0ff\n    .long s68_fe\n"                     /* fmovem.x s68_fe,fp0-fp7 */
    "    .short 0xf239,0x8800\n    .long s68_nul\n"                              /* fmove.l #0,fpsr */
    "    .short 0xf239,0x9000\n    .long s68_fcr\n"                    /* fmove.l s68_fcr,fpcr */
    "    jmp s68_courir\n"
    "s68_capture_fpu:\n"
    "    .short 0xf239,0xf0ff\n    .long s68_fs\n"                     /* fmovem.x fp0-fp7,s68_fs */
    "    .short 0xf239,0xa800\n    .long s68_fsr\n"                    /* fmove.l fpsr,s68_fsr */
    "    .short 0xf239,0x9000\n    .long s68_nul\n"                              /* fmove.l #0,fpcr */
    "    jmp s68_capture\n");
__asm__(
    "    .text\n    .even\n    .globl s68_courir\n    .globl s68_capture\n    .globl s68_piege\n"
    "s68_courir:\n"
    "    movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
    "    move.l %sp,s68_sp\n"
    "    move.l s68_case,%d0\n"
    "    move.l s68_ea7,%sp\n"
    "    move.l %d0,-(%sp)\n"
    "    movem.l s68_entree,%d0-%d7/%a0-%a6\n"
    "    rts\n"                        /* vers la case : andi #0,ccr ; ori #x,ccr ; l'essai ; jmp s68_capture */
    "s68_capture:\n"
    "    movem.l %d0-%d7/%a0-%a7,s68_sort\n"
    "    smi s68_fl\n    seq s68_fl+1\n    svs s68_fl+2\n    scs s68_fl+3\n"
    "    move.l s68_sp,%sp\n"
    "    moveq #0,%d0\n    moveq #0,%d1\n    addx.l %d1,%d0\n"          /* X : le seul drapeau que move ne touche pas */
    "    move.l %d0,s68_fx\n"
    "    movem.l (%sp)+,%d2-%d7/%a2-%a6\n"
    "    rts\n"
    "s68_piege:\n"                     /* vecteurs 4 à 7, le temps d'un cas : l'exception note son cadre et revient à la capture */
    "    move.l (%sp),s68_cadre\n    move.l 4(%sp),s68_cadre+4\n    move.l 8(%sp),s68_cadre+8\n"
    "    move.l #s68_capture,2(%sp)\n"
    "    move.w #1,s68_vu\n"
    "    rte\n");

/* ------------------------------------------------------------------ texte */
static char tampon[4096];
static int nt = 0;
static void vider(void) { if (nt) s68_sortie(tampon, nt); nt = 0; }
static void car(char c) { if (nt >= (int)sizeof tampon) vider(); tampon[nt++] = c; }
static void mot(const char *s) { while (*s) car(*s++); }
static void hexa(u32 v, int n) { while (n-- > 0) car("0123456789abcdef"[v >> (4 * n) & 15]); }
static void entier(u32 v) { char c[12]; int n = 0; do c[n++] = (char)('0' + v % 10); while (v /= 10); while (n) car(c[--n]); }

/* ------------------------------------------------------------------ les cas */
static const u8 *cas;
static S68Groupe groupe[24];
static int ngroupes;
static long ncas;
static u32 crcFichier;
static u8 *bloc[2];
static u32 modele[2][NZONE / 4];       /* l'état de départ des données et de la pile, pour chaque bloc */
static u32 vus[3][NZONE / 4];          /* ce qu'on y trouve après : bloc 0, bloc 1, passage chaud */

static u32 l32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 l16(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }
static void e16(u8 *p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void e32(u8 *p, u32 v) { e16(p, v >> 16); e16(p + 2, v); }

long s68_ouvrir(const u8 *d, long taille, u8 *memoire) {
    u32 c = 0xffffffffu, t[16], k;
    int i, j;
    long n;
    const u8 *p;
    if (taille < 20 || l32(d) != 0x47563638u || l32(d + 4) != 1) return -1;
    ncas = (long)l32(d + 8); ngroupes = (int)l32(d + 12); crcFichier = l32(d + 16);
    if (ngroupes > 24) return -1;
    for (i = 0, p = d + 20; i < ngroupes; i++, p += 24) {
        for (j = 0; j < 12; j++) groupe[i].nom[j] = (char)p[j];
        groupe[i].nom[12] = 0;
        groupe[i].debut = l32(p + 12); groupe[i].nombre = l32(p + 16); groupe[i].risque = l32(p + 20);
    }
    cas = p;
    for (k = 0; k < 16; k++) { u32 x = k; for (j = 0; j < 4; j++) x = x & 1 ? 0xEDB88320u ^ x >> 1 : x >> 1; t[k] = x; }
    for (n = taille - (p - d); n > 0; n--) { c ^= *p++; c = t[c & 15] ^ c >> 4; c = t[c & 15] ^ c >> 4; }
    if (~c != crcFichier) return -2;
    bloc[0] = (u8 *)(((unsigned long)memoire + 0x1FFFFL) & ~0x1FFFFL);     /* multiple de 128 Ko : bloc 1 ne diffère que par un bit */
    bloc[1] = bloc[0] + S68_BLOC;
    return ncas;
}
int s68_groupes(const S68Groupe **g) { *g = groupe; return ngroupes; }
u32 s68_crc(void) { return crcFichier; }

/* l'état de départ d'un cas dans le bloc b ; écrit aussi son code dans sa case ; rend l'adresse du cas suivant */
static u32 entree[2][16];
static int npile, trou, vague, nmots, avecFpu;
static u32 entreeF[24], regleF;
static int codeEcrit;                  /* 1 : le code est déjà en place et les caches vidés : on n'y touche plus */
static const u8 *preparer(const u8 *p, int b, int c) {
    static u8 rebut[CASE];
    u32 base = (u32)(unsigned long)bloc[b];
    u8 *code = codeEcrit ? rebut : bloc[b] + c * CASE, *m = (u8 *)modele[b];
    int nov = p[1], i, ccr = p[2];
    nmots = p[0]; vague = p[3]; npile = 255; trou = -1;
    p += 4;
    for (i = 0; i < 8; i++) entree[b][i] = 0x9E3779B9u * (u32)(i + 1);
    for (i = 0; i < 7; i++) entree[b][8 + i] = base + DONNEES + 0x80 + 0x20 * i;
    entree[b][15] = base + PILE;
    for (i = 0; i < NZONE; i++) m[i] = (u8)(i * 37 + 11);
    for (i = 0; i < 8; i++) { entreeF[3 * i] = (u32)(0x3FFF + i) << 16; entreeF[3 * i + 1] = 0xC0000000u; entreeF[3 * i + 2] = 0; }
    regleF = 0;
    e32(code, 0x023C0000u);                                              /* andi #0,ccr */
    e32(code + 4, 0x003C0000u | (u32)ccr);                               /* ori #ccr,ccr */
    for (i = 0; i < nmots; i++) { code[8 + 2 * i] = *p++; code[9 + 2 * i] = *p++; }
    for (; i < nmots + 4; i++) e16(code + 8 + 2 * i, 0x4E71);            /* nop : place pour un saut trop long */
    e16(code + 8 + 2 * i, 0x4EF9); e32(code + 10 + 2 * i, (u32)(unsigned long)(avecFpu ? &s68_capture_fpu : &s68_capture));
    while (nov--) {
        int k = *p++;
        if (k < 0x10) { entree[b][k] = l32(p); p += 4; }
        else if (k < 0x20) { entree[b][8 + (k & 7)] = base + l32(p); p += 4; }
        else if (k == 0x20 || k == 0x21) {                               /* des octets, ou une adresse */
            long o = l16(p);
            u8 *d = o >= PILE - SOUS ? m + NDON + (o - (PILE - SOUS)) : m + (o - DONNEES);
            p += 2;
            if (k == 0x21) { e32(d, base + l32(p)); p += 4; }
            else { int n = *p++; while (n--) *d++ = *p++; }
        } else if (k == 0x22) { u8 *q = code + 8 + 2 * *p++; e32(q, l32(q) + base); }
        else if (k == 0x23) npile = *p++;
        else if (k == 0x24) trou = *p++;
        else if (k == 0x25) { regleF = l32(p); p += 4; }
        else for (i = 0; i < 3; i++, p += 4) entreeF[3 * (k & 7) + i] = l32(p);
    }
    return p;
}

/* un passage : l'état de départ est remis, le cas s'exécute, le résultat est relevé */
static u32 sorties[3][16], sortiesF[3][25];                              /* (et FP0 à FP7, FPSR) */
static int drapeaux[3];
static void copier(u32 *d, const u32 *s, int n) { while (n--) *d++ = *s++; }
static void passage(int b, int c, int ou) {                                /* ou : 0 bloc 0, 1 bloc 1, 2 passage chaud */
    u32 *don = (u32 *)(bloc[b] + DONNEES), *pil = (u32 *)(bloc[b] + PILE - SOUS), a7;
    u8 *v;
    long fin;
    copier(don, modele[b], NDON / 4); copier(pil, modele[b] + NDON / 4, (SOUS + SUR) / 4);
    copier(s68_entree, entree[b], 15);
    s68_ea7 = entree[b][15];
    s68_case = (u32)(unsigned long)(bloc[b] + c * CASE);
    s68_vu = 0;
    if (avecFpu) { copier(s68_fe, entreeF, 24); s68_fcr = regleF; s68_courir_fpu(); copier(sortiesF[ou], s68_fs, 24); sortiesF[ou][24] = s68_fsr; }
    else s68_courir();
    copier(sorties[ou], s68_sort, 16);
    drapeaux[ou] = (s68_fx ? X_ : 0) | (s68_fl[0] ? N_ : 0) | (s68_fl[1] ? Z_ : 0) | (s68_fl[2] ? V_ : 0) | (s68_fl[3] ? C_ : 0);
    copier(vus[ou], don, NDON / 4); copier(vus[ou] + NDON / 4, pil, (SOUS + SUR) / 4);
    /* sous le pointeur de pile final (les interruptions y écrivent), et là où le cas n'a rien écrit : pas de comparaison */
    a7 = s68_sort[15] - (u32)(unsigned long)bloc[b];
    fin = a7 > PILE + SUR ? 0 : (long)a7 - (PILE - SOUS);
    if (fin < SOUS - npile) fin = SOUS - npile;
    v = (u8 *)vus[ou] + NDON;
    { const u8 *m = (const u8 *)modele[b] + NDON; long i; for (i = 0; i < fin && i < SOUS + SUR; i++) v[i] = m[i]; if (trou >= 0) v[trou] = m[trou]; }
}

/* ce qui est une adresse du bloc devient « base + » : le même nombre sur toutes les machines */
static void registre(int i, u32 a, u32 b) {
    car(' '); car(i < 8 ? 'd' : 'a'); car((char)('0' + (i & 7))); car('=');
    if (a == b) hexa(a, 8);
    else if (b - a == S68_BLOC) { car('+'); hexa(a - (u32)(unsigned long)bloc[0], 8); }
    else { car('?'); hexa(a, 8); car('/'); hexa(b, 8); }                    /* dépend de l'adresse d'une autre façon */
}
static void memoire(void) {
    static u8 net[NZONE];
    const u8 *a = (const u8 *)vus[0], *b = (const u8 *)vus[1], *ma = (const u8 *)modele[0], *mb = (const u8 *)modele[1];
    int i, r;
    for (i = 0; i < NZONE; i++) net[i] = a[i];
    for (i = 1; i < NZONE - 2; i++)
        if (a[i] != b[i] && l32(b + i - 1) - l32(a + i - 1) == S68_BLOC) e32(net + i - 1, l32(a + i - 1) - (u32)(unsigned long)bloc[0]);
    for (r = 0; r < NZONE / 16; r++) {
        for (i = 16 * r; i < 16 * r + 16; i++) if (a[i] != ma[i] || b[i] != mb[i]) break;
        if (i == 16 * r + 16) continue;
        car(' '); car(r < NDON / 16 ? 'm' : 's'); entier((u32)(r < NDON / 16 ? r : r - NDON / 16)); car('=');
        for (i = 16 * r; i < 16 * r + 16; i++) hexa(net[i], 2);
    }
}

/* exceptions : nos vecteurs, le temps d'un passage */
static void vecteurs(int nous) {
#ifdef S68_SANS_VECTEURS                                                 /* sous Linux : pas d'accès */
    (void)nous;
#else
    static u32 avant[4];
    volatile u32 *v = (volatile u32 *)0x10;                              /* instruction illégale, division par zéro, CHK, TRAPcc */
    int i;
    __asm__ volatile ("" : "+a"(v));                                     /* (le compilateur ne doit pas raisonner sur l'adresse 16) */
    for (i = 0; i < 4; i++) { if (nous) { avant[i] = v[i]; v[i] = (u32)(unsigned long)&s68_piege; } else v[i] = avant[i]; }
#endif
}

long s68_groupe(int g) {
    const u8 *p = cas + groupe[g].debut;
    long id = 0, i, k, instables = 0;
    int j, c, risque = groupe[g].risque & 2;
    u32 t0 = s68_us();
    for (j = 0; j < g; j++) id += (long)groupe[j].nombre;
    avecFpu = (groupe[g].risque & 4) != 0;
    if (avecFpu && !s68_fpu) { mot("# groupe "); mot(groupe[g].nom); mot(" : pas de coprocesseur utilisable, saute\n"); vider(); return 0; }
    mot("## "); mot(groupe[g].nom); car('\n');
    for (i = 0; i < (long)groupe[g].nombre; ) {
        const u8 *lot = p, *q;
        long n = NCASES - (id + i) % NCASES;                              /* jusqu'à la dernière case du bloc */
        if (n > (long)groupe[g].nombre - i) n = (long)groupe[g].nombre - i;
        if (s68_arret()) { vider(); return -1; }
        codeEcrit = 0;
        for (k = 0, q = p; k < n; k++) { c = (int)((id + i + k) % NCASES); preparer(q, 0, c); q = preparer(q, 1, c); }
        p = q;
        s68_code_neuf(bloc[0], (long)NCASES * CASE); s68_code_neuf(bloc[1], (long)NCASES * CASE);
        codeEcrit = 1;
        for (k = 0; k < n; k++, i++) {
            int r, mauvais = 0, vu;
            u32 cadre[3];
            c = (int)((id + i) % NCASES);
            preparer(lot, 0, c); lot = preparer(lot, 1, c);                 /* cette fois, seulement l'état de départ */
            vecteurs(1);                                                   /* toujours : une instruction absente se note, et ne plante rien */
            passage(0, c, 0); vu = s68_vu; copier(cadre, s68_cadre, 3); passage(1, c, 1);
            for (r = 1; !risque && r <= S68_CHAUD && !mauvais; r++) {
                passage(0, c, 2);
                if ((drapeaux[2] ^ drapeaux[0]) & ~vague) mauvais = r;
                for (j = 0; j < 16; j++) if (sorties[2][j] != sorties[0][j]) mauvais = r;
                for (j = 0; j < NZONE / 4; j++) if (vus[2][j] != vus[0][j]) mauvais = r;
                if (avecFpu) for (j = 0; j < 25; j++) if (sortiesF[2][j] != sortiesF[0][j]) mauvais = r;
            }
            vecteurs(0);
            entier((u32)(id + i)); car(' '); hexa(l16(bloc[0] + c * CASE + 8), 4);
            mot(" cr="); hexa((u32)(drapeaux[0] & ~vague), 2);
            if (vague) { mot(" vs="); hexa((u32)(drapeaux[0] & vague) << 4, 3); }
            if (avecFpu) { mot(" fs="); hexa(sortiesF[0][24], 8); }
            for (j = 0; j < 16; j++) if (sorties[0][j] != entree[0][j] || sorties[1][j] != entree[1][j]) registre(j, sorties[0][j], sorties[1][j]);
            if (avecFpu) for (j = 0; j < 8; j++) {                         /* signe et exposant, puis la mantisse */
                const u32 *x = sortiesF[0] + 3 * j, *y = entreeF + 3 * j;
                if (x[0] >> 16 != y[0] >> 16 || x[1] != y[1] || x[2] != y[2]) { mot(" f"); car((char)('0' + j)); car('='); hexa(x[0] >> 16, 4); hexa(x[1], 8); hexa(x[2], 8); }
            }
            memoire();
            if (risque || vu) {                                            /* le cadre : vecteur et format, PC, adresse de l'instruction */
                mot(" ex=");
                if (!vu) mot("non");
                else {
                    u32 deb = (u32)(unsigned long)(bloc[0] + c * CASE + 8);
                    hexa(cadre[1] & 0xffff, 4); mot(" pc="); entier((cadre[0] << 16 | cadre[1] >> 16) - deb);
                    if ((cadre[1] >> 12 & 15) == 2) { mot(" ia="); entier(cadre[2] - deb); }
                }
            }
            if ((drapeaux[0] ^ drapeaux[1]) & ~vague) { mot(" base="); hexa((u32)(drapeaux[1] & ~vague), 2); }   /* les drapeaux dépendent de l'adresse */
            if (mauvais) { mot(" instable="); entier((u32)mauvais); instables++; }
            car('\n');
            if (mauvais) {
                mot("# "); entier((u32)(id + i)); mot(" au passage "); entier((u32)mauvais + 2); mot(" : cr="); hexa((u32)(drapeaux[2] & ~vague), 2);
                for (j = 0; j < 16; j++) if (sorties[2][j] != sorties[0][j]) registre(j, sorties[2][j], sorties[2][j]);
                for (j = 0; j < NZONE; j++) if (((u8 *)vus[2])[j] != ((u8 *)vus[0])[j]) { mot(" memoire, octet "); entier((u32)j); break; }
                car('\n');
            }
            if (avecFpu) vider();                                          /* sonde 4 : si l'émulateur s'arrête, le cas fautif est le suivant */
        }
    }
    mot("# end us="); entier(s68_us() - t0); car('\n');
    vider();
    return instables;
}
