"""Animatiile „Vezi cum lucreaza” (static/explain.js): fiecare algoritm din registru are o scena,
iar modulul e incarcat de aplicatie, de site si de versiunea WebAssembly."""
import os
import re

from bitshrink import registry

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STATIC = os.path.join(ROOT, "bitshrink", "service", "static")


def _read(*parts):
    with open(os.path.join(ROOT, *parts), encoding="utf-8") as fh:
        return fh.read()


def test_fiecare_algoritm_are_animatie():
    js = _read("bitshrink", "service", "static", "explain.js")
    scene = set(re.findall(r'^  S(?:\.([\w]+)|\["([\w-]+)"\]) = \{', js, re.M))
    keys = {a or b for a, b in scene}
    registry.discover()
    proprii = {k for k, a in registry.ALGORITHMS.items() if type(a).__module__.startswith("bitshrink.")}  # nu plugins/
    assert len(proprii) >= 8
    lipsa = sorted(proprii - keys)
    assert not lipsa, f"algoritmi fara animatie in explain.js: {lipsa}"


def test_explain_incarcat_peste_tot():
    for page in (("bitshrink", "service", "static", "index.html"), ("website", "index.html")):
        html = _read(*page)
        assert '<script src="tipuri.js"></script>\n<script src="explain.js"></script>' in html, page
    for script in ("build_web.py", "build_site.py"):
        assert '"explain.js"' in _read("scripts", script) and '"tipuri.js"' in _read("scripts", script)


def test_explain_respecta_csp():
    """Fara eval, fara innerHTML si fara atribute style= puse ca text (CSP strict)."""
    js = _read("bitshrink", "service", "static", "explain.js")
    for interzis in ("eval(", "new Function", "innerHTML", "setAttribute(\"style\"", "insertAdjacentHTML"):
        assert interzis not in js, interzis


def test_analiza_tipurilor_generata():
    """static/tipuri.js vine din scripts/analiza_fisiere.py: fiecare tip are rezultate masurate si un exemplu valid."""
    import json
    js = _read("bitshrink", "service", "static", "tipuri.js")
    assert js.startswith("/* GENERAT de scripts/analiza_fisiere.py")
    data = json.loads(js[js.index("=") + 1:].strip().rstrip(";"))
    assert len(data["types"]) >= 8
    for t in data["types"]:
        assert t["best"] in t["results"] and 0 < len(t["sample"]) <= 40
        assert all(0 <= b < 256 for b in t["sample"])


def test_fara_texte_despre_greedy_in_interfata():
    for f in ("app.js", "index.html", "bitview.js", "explain.js"):
        assert "De ce nu e greedy" not in _read("bitshrink", "service", "static", f), f
    assert "De ce nu e greedy" not in _read("website", "site.js")


def test_foldere_in_pagina():
    """folder.js scrie tar-ul marcat „BitShrink folder”, ca quick.py si bs_quick.c; arhiva pastreaza „.tar” in nume."""
    from bitshrink import quick
    from bitshrink.service.jobs import archive_name
    js = _read("bitshrink", "service", "static", "folder.js")
    assert f'MARK = "{quick.FOLDER_MARK}"' in js
    assert '<script src="folder.js"></script>' in _read("bitshrink", "service", "static", "index.html")
    assert '"folder.js"' in _read("scripts", "build_web.py")
    assert 'webkitdirectory' in _read("bitshrink", "service", "static", "index.html")
    assert archive_name("Poze.tar") == "Poze.tar.bshk" and archive_name("poza.png") == "poza.bshk"
    assert 'static void archive_stem' in _read("native", "app", "api.c")
