/* GaiaVoyage — sonde 0.15 : code 68k (ressource 'GV68' 130) pour le Mixed Mode imbriqué : chaque niveau 68k appelle
   le niveau PowerPC suivant par son descripteur de routine (le saut tombe sur l'instruction _MixedModeMagic, et
   l'émulateur passe au PowerPC). Convention C (pile, résultat en D0), aucune variable globale. */
typedef long (*Niveau)(long profondeur, void *ppc, void *m68);
long mm68k(long profondeur, void *ppc, void *m68) {
    if (profondeur <= 0) return 1;
    return 3 * ((Niveau)ppc)(profondeur - 1, ppc, m68) + 1;
}
