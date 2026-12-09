"""Detectarea tipului real al unui fisier, dupa continut (nu doar dupa extensie)."""
from __future__ import annotations

import os
import struct
from dataclasses import asdict, dataclass

import numpy as np

# (decalaj, semnatura, eticheta, categorie, deja comprimat)
_SIGS = [
    (0, b"\x89PNG\r\n\x1a\n", "Imagine PNG", "imagine", True),
    (0, b"\xff\xd8\xff", "Imagine JPEG", "imagine", True),
    (0, b"GIF87a", "Imagine GIF", "imagine", True),
    (0, b"GIF89a", "Imagine GIF", "imagine", True),
    (0, b"BM", "Imagine BMP", "imagine", False),
    (0, b"II*\x00", "Imagine TIFF", "imagine", False),
    (0, b"MM\x00*", "Imagine TIFF", "imagine", False),
    (0, b"P5\n", "Imagine PGM", "imagine", False),
    (0, b"P6\n", "Imagine PPM", "imagine", False),
    (0, b"YUV4MPEG2", "Video brut Y4M", "video", False),
    (0, b"\x1aE\xdf\xa3", "Video Matroska/WebM", "video", True),
    (0, b"OggS", "Audio/video Ogg", "audio", True),
    (0, b"ID3", "Audio MP3", "audio", True),
    (0, b"\xff\xfb", "Audio MP3", "audio", True),
    (0, b"fLaC", "Audio FLAC", "audio", True),
    (0, b"%PDF-", "Document PDF", "document", True),
    (0, b"PK\x03\x04", "Arhiva ZIP", "arhiva", True),
    (0, b"\x1f\x8b", "Arhiva GZIP", "arhiva", True),
    (0, b"BZh", "Arhiva BZIP2", "arhiva", True),
    (0, b"\xfd7zXZ\x00", "Arhiva XZ", "arhiva", True),
    (0, b"7z\xbc\xaf\x27\x1c", "Arhiva 7-Zip", "arhiva", True),
    (0, b"Rar!\x1a\x07", "Arhiva RAR", "arhiva", True),
    (0, b"\x28\xb5\x2f\xfd", "Arhiva Zstandard", "arhiva", True),
    (0, b"BSHK", "Arhiva BitShrink", "arhiva", True),
    (0, b"SQLite format 3\x00", "Baza de date SQLite", "baza de date", False),
    (0, b"\x7fELF", "Executabil Linux (ELF)", "executabil", False),
    (0, b"MZ", "Executabil Windows", "executabil", False),
    (0, b"\xcf\xfa\xed\xfe", "Executabil macOS", "executabil", False),
    (0, b"\xca\xfe\xba\xbe", "Executabil macOS / Java", "executabil", False),
    (0, b"wOF2", "Font WOFF2", "font", True),
    (0, b"wOFF", "Font WOFF", "font", True),
]
_ZIP_EXT = {".docx": "Document Word", ".xlsx": "Foaie Excel", ".pptx": "Prezentare PowerPoint", ".odt": "Document ODT",
            ".ods": "Foaie ODS", ".jar": "Arhiva Java", ".apk": "Aplicatie Android", ".epub": "Carte EPUB"}
_TEXT_EXT = {".py": "Cod Python", ".js": "Cod JavaScript", ".ts": "Cod TypeScript", ".c": "Cod C", ".h": "Cod C",
             ".cpp": "Cod C++", ".java": "Cod Java", ".go": "Cod Go", ".rs": "Cod Rust", ".html": "Pagina HTML",
             ".css": "Foaie CSS", ".md": "Text Markdown", ".log": "Jurnal (log)", ".sql": "Script SQL"}


@dataclass
class Profile:
    name: str
    size: int
    label: str
    category: str               # text, imagine, video, audio, document, arhiva, executabil, binar, ...
    compressed: bool            # formatul este deja comprimat
    entropy: float              # biti/octet pe esantion
    stride: int                 # perioada structurala detectata (0 = niciuna)
    stride_source: str
    media_kind: str             # "image", "video" sau "" (exista mod pixeli)

    def to_dict(self):
        return asdict(self)


def _entropy(b: bytes) -> float:
    if not b:
        return 0.0
    c = np.bincount(np.frombuffer(b, dtype=np.uint8), minlength=256)
    c = c[c > 0] / len(b)
    return round(float(-(c * np.log2(c)).sum()) + 0.0, 3)


def _text_kind(b: bytes, ext: str) -> str | None:
    if not b or b"\x00" in b[:8192]:
        if b[:2] in (b"\xff\xfe", b"\xfe\xff"):
            return "Text UTF-16"
        return None
    try:
        s = b.decode("utf-8")
    except UnicodeDecodeError as e:
        if e.start < len(b) - 4:                          # taiat la capat e normal
            ctrl = sum(1 for x in b if x < 9 or 13 < x < 32)
            return "Text (codare pe 8 biti)" if ctrl < len(b) * 0.01 and sum(x >= 128 for x in b) < len(b) * 0.3 else None
        s = b[:e.start].decode("utf-8", "ignore")
    if sum(1 for ch in s if ord(ch) < 32 and ch not in "\n\r\t\f") > len(s) * 0.01:
        return None
    if ext in _TEXT_EXT:
        return _TEXT_EXT[ext]
    t = s.lstrip()
    if t[:1] in "{[" and ext != ".txt":
        return "Date JSON"
    if t.startswith("<?xml") or t.startswith("<svg"):
        return "Document XML"
    if t[:15].lower().startswith("<!doctype html") or t[:6].lower() == "<html>":
        return "Pagina HTML"
    lines = s.splitlines()[:40]
    if len(lines) >= 3:
        for sep in (",", ";", "\t"):
            c = lines[0].count(sep)
            if c and all(ln.count(sep) == c for ln in lines[:-1]):
                return "Tabel CSV/TSV"
    return "Text"


def _structural(b: bytes, label: str) -> tuple[int, str]:
    """Pasul real citit din antetul formatelor brute."""
    try:
        if label == "Imagine BMP" and len(b) >= 30:
            w, h = struct.unpack("<ii", b[18:26])
            bpp = struct.unpack("<H", b[28:30])[0]
            return ((abs(w) * bpp + 31) // 32) * 4, "antet BMP (rand)"
        if label in ("Imagine PGM", "Imagine PPM"):
            parts = b[:64].split()
            if len(parts) >= 3:
                return int(parts[1]) * (3 if label.endswith("PPM") else 1), "antet PNM (rand)"
        if label == "Audio WAV":
            i = b.find(b"fmt ")
            if i >= 0:
                return struct.unpack("<H", b[i + 20:i + 22])[0], "antet WAV (cadru audio)"
        if label == "Video brut Y4M":
            parts = b[:128].split(b"\n")[0].split()
            w = next(int(p[1:]) for p in parts if p[:1] == b"W")
            h = next(int(p[1:]) for p in parts if p[:1] == b"H")
            return w, "antet Y4M (rand luma)"
        if label == "Baza de date SQLite":
            ps = struct.unpack(">H", b[16:18])[0]
            return (65536 if ps == 1 else ps), "antet SQLite (pagina)"
    except (ValueError, StopIteration, struct.error):
        pass
    return 0, ""


def _periodicity(b: bytes) -> int:
    """Autocorelatie pe egalitate de octeti: gaseste inregistrari de lungime fixa."""
    if len(b) < 4096:
        return 0
    a = np.frombuffer(b[:1 << 17], dtype=np.uint8)
    base = float((a[1:] == a[:-1]).mean())
    best, bs = 0.0, 0
    for s in range(2, 2049):
        r = float((a[s:] == a[:-s]).mean())
        if r > best + 1e-9:
            best, bs = r, s
    return bs if best > 0.35 and best > 1.5 * max(base, 0.02) else 0


def inspect_bytes(head: bytes, sample: bytes, name: str, size: int) -> Profile:
    ext = os.path.splitext(name)[1].lower()
    label, cat, comp = None, "binar", False
    for off, sig, lb, c, z in _SIGS:
        if head[off:off + len(sig)] == sig:
            label, cat, comp = lb, c, z
            break
    if head[:4] == b"RIFF" and len(head) >= 12:
        tag = head[8:12]
        if tag == b"WAVE":
            label, cat, comp = "Audio WAV", "audio", False
        elif tag == b"AVI ":
            label, cat, comp = "Video AVI", "video", True
        elif tag == b"WEBP":
            label, cat, comp = "Imagine WebP", "imagine", True
    if head[4:8] == b"ftyp":
        brand = head[8:12]
        if brand in (b"heic", b"heix", b"mif1", b"msf1"):
            label, cat, comp = "Imagine HEIC", "imagine", True
        elif brand in (b"avif", b"avis"):
            label, cat, comp = "Imagine AVIF", "imagine", True
        elif brand[:3] == b"M4A":
            label, cat, comp = "Audio M4A", "audio", True
        else:
            label, cat, comp = "Video MP4/MOV", "video", True
    if label == "Arhiva ZIP" and ext in _ZIP_EXT:
        label, cat = _ZIP_EXT[ext], "document"
    if label is None:
        t = _text_kind(head, ext)
        if t:
            label, cat = t, "text"
        else:
            label = "Date binare"
    entropy = _entropy(sample)
    if label in ("Date binare",) and entropy > 7.9:
        comp = True
        label = "Date binare de entropie mare (criptate sau comprimate)"
    stride, why = _structural(head, label)
    if not stride and not comp and cat != "text":
        stride = _periodicity(sample)
        why = "autocorelatie" if stride else ""
    if stride > 1 << 24 or stride < 0:
        stride, why = 0, ""
    mk = ""
    if cat == "imagine" and "HEIC" not in label and "AVIF" not in label:
        mk = "image"
    elif cat == "video":
        mk = "video"
    return Profile(os.path.basename(name), size, label, cat, comp, entropy, stride, why, mk)


def inspect_file(path: str, name: str | None = None) -> Profile:
    size = os.path.getsize(path)
    with open(path, "rb") as fh:
        head = fh.read(1 << 16)
        sample = head
        if size > 3 << 16:
            fh.seek(size // 2)
            sample = head + fh.read(1 << 16)
    return inspect_bytes(head, sample, name or path, size)
