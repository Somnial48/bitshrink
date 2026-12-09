"""Antetele tar separate de continut (folderele comprimate de BitShrink trec printr-un tar necomprimat).

Intr-un tar, fiecare fisier are un antet de 512 octeti si e completat cu zerouri pana la multiplu de 512.
Intr-un folder cu fotografii sau video (continut deja comprimat), aceste antete raman intre blocuri
aleatoare si nu pot fi comprimate fara sa modelezi tot fisierul, ceea ce e lent. Transformarea muta
antetele, completarile si inregistrarile PAX la inceput (o zona mica si foarte compresibila) si pune
continutul fisierelor obisnuite, lipit, dupa ele. SCA codeaza apoi zona de antete si stocheaza direct
blocurile aleatoare: arhiva unui folder de fotografii ajunge aproape exact cat fisierele lui.

Reguli (identice in native/lib/bs_registry.c, f_tarsplit / i_tarsplit):
  - se parcurg antetele de la inceput cat timp: mai sunt 512 octeti, antetul nu e zero, are „ustar” la
    offsetul 257, iar marimea (octal, campul 124..135, pana la primul NUL; alte caractere ignorate)
    impreuna cu completarea incape in date;
  - tip '0', NUL sau '7' (fisier obisnuit): antetul si completarea -> zona de antete, continutul -> la sfarsit;
    orice alt tip (folder, PAX, nume lung...): antetul, datele si completarea -> zona de antete;
  - restul (marcajul de sfarsit, ce nu se recunoaste) -> zona de antete, ca „coada”.
Iesirea: zona de antete + continut; info = {"meta": lungimea zonei, "tail": inceputul cozii in zona}.
Pe date care nu sunt tar, iesirea e identica cu intrarea (tail = 0).
"""
from ..registry import Transform, register_transform

_REG = (0x30, 0x00, 0x37)            # '0', NUL, '7'
_MAX = 1 << 40


def _size(h: bytes) -> int:
    v = 0
    for c in h[124:136]:
        if c == 0:
            break
        if 0x30 <= c <= 0x37:
            v = v * 8 + (c - 0x30)
            if v > _MAX:
                return -1
    return v


@register_transform
class TarSplit(Transform):
    key = "tar-split"
    name = "Antete tar separate"
    short = "tar ⇄"
    kinds = {"file"}
    description = ("Muta antetele si completarile unui tar inaintea continutului fisierelor: la folderele cu "
                   "fotografii sau video, arhiva ramane aproape exact cat fisierele.")
    params = {}

    def forward(self, data, meta, params):
        mv, n, pos = memoryview(data), len(data), 0
        head, body = [], []
        while pos + 512 <= n:
            h = bytes(mv[pos:pos + 512])
            if h[257:262] != b"ustar" or not any(h):
                break
            size = _size(h)
            if size < 0:
                break
            pad = (512 - size % 512) % 512
            if pos + 512 + size + pad > n:
                break
            if h[156] in _REG:
                head.append(h)
                body.append(mv[pos + 512:pos + 512 + size])
                head.append(mv[pos + 512 + size:pos + 512 + size + pad])
            else:
                head.append(mv[pos:pos + 512 + size + pad])
            pos += 512 + size + pad
        tail = sum(len(x) for x in head)
        head.append(mv[pos:])
        zone = b"".join(head)
        return zone + b"".join(body), {"meta": len(zone), "tail": tail}

    def inverse(self, data, meta, params, info):
        m, tail = int(info.get("meta", -1)), int(info.get("tail", -1))
        if not (0 <= tail <= m <= len(data)):
            raise ValueError("tar-split: informatii invalide (date corupte)")
        zone, body = memoryview(data)[:m], memoryview(data)[m:]
        out, mp, bp = [], 0, 0
        while mp < tail:
            if mp + 512 > tail:
                raise ValueError("tar-split: antet trunchiat (date corupte)")
            h = bytes(zone[mp:mp + 512])
            size = _size(h)
            if size < 0:
                raise ValueError("tar-split: marime invalida (date corupte)")
            pad = (512 - size % 512) % 512
            if h[156] in _REG:
                if bp + size > len(body) or mp + 512 + pad > tail:
                    raise ValueError("tar-split: continut lipsa (date corupte)")
                out += [h, body[bp:bp + size], zone[mp + 512:mp + 512 + pad]]
                bp += size
                mp += 512 + pad
            else:
                if mp + 512 + size + pad > tail:
                    raise ValueError("tar-split: date lipsa (date corupte)")
                out.append(zone[mp:mp + 512 + size + pad])
                mp += 512 + size + pad
        if bp != len(body):
            raise ValueError("tar-split: continut in plus (date corupte)")
        out.append(zone[tail:])
        return b"".join(out)
