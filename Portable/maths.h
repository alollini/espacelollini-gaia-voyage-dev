/* GaiaVoyage — noyau portable : fonctions mathématiques à nous (0.13).
   Pourquoi pas <math.h> : le même code doit tourner sous Mac OS 9 (Retro68), sous Windows sans bibliothèque C
   (l'exécutable reste petit et sans dépendance) et sous Linux ; et les mesures du banc d'essai ne doivent pas
   dépendre de la bibliothèque mathématique de chaque système. Précision : environ 1e-5 en relatif, bien assez
   pour une image. */
#ifndef GV_MATHS_H
#define GV_MATHS_H

#define M_PI_F 3.14159265f

float m_sqrt(float x);
float m_exp2(float x);
float m_log2(float x);
float m_exp(float x);
float m_log10(float x);
float m_pow(float x, float y);
float m_sin(float x);
float m_cos(float x);
float m_tan(float x);
float m_atan2(float y, float x);
float m_asin(float x);
float m_abs(float x);
float m_floor(float x);

#endif
