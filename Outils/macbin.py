# GaiaVoyage — lecture d'un MacBinary (II/III, fait par Retro68) et d'une fourche de ressources (Outils/paquet_sonde.py)
import struct, sys
def lire_macbinary(chemin):
    b = open(chemin, 'rb').read()
    h = b[:128]
    n = h[1]; nom = h[2:2 + n].decode('mac_roman')
    typ, cre = h[65:69], h[69:73]
    flags = (h[73] << 8) | h[101]
    dlen, rlen = struct.unpack('>II', h[83:91])
    cdate, mdate = struct.unpack('>II', h[91:99])
    sec = 128 + ((struct.unpack('>H', h[120:122])[0] + 127) // 128) * 128
    d = b[sec:sec + dlen]
    rs = sec + ((dlen + 127) // 128) * 128
    r = b[rs:rs + rlen]
    return dict(nom=nom, type=typ, createur=cre, flags=flags, data=d, rsrc=r, cdate=cdate, mdate=mdate)
def ressources(r):
    do, mo, dl, ml = struct.unpack('>IIII', r[:16])
    m = r[mo:mo + ml]
    tlo, nlo = struct.unpack('>HH', m[24:28])
    nt = struct.unpack('>H', m[tlo:tlo + 2])[0] + 1
    out = []
    for i in range(nt):
        t, nm1, ro = struct.unpack('>4sHH', m[tlo + 2 + 8 * i: tlo + 10 + 8 * i])
        for j in range(nm1 + 1):
            e = m[tlo + ro + 12 * j: tlo + ro + 12 * j + 12]
            rid, no, att_off = struct.unpack('>hhI', e[:8])
            att = att_off >> 24; off = att_off & 0xFFFFFF
            ln = struct.unpack('>I', r[do + off: do + off + 4])[0]
            nom = ''
            if no != -1:
                k = nlo + no; nom = m[k + 1:k + 1 + m[k]].decode('mac_roman')
            out.append((t.decode('mac_roman'), rid, nom, att, r[do + off + 4: do + off + 4 + ln]))
    return out
if __name__ == '__main__':
    f = lire_macbinary(sys.argv[1])
    print(f['nom'], f['type'], f['createur'], hex(f['flags']), 'data', len(f['data']), 'rsrc', len(f['rsrc']))
    for t, i, n, a, d in ressources(f['rsrc']):
        print(' ', repr(t), i, repr(n), hex(a), len(d))
