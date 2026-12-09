#!/usr/bin/env python3
"""Construieste site-ul de prezentare din website/.

    python scripts/build_site.py            masoara algoritmii si scrie website/data.js
    python scripts/build_site.py --single   in plus, website/bitshrink-site.html (un singur fisier,
                                            pentru gazduire unde nu se pot urca mai multe fisiere)

Cifrele din site sunt MASURATE la rulare, pe acest calculator, cu aceleasi functii ca aplicatia.
"""
import datetime
import json
import os
import platform
import re
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
from bitshrink import lab, registry  # noqa: E402

SITE = os.path.join(ROOT, "website")
STATIC = os.path.join(ROOT, "bitshrink", "service", "static")
SETS = [
    ("Cod sursă și documentație", "Cod sursa + documentatie (text real)"),
    ("Log de server web", "Log de server web (text repetitiv)"),
    ("Tabel CSV de la un senzor", "CSV senzor temperatura (numeric)"),
    ("Captură de ecran (pixeli)", "Imagine: captura de ecran"),
    ("Video cu o minge (cadre)", "Video: minge in miscare (24 cadre)"),
    ("Date aleatoare", "Date aleatoare (incompresibile)"),
]
MARK = "/* ---- laboratorul de comparare ---- */"


def main():
    sets = []
    for title, demo_name in SETS:
        print("masor:", title, flush=True)
        r = lab.run_lab(demo_name=demo_name, sample=256 * 1024, view=700)
        r["title"] = title
        for row in r["rows"]:
            if row["family"] == "Referinta":
                row["segs"] = []
        sets.append(r)
    algos = [{"key": k, "name": a.name, "family": a.family, "description": a.description}
             for k, a in registry.ALGORITHMS.items()]
    data = {"generated": datetime.date.today().isoformat(),
            "machine": f"{platform.system()} {platform.machine()}", "sets": sets, "algorithms": algos}
    with open(os.path.join(SITE, "data.js"), "w", encoding="utf-8") as fh:
        fh.write("window.BITSHRINK_DATA = " + json.dumps(data, ensure_ascii=False, separators=(",", ":")) + ";\n")
    for js in ("labview.js", "explain.js", "tipuri.js"):                 # vizualizarile si animatiile pas cu pas
        shutil.copyfile(os.path.join(STATIC, js), os.path.join(SITE, js))
    with open(os.path.join(STATIC, "style.css"), encoding="utf-8") as fh:
        css = fh.read()
    with open(os.path.join(SITE, "lab.css"), "w", encoding="utf-8") as fh:
        fh.write("/* generat din bitshrink/service/static/style.css de scripts/build_site.py */\n" + css[css.index(MARK):])
    print("scris: website/data.js, labview.js, explain.js, tipuri.js, lab.css")
    if "--single" in sys.argv:
        with open(os.path.join(SITE, "index.html"), encoding="utf-8") as fh:
            page = fh.read()

        def read(name):
            with open(os.path.join(SITE, name), encoding="utf-8") as fh2:
                return fh2.read()
        page = re.sub(r'<link rel="stylesheet" href="([\w.]+\.css)">', lambda m: "<style>\n" + read(m.group(1)) + "</style>", page)
        page = re.sub(r'<script src="([\w.]+\.js)"></script>',
                      lambda m: "<script>\n" + read(m.group(1)).replace("</script", "<\\/script") + "</script>", page)
        out = os.path.join(SITE, "bitshrink-site.html")
        with open(out, "w", encoding="utf-8") as fh:
            fh.write(page)
        print("scris:", os.path.relpath(out, ROOT), f"({os.path.getsize(out) // 1024} KB)")


if __name__ == "__main__":
    main()
