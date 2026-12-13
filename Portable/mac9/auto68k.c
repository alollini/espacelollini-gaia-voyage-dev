/* GaiaVoyage — sonde 0.15 : code 68k (ressource 'GV68' 132) que la sonde modifie : la constante 0x13572468 est
   remplacée dans le code, le cache est vidé (FlushCodeCacheRange), puis la fonction est rappelée. L'émulateur 68k
   (traduction dynamique) doit voir le nouveau code. */
long auto68k(void) { return 0x13572468; }
