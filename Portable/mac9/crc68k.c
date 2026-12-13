/* GaiaVoyage — sonde 0.13 : code 68k (m68k-apple-macos-gcc -O2 -m68020), rangé dans la ressource 'GV68' 128 et appelé
   depuis le PowerPC par le Mixed Mode (l'émulateur 68k de Mac OS). CRC-32 par table : la table vient de l'appelant,
   aucune variable globale, donc un code qui marche à n'importe quelle adresse. Convention C (pile, résultat en D0). */
unsigned long crc68k(const unsigned char *p, long n, const unsigned long *table, unsigned long crc) {
    crc = ~crc;
    while (n-- > 0) crc = table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}
