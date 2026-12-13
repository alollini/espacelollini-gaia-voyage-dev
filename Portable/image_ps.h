/* GaiaVoyage — sonde 0.15 : calculs façon Photoshop sur une image RVB 8 bits (3 octets par pixel), graine fixe.
   Portable (Mac OS 9, Linux, Windows) : chaque fonction rend le CRC-32 de son résultat, le même partout où les
   calculs sont justes (les flottants peuvent différer d'un compilateur à l'autre : on compare un même programme
   sur le vrai G4 et sur l'émulateur). */
#ifndef GV_IMAGE_PS_H
#define GV_IMAGE_PS_H

unsigned long ps_crc(const unsigned char *p, long n, unsigned long crc);
void ps_generer(unsigned char *img, int w, int h, unsigned long graine);   /* image « photo » : dégradés, bruit, formes */
unsigned long ps_flou_entier(const unsigned char *src, unsigned char *dst, unsigned char *tmp, int w, int h);
unsigned long ps_flou_flottant(const unsigned char *src, unsigned char *dst, float *tmp, int w, int h, float sigma);
unsigned long ps_accentuer(const unsigned char *src, const unsigned char *flou, unsigned char *dst, int w, int h,
                           int force_pourcent, int seuil);              /* masque flou (unsharp mask) */
unsigned long ps_bicubique(const unsigned char *src, int w, int h, unsigned char *dst, int w2, int h2);
unsigned long ps_rotation(const unsigned char *src, unsigned char *dst, int w, int h, float degres);
unsigned long ps_courbes(const unsigned char *src, unsigned char *dst, int w, int h);   /* niveaux puis courbe */
unsigned long ps_fusion(const unsigned char *a, const unsigned char *b, unsigned char *dst, int w, int h, int mode);
                                                                      /* 0 produit, 1 incrustation, 2 superposition */
unsigned long ps_cmjn(const unsigned char *src, unsigned char *cmjn, unsigned char *retour, int w, int h);
long ps_lzw_coder(const unsigned char *src, long n, unsigned char *dst, long max);       /* LZW de TIFF ; -1 si trop */
long ps_lzw_decoder(const unsigned char *src, long n, unsigned char *dst, long max);
long ps_packbits_coder(const unsigned char *src, long n, unsigned char *dst);
long ps_packbits_decoder(const unsigned char *src, long n, unsigned char *dst, long max);

#endif
