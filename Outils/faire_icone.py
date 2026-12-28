#!/usr/bin/env python3
# GaiaVoyage r40 — l'icône de l'application (demande d'Alex, 28 déc. 2026 : la sonde sur un fond d'étoiles).
#   python3 Outils/faire_icone.py        (depuis la racine du dépôt ; Pillow et numpy)
# Dessin original, fait ici : la sonde Gaia stylisée (son pare-soleil rond, sa tente noire au milieu, ses deux
# ouvertures), devant un champ d'étoiles et la bande de la Voie lactée. Toujours le même dessin (graine fixe).
# Écrit : Marque/icone.png (1024, le modèle), Marque/GaiaVoyage.icns (Mac), PC/windows/GaiaVoyage.ico (Windows),
#         PC/linux/GaiaVoyage.png (256, Linux). Le logo de l'ESA n'y est pas : illisible à cette taille.
import io, math, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

T = 2048                                    # dessiné en double, réduit ensuite : bords lisses
g = np.random.default_rng(2027)

def fond():
    y, x = np.mgrid[0:T, 0:T] / T
    a = np.zeros((T, T, 3), np.float32)
    a[..., 0] = 0.004 + 0.010 * (1 - y); a[..., 1] = 0.008 + 0.018 * (1 - y); a[..., 2] = 0.026 + 0.050 * (1 - y)
    d = (x * 0.62 + y - 0.86) / 0.13                                   # la Voie lactée : une bande en travers
    b = np.exp(-d * d)
    n = Image.fromarray((g.random((48, 48)) * 255).astype(np.uint8)).resize((T, T), Image.BICUBIC)
    n = np.asarray(n, np.float32) / 255
    b = b * (0.55 + 0.9 * n)
    a += b[..., None] * np.float32([0.10, 0.09, 0.15])
    a += (np.exp(-d * d * 6) * (0.4 + n))[..., None] * np.float32([0.10, 0.075, 0.05])      # son cœur, plus chaud
    return a

def etoiles(a):
    c = Image.new('RGB', (T, T)); d = ImageDraw.Draw(c)
    for i in range(1500):
        x, y = g.random(2) * T; m = g.random() ** 5; r = 1.1 + 4.0 * m; t = g.random()
        col = (255, int(215 + 40 * t), int(170 + 85 * t)) if g.random() < 0.3 else (int(190 + 65 * t), int(215 + 40 * t), 255)
        k = 0.30 + 0.70 * m ** 0.5
        d.ellipse((x - r, y - r, x + r, y + r), fill=tuple(int(v * k) for v in col))
    h = Image.new('RGB', (T, T)); e = ImageDraw.Draw(h)                 # quelques étoiles vives, avec une lueur
    for x, y, r, col in ((0.22, 0.24, 13, (190, 215, 255)), (0.80, 0.19, 10, (255, 225, 190)), (0.15, 0.71, 8, (200, 220, 255)),
                         (0.86, 0.78, 11, (205, 220, 255)), (0.63, 0.86, 7, (255, 215, 180))):
        e.ellipse((x * T - r, y * T - r, x * T + r, y * T + r), fill=col)
    lueur = np.asarray(h.filter(ImageFilter.GaussianBlur(26)), np.float32) / 255 * 2.2
    return a + np.asarray(c, np.float32) / 255 + np.asarray(h, np.float32) / 255 + lueur

def sonde():
    s = Image.new('RGBA', (T, T), (0, 0, 0, 0)); d = ImageDraw.Draw(s)
    cx, cy, rx, ry = T * 0.5, T * 0.545, T * 0.335, T * 0.118
    d.ellipse((cx - rx, cy - ry + 20, cx + rx, cy + ry + 20), fill=(96, 78, 52, 255))            # la tranche du pare-soleil
    for k in range(12):                                                                        # le pare-soleil, doré : douze panneaux, éclairés d'en haut à gauche
        e = 0.80 + 0.20 * math.cos(math.radians(k * 30 + 24 - 215))
        d.pieslice((cx - rx, cy - ry, cx + rx, cy + ry), k * 30 + 9, k * 30 + 39, fill=(int(222 * e), int(196 * e), int(150 * e), 255))
    for k in range(12):
        a0 = math.radians(k * 30 + 9)
        d.line((cx, cy, cx + rx * math.cos(a0), cy + ry * math.sin(a0)), fill=(140, 114, 76, 255), width=6)
    d.ellipse((cx - rx, cy - ry, cx + rx, cy + ry), outline=(244, 226, 190, 255), width=9)
    hx, hy, H = rx * 0.37, ry * 0.37, T * 0.150                                                # la tente thermique, noire
    d.ellipse((cx - hx * 0.7, cy - hy * 0.9, cx + hx * 2.0, cy + hy * 1.5), fill=(120, 98, 62, 255))            # l'ombre de la tente sur le pare-soleil
    d.rectangle((cx - hx, cy - H, cx + hx, cy), fill=(22, 24, 32, 255))
    d.ellipse((cx - hx, cy - hy, cx + hx, cy + hy), fill=(22, 24, 32, 255))
    for i in range(24):                                                                        # un reflet bleu sur son flanc
        x0 = cx - hx + (i + 0.5) * 2 * hx / 24; t = 1 - abs((i - 6.5) / 6.5)
        if t > 0: d.rectangle((x0 - hx / 24, cy - H, x0 + hx / 24, cy + hy * math.sqrt(max(1 - ((x0 - cx) / hx) ** 2, 0))), fill=(int(22 + 60 * t), int(24 + 78 * t), int(32 + 110 * t), 255))
    d.ellipse((cx - hx, cy - H - hy, cx + hx, cy - H + hy), fill=(50, 54, 68, 255), outline=(120, 132, 160, 255), width=6)
    for sx in (-0.42, 0.42):                                                                   # les deux ouvertures des télescopes
        d.rounded_rectangle((cx + sx * hx - hx * 0.24, cy - H - hy * 0.42, cx + sx * hx + hx * 0.24, cy - H + hy * 0.42), radius=10, fill=(6, 7, 10, 255))
    return s.rotate(17, resample=Image.BICUBIC, center=(cx, cy))

def image():
    a = etoiles(fond())
    f = Image.fromarray((np.clip(1 - np.exp(-a * 1.35), 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)).convert('RGBA')
    s = sonde()
    o = Image.new('RGBA', (T, T), (0, 0, 0, 0)); ImageDraw.Draw(o).ellipse((T * 0.20, T * 0.50, T * 0.86, T * 0.76), fill=(0, 0, 0, 120))
    f = Image.alpha_composite(f, o.filter(ImageFilter.GaussianBlur(60)))                         # un peu d'ombre sous la sonde : elle se détache
    f = Image.alpha_composite(f, s)
    m = Image.new('L', (T, T), 0)                                                                # carré aux coins ronds, à la façon de macOS
    ImageDraw.Draw(m).rounded_rectangle((T * 100 / 1024, T * 100 / 1024, T * 924 / 1024, T * 924 / 1024), radius=T * 185 / 1024, fill=255)
    f.putalpha(m)
    return f.resize((1024, 1024), Image.LANCZOS)

def png(im, n):
    b = io.BytesIO(); im.resize((n, n), Image.LANCZOS).save(b, 'PNG'); return b.getvalue()

if __name__ == '__main__':
    im = image()
    im.save('Marque/icone.png')
    with open('Marque/GaiaVoyage.icns', 'wb') as f:                                              # conteneur icns : des PNG, du 16 au 1024
        d = b''.join(t + struct.pack('>I', len(p) + 8) + p for t, p in ((t, png(im, n)) for t, n in
                     ((b'icp4', 16), (b'icp5', 32), (b'icp6', 64), (b'ic07', 128), (b'ic08', 256), (b'ic09', 512), (b'ic10', 1024),
                      (b'ic11', 32), (b'ic12', 64), (b'ic13', 256), (b'ic14', 512))))
        f.write(b'icns' + struct.pack('>I', len(d) + 8) + d)
    plein = im.crop((84, 84, 940, 940))                                                          # Windows et Linux : sans la marge de macOS
    plein.save('PC/windows/GaiaVoyage.ico', sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    plein.resize((256, 256), Image.LANCZOS).save('PC/linux/GaiaVoyage.png')
    print('Marque/icone.png, Marque/GaiaVoyage.icns, PC/windows/GaiaVoyage.ico, PC/linux/GaiaVoyage.png')
