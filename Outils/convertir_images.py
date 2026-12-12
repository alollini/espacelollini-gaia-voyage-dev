#!/usr/bin/env python3
# GaiaVoyage 0.8 — images en PNG et JPEG au lieu de WebP : macOS ne lit le WebP qu'à partir de Big Sur (11) ;
# PNG et JPEG se lisent partout (Catalina, Windows, Linux, et même Mac OS 9 avec QuickTime).
#   python3 convertir_images.py voie_lactee.webp voie_lactee.png        (sans perte)
#   python3 convertir_images.py halpha.webp halpha.png                  (sans perte)
#   python3 convertir_images.py nebuleuses.bin nebuleuses_jpeg.bin      (photos en JPEG qualité 92, couleurs 4:4:4)
import io, struct, sys
from PIL import Image

def nebuleuses(entree, sortie):
    d = open(entree, 'rb').read()
    assert d[:4] == b'GVNB' and struct.unpack_from('<I', d, 4)[0] == 3
    n, nb = struct.unpack_from('<II', d, 8)
    blocs = [bytearray(d[16 + 256*i:16 + 256*(i + 1)]) for i in range(n)]
    images, fin = [], 16 + 256*n
    for b in blocs:
        w, h, pos = struct.unpack_from('<III', b, 160)
        taille = struct.unpack_from('<I', b, 232)[0]
        im = Image.open(io.BytesIO(d[pos:pos + taille])).convert('RGB')
        assert im.size == (w, h)
        f = io.BytesIO(); im.save(f, 'JPEG', quality=92, subsampling=0, optimize=True)
        images.append(f.getvalue())
        fin = max(fin, pos + taille)
    bruit = d[fin:fin + nb**3]
    assert len(bruit) == nb**3
    pos = 16 + 256*n
    for b, img in zip(blocs, images):
        struct.pack_into('<I', b, 168, pos); struct.pack_into('<I', b, 232, len(img)); pos += len(img)
    out = d[:16] + b''.join(blocs) + b''.join(images) + bruit
    open(sortie, 'wb').write(out)
    print(sortie, len(d), '->', len(out), 'octets')

def main():
    e, s = sys.argv[1], sys.argv[2]
    if e.endswith('.bin'):
        nebuleuses(e, s)
    else:
        im = Image.open(e).convert('RGB')
        im.save(s, 'PNG', optimize=True)
        print(s, im.size)

if __name__ == '__main__':
    main()
