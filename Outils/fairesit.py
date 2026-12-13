# GaiaVoyage (0.13) : fabrique le .sit du banc Mac OS 9 (voir Portable/LISEZMOI.txt).
# Écrit une archive StuffIt classique (« SIT! » / « rLau », version 1, celle de StuffIt 1.5) sans compression :
# chaque fichier garde sa fourche de données, sa fourche de ressources, son type, son créateur et ses dates.
# Lisible par StuffIt Expander (Mac OS 7 à 9, Mac OS X) et The Unarchiver.
# CRC-16 « ARC » (polynôme 0xA001 réfléchi, départ 0) : en-têtes et fourches, comme StuffIt.
import struct, time

def _table():
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
        t.append(c)
    return t
_T = _table()

def crc16(b, c=0):
    for x in b:
        c = (c >> 8) ^ _T[(c ^ x) & 0xFF]
    return c

def date_mac(t=None, decalage=3600):
    """secondes depuis le 1er janvier 1904, heure locale (Paris en hiver par défaut)"""
    return int((time.time() if t is None else t) + 2082844800 + decalage)

def entete_fichier(nom, typ, cre, drapeaux, cdate, mdate, rsrc, data):
    n = nom.encode('mac_roman')
    assert len(n) <= 63
    h = bytearray(112)
    h[0] = 0                      # fourche de ressources : sans compression
    h[1] = 0                      # fourche de données : sans compression
    h[2] = len(n)
    h[3:3 + len(n)] = n
    h[66:70] = typ
    h[70:74] = cre
    struct.pack_into('>H', h, 74, drapeaux)
    struct.pack_into('>II', h, 76, cdate, mdate)
    struct.pack_into('>IIII', h, 84, len(rsrc), len(data), len(rsrc), len(data))
    struct.pack_into('>HH', h, 100, crc16(rsrc), crc16(data))
    struct.pack_into('>H', h, 110, crc16(bytes(h[:110])))
    return bytes(h)

def ecrire_sit(chemin, entrees):
    """entrees : liste de dict(nom, type, createur, drapeaux, data, rsrc, cdate, mdate), à la racine"""
    corps = b''
    for e in entrees:
        corps += entete_fichier(e['nom'], e['type'], e['createur'], e.get('drapeaux', 0),
                                e['cdate'], e['mdate'], e['rsrc'], e['data']) + e['rsrc'] + e['data']
    total = 22 + len(corps)
    tete = b'SIT!' + struct.pack('>HI', len(entrees), total) + b'rLau' + bytes([1]) + bytes(7)
    open(chemin, 'wb').write(tete + corps)
    return total
