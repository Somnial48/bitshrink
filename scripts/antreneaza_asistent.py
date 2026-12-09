#!/usr/bin/env python3
"""Antreneaza asistentul (bitshrink/asistent.py): masoara toate metodele pe cateva sute de fisiere diferite si
pastreaza doar trasaturile lor si costul relativ al fiecarei metode.

    python scripts/antreneaza_asistent.py            antrenare + evaluare + scrie modelul
    python scripts/antreneaza_asistent.py --eval     doar evaluarea modelului existent (lasa-unul-afara)

Fisierele de antrenare: proiectul (cod, documentatie, interfata), bibliotecile din .venv (Python, binare,
date), fisiere de sistem (executabile, fonturi, imagini, dictionare) si tipurile generate de
scripts/analiza_fisiere.py (CSV, JSON, jurnale, SQLite, BMP, WAV, date deja comprimate). Din fiecare se
masoara cel mult 256 KiB. Nu se salveaza nimic din continut si nicio cale: doar 9 numere si costurile.

Scrie: bitshrink/asistent_date.py si native/lib/bs_asistent_date.h (GENERATE, nu se editeaza de mana).
"""
import glob
import os
import random
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "scripts"))

from bitshrink import asistent, detect, engine, registry  # noqa: E402
from bitshrink.engine import Config, Source  # noqa: E402

registry.discover()
BM = [("bwt", {}), ("mtf", {})]
CANDIDATI = {                                             # cheie scurta -> configuratie (ordinea e fixa)
    "store": Config("store"), "rle-opt": Config("rle-opt"), "arith": Config("arith"), "lzw-fp": Config("lzw-fp"),
    "lz77-opt": Config("lz77-opt"), "bwt-mtf-arith": Config("arith", {}, BM), "lz-arith": Config("lz-arith"),
    "cm-mix": Config("cm-mix"), "sca": Config("sca"),
}
MAX = 256 * 1024
PE_GRUP = 45


def surse(tmp):
    """(grup, cale, marime) pentru fiecare exemplu, in ordine determinista."""
    grupe = {
        "proiect-cod": ["native/**/*.c", "native/**/*.h", "bitshrink/**/*.py", "scripts/*.py", "tests/*.py"],
        "proiect-web": ["bitshrink/service/static/*.js", "bitshrink/service/static/*.css", "bitshrink/service/static/*.html",
                        "website/*.js", "website/*.html"],
        "documente": ["docs/*.md", "*.md", "/usr/share/dict/*", ".venv/lib/python3*/site-packages/**/*.txt",
                      ".venv/lib/python3*/site-packages/**/*.rst", ".venv/lib/python3*/site-packages/**/LICENSE*"],
        "python": [".venv/lib/python3*/site-packages/**/*.py"],
        "binare": [".venv/lib/python3*/site-packages/**/*.so", ".venv/lib/python3*/site-packages/**/*.dylib", "/bin/*",
                   "/usr/bin/*", "/usr/sbin/*"],
        "date": [".venv/lib/python3*/site-packages/**/*.json", ".venv/lib/python3*/site-packages/**/*.csv",
                 ".venv/lib/python3*/site-packages/**/*.xml", ".venv/lib/python3*/site-packages/**/*.npy",
                 ".venv/lib/python3*/site-packages/**/*.dat", ".venv/lib/python3*/site-packages/**/*.pyc"],
        "fonturi-imagini": ["/System/Library/Fonts/*", "/System/Library/Fonts/**/*", ".venv/lib/python3*/site-packages/**/*.png",
                            ".venv/lib/python3*/site-packages/**/*.ico", "/System/Library/CoreServices/*.app/Contents/Resources/*.icns"],
        "comprimate": [".venv/lib/python3*/site-packages/**/*.gz", ".venv/lib/python3*/site-packages/**/*.whl",
                       ".venv/lib/python3*/site-packages/**/*.zip", "/System/Library/Desktop Pictures/**/*.heic",
                       ".venv/lib/python3*/site-packages/**/*.jpg", "dist/*.dmg"],
    }
    for grup, pats in grupe.items():
        files = set()
        for pat in pats:
            base = pat if pat.startswith("/") else os.path.join(ROOT, pat)
            files.update(f for f in glob.glob(base, recursive=True) if os.path.isfile(f) and not os.path.islink(f))
        files = sorted(f for f in files if 4096 <= os.path.getsize(f))
        step = max(1, len(files) // PE_GRUP)
        for f in files[::step][:PE_GRUP]:
            yield grup, f
    import analiza_fisiere as af                          # tipurile generate (cu mai multe seminte)
    for seed in (1, 2, 3):
        for t in af.TYPES:
            data = t[3](random.Random(seed))
            if data:
                f = os.path.join(tmp, f"{t[0]}-{seed}.{t[0]}")
                with open(f, "wb") as fh:
                    fh.write(data)
                yield "generat", f


def masoara(data: bytes) -> list[int]:
    sizes = []
    for cfg in CANDIDATI.values():
        r = engine.run(Source(data, "file", {}, "x", len(data)), cfg, allow_partial=True)
        if r.error or not r.verified:
            raise ValueError(r.error or "verificare")
        sizes.append(r.payload_len)
    best = max(1, min(sizes))
    return [min(3000, s * 1000 // best) for s in sizes]


def ponderi(rows):
    """Fiecare trasatura e adusa la aceeasi scara: pondere ~ 1000 / abaterea medie absoluta."""
    out = []
    for i in range(len(rows[0][0])):
        vals = [r[0][i] for r in rows]
        m = sum(vals) / len(vals)
        mad = sum(abs(v - m) for v in vals) / len(vals)
        out.append(max(1, int(round(1000 / (mad + 1)))))
    return out


def evalueaza(rows, w, n_scurta):
    """Lasa-unul-afara: cat pierde lista scurta fata de cea mai buna metoda (masurata)."""
    asistent.DATE[:] = rows
    asistent.PONDERI[:] = w
    hits, regret, store_ok, store_n = 0, 0.0, 0, 0
    for i in range(len(rows)):
        row = asistent.DATE.pop(i)
        try:
            lista = asistent.lista_scurta(row[0], n_scurta)
            best = min(row[1][asistent.CANDIDATI.index(k)] for k in lista)
            hits += best == 1000
            regret += best / 1000 - 1
            truth_store = row[1][0] == 1000 and min(row[1][1:]) >= 1000
            store_n += truth_store
            store_ok += truth_store == asistent.stocheaza(row[0])
        finally:
            asistent.DATE.insert(i, row)
    n = len(rows)
    return hits / n, regret / n * 100, store_ok, n


def scrie(rows, w):
    names = list(CANDIDATI)
    with open(os.path.join(ROOT, "bitshrink", "asistent_date.py"), "w", encoding="utf-8") as fh:
        fh.write('"""GENERAT de scripts/antreneaza_asistent.py: setul de antrenare al asistentului (doar trasaturi si costuri\n'
                 'relative la mie, fara continut). Nu se editeaza de mana."""\n')
        fh.write(f"CANDIDATI = {names!r}\nPONDERI = {w!r}\nDATE = [\n")
        for t, c in rows:
            fh.write(f"    ({t!r}, {c!r}),\n")
        fh.write("]\n")
    with open(os.path.join(ROOT, "native", "lib", "bs_asistent_date.h"), "w", encoding="utf-8") as fh:
        fh.write("/* GENERAT de scripts/antreneaza_asistent.py (ca bitshrink/asistent_date.py). Nu se editeaza de mana. */\n")
        fh.write(f"#define AS_NC {len(names)}\n#define AS_NF {len(w)}\n#define AS_NR {len(rows)}\n")
        fh.write("static const char *const AS_CANDIDATI[AS_NC] = {" + ", ".join(f'"{x}"' for x in names) + "};\n")
        fh.write("static const int AS_PONDERI[AS_NF] = {" + ", ".join(map(str, w)) + "};\n")
        fh.write("static const int AS_DATE[AS_NR][AS_NF + AS_NC] = {\n")
        for t, c in rows:
            fh.write("    {" + ", ".join(map(str, t + c)) + "},\n")
        fh.write("};\n")


def main():
    if "--eval" in sys.argv:
        for n in (1, 2, 3, 4):
            acc, reg, so, tot = evalueaza(list(asistent.DATE), list(asistent.PONDERI), n)
            print(f"lista de {n}: cea mai buna metoda inclusa in {acc:.0%} din cazuri, pierdere medie {reg:.2f}%")
        return
    import tempfile
    rows, t0 = [], time.time()
    tmp = tempfile.mkdtemp(prefix="asistent-")
    for grup, path in surse(tmp):
        try:
            size = os.path.getsize(path)
            with open(path, "rb") as fh:                  # masurarea: cel mult 256 KiB din fisier
                fh.seek(size // 3 if size > 3 * MAX else 0)
                data = fh.read(MAX)
            stride = detect.inspect_file(path, os.path.basename(path)).stride
            rows.append((asistent.trasaturi(asistent.proba(path, size), size, stride), masoara(data)))
        except (ValueError, OSError, MemoryError):
            continue
        if len(rows) % 25 == 0:
            print(f"  {len(rows)} fisiere masurate ({time.time() - t0:.0f} s)", flush=True)
    w = ponderi(rows)
    asistent.CANDIDATI[:] = list(CANDIDATI)
    for n in (1, 2, 3, 4):
        acc, reg, so, tot = evalueaza(rows, w, n)
        print(f"lista de {n}: cea mai buna metoda inclusa in {acc:.0%} din cazuri, pierdere medie {reg:.2f}%")
    scrie(rows, w)
    print(f"Gata: {len(rows)} fisiere, {time.time() - t0:.0f} s; bitshrink/asistent_date.py si native/lib/bs_asistent_date.h")


if __name__ == "__main__":
    main()
