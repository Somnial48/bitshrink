#!/usr/bin/env python3
"""Genereaza native/app/static_data.c: interfata (bitshrink/service/static) si site-ul (website/), incorporate
in executabilul C, ca aplicatia sa fie un singur fisier. Unealta de constructie; programul nu are nevoie de Python.

    python scripts/embed_static.py [iesire.c] [--fara-site]
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TYPES = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8",
         ".json": "application/json", ".png": "image/png", ".svg": "image/svg+xml", ".ico": "image/x-icon",
         ".txt": "text/plain; charset=utf-8", ".md": "text/plain; charset=utf-8"}
SKIP = {"bitshrink-site.html"}                     # varianta „un singur fisier” a site-ului nu e necesara aici


def assets(site: bool = True):
    out = []
    static = os.path.join(ROOT, "bitshrink", "service", "static")
    for fn in sorted(os.listdir(static)):
        out.append(("/" + fn, os.path.join(static, fn)))
    web = os.path.join(ROOT, "website")
    if site and os.path.isdir(web):
        for root, dirs, files in os.walk(web):
            dirs[:] = sorted(d for d in dirs if d != "aplicatie")    # versiunea WebAssembly nu e necesara in aplicatie
            for fn in sorted(files):
                if fn in SKIP or fn.startswith("."):
                    continue
                full = os.path.join(root, fn)
                out.append(("/despre/" + os.path.relpath(full, web).replace(os.sep, "/"), full))
    return out


LA = (24, 256, 273, 4)                             # LZ-aritmetic: fereastra 2^24, efort mare (o data, la constructie)


def _pack(blob: bytes):
    """Interfata, ca un singur bloc comprimat cu LZ-aritmetic (fara Huffman, parsare prin drum minim).
    Fara nucleul C compilat: blocul ramane necomprimat (algo 0)."""
    sys.path.insert(0, ROOT)
    try:
        from bitshrink import native
        if native.available() and blob:
            out, _, _ = native.compress("la", blob, LA, 0, 3)
            if native.decompress("la", out, len(blob), (LA[0],)) == blob:   # verificat inainte de incorporare
                return 1, out
    except Exception:                                  # noqa: BLE001  fara nucleu: necomprimat
        pass
    return 0, blob


def main(dest: str, site: bool = True) -> None:
    import hashlib
    files = []
    for url, path in assets(site):
        ext = os.path.splitext(path)[1].lower()
        if ext in TYPES:
            files.append((url, TYPES[ext], open(path, "rb").read()))
    blob = b"".join(d for _, _, d in files)
    algo, packed = _pack(blob)
    sha = hashlib.sha256(blob).digest()
    lines = ['/* GENERAT de scripts/embed_static.py: nu editati de mana.',
             ' * Interfata e incorporata ca un singur bloc comprimat cu LZ-aritmetic (algoritmul proiectului, fara',
             ' * Huffman); bs_assets_init il decomprima o data, la pornire (~6 ms), si verifica SHA-256. */',
             '#include "app.h"', "#include <stdlib.h>", "#include <string.h>", "",
             "int64_t bs_la_decompress(const uint8_t *c, int64_t m, uint8_t *out, int64_t out_len, int window_bits);",
             f"#define PACK_ALGO {algo}", f"#define RAW_LEN {len(blob)}", f"#define LA_WIN {LA[0]}",
             f"static const unsigned char PACK[{len(packed) + 1}] = {{"]
    for i in range(0, len(packed), 40):
        lines.append("    " + ",".join(str(b) for b in packed[i:i + 40]) + ",")
    lines.append("    0};")
    lines.append("static const unsigned char SHA[32] = {" + ",".join(str(b) for b in sha) + "};")
    lines.append("bs_asset BS_ASSETS[] = {")
    offs, o = [], 0
    for url, ct, d in files:
        lines.append(f'    {{"{url}", "{ct}", NULL, {len(d)}}},')
        offs.append(o)
        o += len(d)
    lines.append("};")
    lines.append("static const size_t OFF[] = {" + ", ".join(map(str, offs or [0])) + "};")
    lines.append("const int BS_NASSETS = (int)(sizeof(BS_ASSETS) / sizeof(BS_ASSETS[0]));")
    lines.append('''static unsigned char *g_raw;
int bs_assets_init(void) {
    if (g_raw) return 0;
    unsigned char *raw = malloc(RAW_LEN + 1);
    if (!raw) return -1;
#if PACK_ALGO == 1
    if (bs_la_decompress(PACK, (int64_t)(sizeof(PACK) - 1), raw, RAW_LEN, LA_WIN) != RAW_LEN) { free(raw); return -1; }
#else
    memcpy(raw, PACK, RAW_LEN);
#endif
    uint8_t h[32];
    bs_sha256_buf(raw, RAW_LEN, h);
    if (memcmp(h, SHA, 32)) { free(raw); return -1; }
    raw[RAW_LEN] = 0;
    for (int i = 0; i < BS_NASSETS; i++) BS_ASSETS[i].data = raw + OFF[i];
    g_raw = raw;
    return 0;
}''')
    with open(dest, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    print(f"{len(files)} fisiere, {len(blob):,} -> {len(packed):,} octeti ({'LZ-aritmetic' if algo else 'necomprimat'})"
          f" -> {os.path.relpath(dest, ROOT)}")


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    main(args[0] if args else os.path.join(ROOT, "native", "app", "static_data.c"), "--fara-site" not in sys.argv)
