#!/usr/bin/env python3
# GaiaVoyage — le logo du bandeau en image : « logo de l'ESA + GAIA DR4 », rendu une fois pour toutes à partir de
# la police de l'ESA (Marque/ESA.otf, qui reste dans le dépôt mais n'est plus livrée avec les applications :
# demande d'Alex, 20 déc. 2026). Les applications réduisent l'image à la taille de l'écran (bandeau net jusqu'en 5K).
#
# Usage : python3 -I Outils/faire_logo.py            (écrit Marque/logo1.png et Marque/logo2.png)
#   logo1 : logo plein (glyphe « r ») ; logo2 : logo en lignes (glyphe « e ») ; réglage « bandeau » = 1 ou 2.
# Image : niveaux de gris + transparence (gris 0,95 comme avant ; la transparence est la couverture des lettres).
# Mise en page de Bandeau.swift (r25) : logo de 240 points de haut (corps = hauteur / 0,8), 0,016 E d'espace,
# « GAIA DR4 » en corps 0,024 E avec 4 % d'approche, capitales centrées sur la hauteur du logo (E = 240 / 0,034).
# La ligne de base du titre (pour « by EspaceLollini.com », écrit à la suite par l'application) est affichée :
# c'est LOGO_BASE dans Bandeau.swift et PC/texte.c ; LOGO_HAUT (240) y est la hauteur de référence.
import os, sys
from PIL import Image, ImageDraw, ImageFont

ICI = os.path.dirname(os.path.abspath(__file__)); MARQUE = os.path.join(os.path.dirname(ICI), 'Marque')
HAUT = 240.0; E = HAUT / 0.034; CORPS = 0.024 * E; APPROCHE = 0.04 * CORPS; ESPACE = 0.016 * E
police = os.path.join(MARQUE, 'ESA.otf')
fl = ImageFont.truetype(police, round(HAUT / 0.8)); ft = ImageFont.truetype(police, round(CORPS))
cap = ft.getbbox('H'); cap = cap[3] - cap[1]                       # hauteur des capitales du titre
for nom, glyphe in (('logo1.png', 'r'), ('logo2.png', 'e')):
    b = fl.getbbox(glyphe); hl = b[3] - b[1]; ll = b[2] - b[0]
    base = (hl - cap) / 2.0                                         # ligne de base du titre, depuis le bas
    largeur = ll + ESPACE + sum(ft.getlength(c) + APPROCHE for c in 'GAIA DR4')
    im = Image.new('L', (int(largeur + 2), hl), 0); d = ImageDraw.Draw(im)
    d.text((-b[0], -b[1]), glyphe, font=fl, fill=255)
    x = ll + ESPACE
    asc = ft.getbbox('H')[1]                                        # haut des capitales, depuis l'origine de PIL
    for c in 'GAIA DR4':
        d.text((x, hl - base - cap - asc), c, font=ft, fill=255); x += ft.getlength(c) + APPROCHE
    bb = im.getbbox(); im = im.crop((0, 0, bb[2], hl))
    Image.merge('LA', (Image.new('L', im.size, 242), im)).save(os.path.join(MARQUE, nom), optimize=True)
    print(f'{nom} : {im.size[0]} x {im.size[1]} ; LOGO_HAUT {hl} ; LOGO_BASE {base:.1f} ; capitales {cap}')
