#!/usr/bin/env python3
"""Analiza pe tipurile de fisiere pe care oamenii le comprima cel mai des: documente, tabele, date de aplicatii,
jurnale, pagini web, cod sursa, baze de date, imagini si sunet necomprimate, programe si fisiere deja comprimate.

    python scripts/analiza_fisiere.py          masoara si scrie docs/ANALIZA_FISIERE.md + static/tipuri.js

Fiecare esantion are 256 KiB. Unde se poate, continutul este REAL (documentatia si sursele proiectului,
paginile web, executabilul construit); restul este generat determinist (aceeasi samanta => aceleasi cifre),
cu structura fisierelor reale (CSV, JSON, jurnal Apache, SQLite, BMP, WAV). Fiecare algoritm ruleaza cu
parametrii impliciti, iar fiecare rezultat este verificat SHA-256 (decomprimare + comparare).
Fisierul static/tipuri.js este GENERAT: alimenteaza „Pentru ce fisiere” si exemplele animatiilor.
"""
import datetime
import glob
import io
import json
import math
import os
import platform
import random
import sqlite3
import struct
import sys
import tempfile
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
from bitshrink import engine, registry  # noqa: E402
from bitshrink.engine import Config  # noqa: E402

SIZE = 256 * 1024
OUT_JS = os.path.join(ROOT, "bitshrink", "service", "static", "tipuri.js")
OUT_MD = os.path.join(ROOT, "docs", "ANALIZA_FISIERE.md")
ORASE = ["Chisinau", "Balti", "Cahul", "Orhei", "Ungheni", "Soroca", "Comrat", "Iasi", "Bucuresti"]
NUME = ["Ana", "Ion", "Maria", "Mihai", "Elena", "Andrei", "Cristina", "Victor", "Irina", "Sandu", "Costea", "Alex"]


def fit(data: bytes) -> bytes:
    """Taie la SIZE. Continutul real mai scurt NU se repeta (repetarea ar umfla artificial rezultatele)."""
    return data[:SIZE]


def read_files(patterns) -> bytes:
    out = b""
    for pat in patterns:
        for f in sorted(glob.glob(os.path.join(ROOT, pat))):
            with open(f, "rb") as fh:
                out += fh.read()
    return out


# ------------------------------------------------------------ generatoare
def g_text(r):
    return fit(read_files(["docs/*.md", "README.md", "CLAUDE.md"]))


def g_csv(r):
    lines = ["id,data,ora,oras,nume,suma_lei,stare"]
    t = datetime.datetime(2026, 1, 1)
    i = 0
    while sum(len(x) + 1 for x in lines) < SIZE:
        i += 1
        t += datetime.timedelta(minutes=r.randint(1, 40))
        lines.append(f"{i},{t:%Y-%m-%d},{t:%H:%M},{r.choice(ORASE)},{r.choice(NUME)},{r.randint(5, 4000)}.{r.randint(0, 99):02d},"
                     f"{r.choices(['achitat', 'in asteptare', 'anulat'], [8, 2, 1])[0]}")
    return "\n".join(lines).encode()[:SIZE]


def g_json(r):
    items, n = [], 0
    while n < SIZE:
        it = {"id": len(items) + 1, "nume": r.choice(NUME), "oras": r.choice(ORASE), "activ": r.random() < 0.8,
              "scor": round(r.uniform(0, 100), 2), "etichete": r.sample(["nou", "vip", "client", "angajat", "test"], 2),
              "creat": f"2026-{r.randint(1, 12):02d}-{r.randint(1, 28):02d}T{r.randint(0, 23):02d}:{r.randint(0, 59):02d}:00Z"}
        items.append(it)
        n += len(json.dumps(it, ensure_ascii=False, indent=2)) + 2
    return json.dumps({"rezultate": items}, ensure_ascii=False, indent=2).encode()[:SIZE]


def g_log(r):
    paths = ["/", "/index.html", "/api/v1/produse", "/api/v1/cos", "/static/app.js", "/static/style.css", "/img/logo.png",
             "/autentificare", "/cont/setari", "/favicon.ico"]
    agents = ["Mozilla/5.0 (Windows NT 10.0; Win64; x64) Chrome/131.0", "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_5) Safari/605.1",
              "Mozilla/5.0 (Linux; Android 14) Chrome/131.0 Mobile", "curl/8.5.0"]
    t = datetime.datetime(2026, 11, 3, 8, 0, 0)
    out = []
    while sum(len(x) + 1 for x in out) < SIZE:
        t += datetime.timedelta(seconds=r.randint(0, 4))
        code = r.choices([200, 304, 404, 500], [80, 12, 6, 2])[0]
        out.append(f'10.0.{r.randint(0, 3)}.{r.randint(2, 254)} - - [{t:%d/%b/%Y:%H:%M:%S} +0200] "GET {r.choice(paths)} HTTP/1.1" '
                   f'{code} {r.randint(200, 90000) if code != 304 else 0} "-" "{r.choice(agents)}"')
    return "\n".join(out).encode()[:SIZE]


def g_web(r):
    return fit(read_files(["website/index.html", "website/style.css", "website/site.js", "bitshrink/service/static/index.html",
                           "bitshrink/service/static/style.css", "bitshrink/service/static/app.js"]))


def g_code(r):
    return fit(read_files(["native/lib/*.c", "native/app/*.c", "bitshrink/*.py", "bitshrink/algorithms/*.py"]))


def g_sqlite(r):
    path = os.path.join(tempfile.mkdtemp(), "agenda.db")
    db = sqlite3.connect(path)
    db.execute("CREATE TABLE persoane(id INTEGER PRIMARY KEY, nume TEXT, oras TEXT, telefon TEXT, nascut TEXT, sold REAL)")
    db.execute("CREATE INDEX i_oras ON persoane(oras)")
    for i in range(4000):
        db.execute("INSERT INTO persoane(nume, oras, telefon, nascut, sold) VALUES(?,?,?,?,?)",
                   (r.choice(NUME) + " " + r.choice(NUME) + "escu", r.choice(ORASE), f"+373 6{r.randint(0, 9)} {r.randint(100, 999)} {r.randint(100, 999)}",
                    f"{r.randint(1950, 2008)}-{r.randint(1, 12):02d}-{r.randint(1, 28):02d}", round(r.uniform(-500, 20000), 2)))
    db.commit()
    db.close()
    with open(path, "rb") as fh:
        data = fh.read()
    os.remove(path)
    return fit(data)


def g_bmp(r):
    """Captura de ecran: fundal uniform, bare de meniu, butoane, randuri de „text” si o fotografie mica."""
    w, h = 320, 272
    px = [[(246, 245, 241)] * w for _ in range(h)]
    for y in range(0, 28):
        px[y] = [(31, 111, 92)] * w
    for row in range(40, h - 20, 18):
        x = 16
        while x < w - 120:
            word = r.randint(3, 9) * 4
            for yy in range(row, row + 9):
                for xx in range(x, min(x + word, w - 16)):
                    if r.random() < 0.55:
                        px[yy][xx] = (28, 27, 25)
            x += word + 6
    for y in range(60, 160):                       # „fotografie”: degrade cu zgomot
        for x in range(w - 104, w - 12):
            n = r.randint(-6, 6)
            px[y][x] = (max(0, min(255, 90 + y + n)), max(0, min(255, 140 + (x - w) // 2 + n)), max(0, min(255, 200 - y // 2 + n)))
    rowlen = (w * 3 + 3) & ~3
    body = b"".join(bytes(c for p in reversed(px[y]) for c in reversed(p))[::-1] + b"\0" * (rowlen - w * 3) for y in reversed(range(h)))
    hdr = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, len(body), 2835, 2835, 0, 0)
    return fit(hdr + body)


def g_wav(r):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wv:
        wv.setnchannels(1)
        wv.setsampwidth(2)
        wv.setframerate(22050)
        frames = bytearray()
        for i in range(SIZE // 2):
            t = i / 22050
            env = 0.5 + 0.5 * math.sin(2 * math.pi * 0.7 * t)
            v = env * (0.45 * math.sin(2 * math.pi * 220 * t) + 0.2 * math.sin(2 * math.pi * 330 * t)) + r.uniform(-0.01, 0.01)
            frames += struct.pack("<h", int(max(-1, min(1, v)) * 32000))
        wv.writeframes(bytes(frames))
    return buf.getvalue()[:SIZE]


def g_exe(r):
    for cand in ("build/c/BitShrink", "dist/BitShrink.app/Contents/MacOS/BitShrink", "bitshrink/_native/*"):
        found = sorted(glob.glob(os.path.join(ROOT, cand)))
        if found:
            with open(found[0], "rb") as fh:
                data = fh.read()
            mid = max(0, len(data) // 3)
            return fit(data[mid:mid + SIZE])
    return None


def g_packed(r):
    return bytes(r.getrandbits(8) for _ in range(SIZE))


# cheie, titlu, ce reprezinta, generator, exemplul pentru animatie (≤ 40 octeti; None = ales din esantion)
TYPES = [
    ("text", "Documente text", "scrisori, referate, notițe, documentație (.txt, .md, conținutul unui .docx)", g_text,
     "fisierul comprimat si fisierul original"),
    ("csv", "Tabele (CSV / export Excel)", "rapoarte, extrase bancare, liste de persoane", g_csv,
     "1,Chisinau,achitat\n2,Chisinau,achitat"),
    ("json", "Date de aplicație (JSON)", "răspunsuri de API, setări, exporturi din aplicații", g_json,
     '{"activ": true},\n{"activ": true}'),
    ("log", "Jurnale (log-uri de server)", "loguri web, de aplicație și de sistem, arhivate zilnic", g_log,
     "GET /index 200\nGET /index 200\nGET /a 404"),
    ("web", "Pagini web (HTML, CSS, JS)", "site-uri salvate, proiecte front-end", g_web,
     "<li><a>Acasa</a></li><li><a>Contact</a></li>"),
    ("code", "Cod sursă", "proiecte de programare (C, Python)", g_code,
     "if (x) return x;\nif (y) return y;"),
    ("db", "Baze de date (SQLite)", "agende, baze de date ale aplicațiilor de pe telefon și PC", g_sqlite, None),
    ("bmp", "Imagini necomprimate (BMP)", "capturi de ecran, scanări", g_bmp, None),
    ("wav", "Sunet necomprimat (WAV)", "înregistrări audio, mesaje vocale brute", g_wav, None),
    ("exe", "Programe (executabile)", "aplicații, biblioteci, instalatoare", g_exe, None),
    ("packed", "Deja comprimate (JPEG, MP4, ZIP, DOCX)", "simulate cu octeți aleatori: fișierele deja comprimate arată exact așa", g_packed, None),
]


def pick_window(data: bytes, key: str) -> bytes:
    """Un exemplu de 40 de octeti, cu structura tipica a tipului (pentru animatii)."""
    if key == "db":
        k = data.find(b"Chisinau")
        if k > 0:
            return data[max(0, k - 20):max(0, k - 20) + 40]
    if key == "bmp":
        for o in range(54, len(data) - 40, 3):
            w = data[o:o + 40]
            if 3 <= len(set(w)) <= 7 and w.count(w[0]) > 10:
                return w
    if key == "wav":
        return data[44 + 2000:44 + 2040]
    return data[4096:4136]


def main():
    registry.discover()
    algos = [k for k, a in registry.ALGORITHMS.items() if type(a).__module__.startswith("bitshrink.")]
    r = random.Random(20261121)
    rows = []
    for key, title, what, gen, snippet in TYPES:
        data = gen(random.Random(r.random()))
        if not data:
            print("sar peste:", title, "(lipseste esantionul)")
            continue
        src = engine.source_from_bytes(data, key + ".bin")
        res = {}
        for a in algos:
            rr = engine.run(src, Config(a, {}, []))
            if rr.error or not rr.verified:
                print("  EROARE", a, rr.error)
                continue
            res[a] = {"pct": round(rr.percent, 2), "s": round(rr.t_compress + rr.t_transform, 3)}
        real = {k: v for k, v in res.items() if k != "store"}
        best = min(real, key=lambda k: real[k]["pct"])
        if "store" in res and res["store"]["pct"] <= real[best]["pct"]:
            best = "store"                         # nimic nu micsoreaza: arhivatorul doar stocheaza
        sample = snippet.encode() if snippet else pick_window(data, key)
        rows.append({"key": key, "title": title, "what": what, "size": len(data), "results": res, "best": best,
                     "sample": list(sample[:40]), "text": all(32 <= b < 127 or b == 10 for b in sample[:40])})
        print(f"{title:42s} {len(data) // 1024:4d} KiB  cel mai bun: {best:9s} {res[best]['pct']:6.2f}%", flush=True)
    data = {"generated": datetime.date.today().isoformat(), "machine": f"{platform.system()} {platform.machine()}",
            "algos": {k: registry.ALGORITHMS[k].name for k in algos}, "types": rows}
    with open(OUT_JS, "w", encoding="utf-8") as fh:
        fh.write("/* GENERAT de scripts/analiza_fisiere.py: nu editati de mana. */\n")
        fh.write("window.BITSHRINK_TIPURI = " + json.dumps(data, ensure_ascii=False, separators=(",", ":")) + ";\n")
    write_md(data, algos)
    print("scris:", os.path.relpath(OUT_JS, ROOT), "si", os.path.relpath(OUT_MD, ROOT))


def write_md(data, algos):
    names = data["algos"]
    L = ["# Analiza: tipurile de fisiere comprimate cel mai des", "",
         f"Masurat pe {data['generated']} ({data['machine']}) cu `python scripts/analiza_fisiere.py`. "
         "Fiecare esantion are 256 KiB; fiecare cifra este marimea arhivei `.bshk` (cu antet si eticheta) ca procent din "
         "original, dupa o decomprimare verificata SHA-256. Mai mic = mai bine.", "",
         "Documentele, textul si codul sursa provin din proiect (continut real); restul este generat determinist cu "
         "structura fisierelor reale. „Deja comprimate” este simulat cu octeti aleatori: asa arata, pentru orice "
         "compresor, continutul unui JPEG, MP4, ZIP sau DOCX.", "",
         "| Tip de fisier | Exemple | Cel mai bun | " + " | ".join(names[a] for a in algos) + " |",
         "| --- | --- | --- | " + " | ".join("---:" for _ in algos) + " |"]
    for t in data["types"]:
        cells = []
        for a in algos:
            v = t["results"].get(a)
            s = "—" if not v else f"{v['pct']:.1f}%"
            cells.append(f"**{s}**" if a == t["best"] else s)
        L.append(f"| {t['title']} | {t['what']} | {names[t['best']]} | " + " | ".join(cells) + " |")
    L += ["", "## Ce reiese", ""]
    for t in data["types"]:
        b = t["results"][t["best"]]["pct"]
        L.append(f"- **{t['title']}**: {names[t['best']]} ajunge la {b:.1f}% din original "
                 f"({'se micsoreaza de ' + format(100 / b, '.1f') + ' ori' if b < 95 else 'practic nu se mai poate micsora'}).")
    L += ["", "Animatiile din tab-ul „Algoritmi” („▶ Vezi cum lucrează”) au cate un exemplu de 40 de octeti din fiecare tip, "
          "iar sectiunea „Pentru ce fișiere” arata aceste masuratori.", ""]
    with open(OUT_MD, "w", encoding="utf-8") as fh:
        fh.write("\n".join(L))


if __name__ == "__main__":
    main()
