/* Sonde 68k — le cœur : décode les cas (cas68k.dat, fait par gen_cases.py), les exécute, écrit les lignes du résultat.
   Le même source tourne dans l'application Mac (Retro68), sous qemu-m68k et dans deux autres processeurs (essai/). */
#ifndef COEUR68K_H
#define COEUR68K_H
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define S68_BLOC 0x10000L              /* un bloc : code, données, pile ; il y en a deux, à la suite */
#define S68_MEMOIRE (4 * S68_BLOC)     /* à fournir : de quoi loger deux blocs alignés sur 128 Ko */
#ifndef S68_CHAUD
#define S68_CHAUD 24                   /* passages de plus au même endroit : un traducteur prend le relais de l'interpréteur */
#endif

typedef struct { char nom[13]; u32 debut, nombre, risque; } S68Groupe;

/* fournis par la plateforme */
void s68_sortie(const char *t, long n);                /* des octets du journal */
void s68_code_neuf(void *p, long n);                   /* du code vient d'être écrit là : vider les caches */
int s68_arret(void);                                   /* de temps en temps ; 1 : l'utilisateur veut arrêter */
u32 s68_us(void);                                      /* horloge en microsecondes (elle peut faire le tour) */

/* le cœur */
extern int s68_fpu;                                    /* à mettre à 1 si un coprocesseur 68881 (ou 68040) est là */
long s68_ouvrir(const u8 *dat, long taille, u8 *memoire);   /* nombre de cas, ou négatif : fichier abîmé */
int s68_groupes(const S68Groupe **g);
u32 s68_crc(void);
long s68_groupe(int g);                                /* exécute un groupe ; rend le nombre de cas instables, -1 : arrêté */
#endif
