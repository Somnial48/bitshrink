#!/usr/bin/env python3
"""Iconita aplicatiei (macOS .icns, Windows .ico) si fundalul ferestrei .dmg, desenate din cod.

Fara Deflate cu Huffman nici aici: toate imaginile PNG se scriu cu compress_level=0 (blocuri
„stored”, necomprimate), iar containerele .icns si .ico sunt asamblate direct, fara unelte externe.
Ca sa ramana mici fara Huffman: iconitele macOS de 128 px si mai mari sunt JPEG 2000 FARA PIERDERI (transformata
5/3 reversibila + codor aritmetic MQ, nu Huffman; pixel cu pixel identice), iar fundalul .dmg e un TIFF cu paleta,
codat PackBits (RLE) cu segmentare OPTIMA prin programare dinamica, ca algoritmul rle-opt al proiectului (nu greedy).

    python3 scripts/make_icons.py [folder]      implicit: build/icons
"""
import io
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOP, BOTTOM = (46, 150, 122), (16, 78, 64)          # verdele marcii, ca in interfata
MINT = (201, 236, 222)
# fara 1024 px: necomprimata ar avea 4 MB singura; 512 px ajunge pentru Finder si Dock
ICNS_TYPES = [(b"icp4", 16), (b"icp5", 32), (b"icp6", 64), (b"ic07", 128), (b"ic08", 256), (b"ic09", 512),
              (b"ic11", 32), (b"ic12", 64), (b"ic13", 256)]
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]


def _png(img) -> bytes:
    buf = io.BytesIO()
    img.save(buf, "PNG", compress_level=0)
    return buf.getvalue()


def _jp2(img) -> bytes:
    """JPEG 2000 fara pierderi (codare aritmetica MQ, fara Huffman); verificat: decodarea da aceiasi pixeli."""
    from PIL import Image
    buf = io.BytesIO()
    img.save(buf, "JPEG2000", irreversible=False)
    data = buf.getvalue()
    back = Image.open(io.BytesIO(data))
    back.load()
    if back.convert("RGBA").tobytes() != img.convert("RGBA").tobytes():
        raise ValueError("JPEG 2000: imaginea nu s-a refacut identic")
    return data


def packbits_optim(row: bytes) -> bytes:
    """PackBits (TIFF) cu segmentarea de cost minim: cost[i] = min(1 + k + cost[i+k] pentru literali de k <= 128,
    2 + cost[i+k] pentru o repetitie de k <= 128 octeti). Minimele pe ferestre cu cozi monotone: O(n), ca rle-opt."""
    from collections import deque
    n = len(row)
    cost, ch_len, ch_run = [0] * (n + 1), [0] * n, [False] * n
    run = [1] * n
    for i in range(n - 2, -1, -1):
        if row[i] == row[i + 1]:
            run[i] = run[i + 1] + 1
    lit, rq = deque(), deque()
    for i in range(n - 1, -1, -1):
        j = i + 1
        aj = j + cost[j]
        while lit and lit[-1][0] >= aj:
            lit.pop()
        lit.append((aj, j))
        while lit[0][1] > i + 128:
            lit.popleft()
        a, bj = lit[0]
        best, blen, brun = 1 + a - i, bj - i, False
        if i + 1 < n and row[i] != row[i + 1]:
            rq.clear()
        if run[i] >= 2:
            j = i + 2
            while rq and rq[-1][0] >= cost[j]:
                rq.pop()
            rq.append((cost[j], j))
            while rq[0][1] > i + 128:
                rq.popleft()
            rc, rj = rq[0]
            if 2 + rc <= best:
                best, blen, brun = 2 + rc, rj - i, True
        else:
            rq.clear()
        cost[i], ch_len[i], ch_run[i] = best, blen, brun
    out, i = bytearray(), 0
    while i < n:
        k = ch_len[i]
        if ch_run[i]:
            out += bytes([(257 - k) & 0xFF, row[i]])      # -(k-1): repeta urmatorul octet de k ori
        else:
            out.append(k - 1)
            out += row[i:i + k]
        i += k
    return bytes(out)


def tiff_paleta_packbits(img, dpi: int = 144) -> bytes:
    """TIFF minimal: 8 biti pe pixel cu paleta, PackBits pe fiecare rand (cum cere specificatia TIFF)."""
    from PIL import Image
    q = img.convert("RGB").quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    w, h = q.size
    px = q.tobytes()
    strip = b"".join(packbits_optim(px[y * w:(y + 1) * w]) for y in range(h))
    pal = (q.getpalette() or [])[:768]
    pal += [0] * (768 - len(pal))
    cmap = b"".join(struct.pack("<H", pal[i * 3 + c] * 257) for c in range(3) for i in range(256))
    entries = [(256, 3, 1, w), (257, 3, 1, h), (258, 3, 1, 8), (259, 3, 1, 32773), (262, 3, 1, 3),
               (273, 4, 1, None), (277, 3, 1, 1), (278, 3, 1, h), (279, 4, 1, len(strip)),
               (282, 5, 1, None), (283, 5, 1, None), (296, 3, 1, 2), (320, 3, 768, None)]
    ifd_off = 8
    ifd_len = 2 + 12 * len(entries) + 4
    res_off = ifd_off + ifd_len
    cmap_off = res_off + 8
    strip_off = cmap_off + len(cmap)
    out = bytearray(b"II*\x00" + struct.pack("<I", ifd_off) + struct.pack("<H", len(entries)))
    for tag, typ, cnt, val in entries:
        if tag == 273:
            val = strip_off
        elif tag in (282, 283):
            val = res_off
        elif tag == 320:
            val = cmap_off
        if typ == 3 and cnt == 1:
            out += struct.pack("<HHIHH", tag, typ, cnt, val, 0)
        else:
            out += struct.pack("<HHII", tag, typ, cnt, val)
    out += struct.pack("<I", 0) + struct.pack("<II", dpi, 1) + cmap + strip
    return bytes(out)


def draw(size: int = 1024):
    """Un patrat rotunjit verde cu o „palnie” de biti: 8 biti intra, 3 ies."""
    from PIL import Image, ImageDraw
    s = 4 * size                                      # desenat mai mare, apoi micsorat: margini netede
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    pad, r = int(s * 0.09), int(s * 0.2)
    grad = Image.new("RGBA", (s, s))
    gd = ImageDraw.Draw(grad)
    for y in range(s):
        t = y / (s - 1)
        gd.line([(0, y), (s, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(TOP, BOTTOM)) + (255,))
    mask = Image.new("L", (s, s), 0)
    ImageDraw.Draw(mask).rounded_rectangle([pad, pad, s - pad, s - pad], r, fill=255)
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)
    inner = s - 2 * pad
    cell = inner / 11.2
    gap = cell * 0.28
    rows = [(8, (255, 255, 255, 255)), (5, (255, 255, 255, 235)), (3, MINT + (255,))]
    total_h = 3 * cell + 2 * cell * 0.62
    y = pad + (inner - total_h) / 2
    for count, color in rows:
        w = count * cell + (count - 1) * gap
        x = (s - w) / 2
        for _ in range(count):
            d.rounded_rectangle([x, y, x + cell, y + cell], cell * 0.22, fill=color)
            x += cell + gap
        y += cell * 1.62
    return img.resize((size, size), Image.LANCZOS)


def _icns(master, max_px: int = 512) -> bytes:
    from PIL import Image
    chunks = b""
    for kind, px in ICNS_TYPES:
        if px > max_px:
            continue
        img = master.resize((px, px), Image.LANCZOS)
        data = _jp2(img) if px >= 128 else _png(img)       # mici: PNG necomprimat (cativa KB)
        chunks += kind + struct.pack(">I", 8 + len(data)) + data
    return b"icns" + struct.pack(">I", 8 + len(chunks)) + chunks


def _ico(master) -> bytes:
    from PIL import Image
    images = [_png(master.resize((px, px), Image.LANCZOS)) for px in ICO_SIZES]
    head = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries, body = b"", b""
    for px, data in zip(ICO_SIZES, images):
        entries += struct.pack("<BBBBHHII", px % 256, px % 256, 0, 0, 1, 32, len(data), offset + len(body))
        body += data
    return head + entries + body


def _font(px: int):
    from PIL import ImageFont
    for f in ("/System/Library/Fonts/SFNS.ttf", "/System/Library/Fonts/Helvetica.ttc", "/Library/Fonts/Arial.ttf",
              "C:/Windows/Fonts/segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(f, px)
        except OSError:
            continue
    try:
        return ImageFont.load_default(size=px)
    except TypeError:
        return ImageFont.load_default()


def dmg_background(scale: int = 2):
    """640x400 puncte: aplicatia in stanga, Applications in dreapta, o sageata intre ele."""
    from PIL import Image, ImageDraw
    w, h = 640 * scale, 400 * scale
    img = Image.new("RGB", (w, h), (246, 245, 241))
    d = ImageDraw.Draw(img)
    d.rectangle([0, 330 * scale, w, h], fill=(227, 240, 235))
    y = 190 * scale
    d.line([(250 * scale, y), (382 * scale, y)], fill=(31, 111, 92), width=5 * scale)
    d.polygon([(392 * scale, y), (374 * scale, y - 13 * scale), (374 * scale, y + 13 * scale)], fill=(31, 111, 92))
    f1, f2 = _font(19 * scale), _font(13 * scale)
    t1, t2 = "Trage BitShrink în Applications", "Fără greedy, fără Huffman. Fiecare arhivă e verificată (SHA-256)."
    d.text(((w - d.textlength(t1, font=f1)) / 2, 282 * scale), t1, fill=(28, 27, 25), font=f1)
    d.text(((w - d.textlength(t2, font=f2)) / 2, 357 * scale), t2, fill=(108, 106, 100), font=f2)
    return img


def build(out_dir: str) -> dict:
    from PIL import Image
    os.makedirs(out_dir, exist_ok=True)
    master = draw(1024)
    paths = {"png": os.path.join(out_dir, "BitShrink.png"), "icns": os.path.join(out_dir, "BitShrink.icns"),
             "ico": os.path.join(out_dir, "BitShrink.ico"), "dmg_bg": os.path.join(out_dir, "dmg-fundal.tiff"),
             "volum": os.path.join(out_dir, "Volum.icns")}
    with open(paths["png"], "wb") as fh:
        fh.write(_png(master.resize((256, 256), Image.LANCZOS)))   # Linux (.desktop): 256 px ajung
    with open(paths["icns"], "wb") as fh:
        fh.write(_icns(master))
    with open(paths["volum"], "wb") as fh:                   # iconita volumului .dmg: Finder o arata mica
        fh.write(_icns(master, 256))
    with open(paths["ico"], "wb") as fh:
        fh.write(_ico(master))
    with open(paths["dmg_bg"], "wb") as fh:
        fh.write(tiff_paleta_packbits(dmg_background(), 144))
    return paths


# ------------------------------------------------------------ verificari (folosite de teste)
def pngs_in(blob: bytes) -> list[bytes]:
    out, sig = [], b"\x89PNG\r\n\x1a\n"
    i = blob.find(sig)
    while i >= 0:
        j = blob.find(b"IEND", i) + 8
        out.append(blob[i:j])
        i = blob.find(sig, j)
    return out


def only_stored_blocks(png: bytes) -> bool:
    """Adevarat daca fluxul zlib din PNG are doar blocuri „stored” (BTYPE=00): nicio codare Huffman."""
    pos, idat = 8, b""
    while pos < len(png):
        n = struct.unpack(">I", png[pos:pos + 4])[0]
        if png[pos + 4:pos + 8] == b"IDAT":
            idat += png[pos + 8:pos + 8 + n]
        pos += 12 + n
    p = 2                                             # antetul zlib
    while p < len(idat):
        hdr = idat[p]
        if (hdr >> 1) & 3 != 0:
            return False
        length = struct.unpack("<H", idat[p + 1:p + 3])[0]
        p += 5 + length
        if hdr & 1:
            return p + 4 == len(idat)                 # urmeaza doar suma Adler-32
    return False


if __name__ == "__main__":
    out = build(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "icons"))
    for k, v in out.items():
        print(f"{k}: {v}")
