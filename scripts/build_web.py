#!/usr/bin/env python3
"""Aplicatia BitShrink pe site: libbitshrink compilata in WebAssembly (emscripten) + interfata neschimbata.

    python scripts/build_web.py        -> website/aplicatie/  (index.html, bitshrink-wasm.js/.wasm, worker, shim)

Comprimarea si restaurarea ruleaza in browser, intr-un Web Worker: fisierele nu pleaca de pe calculator.
Unealta de constructie; site-ul publicat nu are nevoie de Python.
"""
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "website", "aplicatie")
BUILD = os.path.join(ROOT, "build", "wasm")
STATIC = os.path.join(ROOT, "bitshrink", "service", "static")
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import embed_static  # noqa: E402

LIB = ["bs_crypto.c", "bs_json.c", "bs_registry.c", "bs_archive.c", "bs_fs.c", "bs_advisor.c", "bs_quick.c", "bs_trace.c"]
APP = ["http.c", "api.c", "demo.c", "lab.c", "integrate.c", "wasm_api.c"]
EXPORTS = ["_bsw_init", "_bsw_request", "_bsw_res_ctype", "_bsw_res_disposition", "_bsw_res_body", "_bsw_res_len", "_malloc", "_free"]
UI = ["style.css", "boot.js", "folder.js", "tipuri.js", "explain.js", "app.js", "labview.js", "lab.js", "bitview.js", "bits.js", "desk.js"]


def main() -> None:
    emcc = shutil.which("emcc")
    if not emcc:
        raise SystemExit("Lipseste emscripten (emcc): brew install emscripten / https://emscripten.org")
    os.makedirs(BUILD, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    embed_static.main(os.path.join(BUILD, "static_data.c"), site=False)
    src = ([os.path.join(ROOT, "native", "bitshrink_core.c")] + [os.path.join(ROOT, "native", "lib", f) for f in LIB] +
           [os.path.join(ROOT, "native", "app", f) for f in APP] + [os.path.join(BUILD, "static_data.c")])
    cmd = [emcc, "-std=c99", "-O3", "-w", "-D_GNU_SOURCE", "-I" + os.path.join(ROOT, "native", "lib"), "-I" + os.path.join(ROOT, "native", "app"),
           "-sMODULARIZE=1", "-sEXPORT_NAME=BitShrinkWasm", "-sENVIRONMENT=worker", "-sALLOW_MEMORY_GROWTH=1",
           "-sMAXIMUM_MEMORY=4GB", "-sINITIAL_MEMORY=64MB", "-sSTACK_SIZE=8MB", "-sFILESYSTEM=1",
           "-sEXPORTED_FUNCTIONS=" + ",".join(EXPORTS), "-sEXPORTED_RUNTIME_METHODS=HEAPU8,UTF8ToString,stringToNewUTF8",
           "-o", os.path.join(OUT, "bitshrink-wasm.js"), *src, "-lm"]
    print("$", " ".join(cmd[:8]), "...", flush=True)
    subprocess.run(cmd, check=True)
    for f in UI:
        shutil.copyfile(os.path.join(STATIC, f), os.path.join(OUT, f))
    for f in ("wasm-shim.js", "bitshrink-worker.js"):
        shutil.copyfile(os.path.join(ROOT, "web", f), os.path.join(OUT, f))
    html = open(os.path.join(STATIC, "index.html"), encoding="utf-8").read()
    rep = [('<script src="boot.js"></script>', '<script src="wasm-shim.js"></script>\n<script src="boot.js"></script>'),
           ('<a class="tab" id="about" href="/despre/" hidden>Despre proiect</a>', '<a class="tab" href="../">Despre proiect</a>'),
           ("<footer>Fișierele se șterg automat după o oră. Recomandările sunt măsurate; pe fișiere mari, estimate pe eșantioane.</footer>",
            "<footer>Totul rulează în acest tab, în WebAssembly: fișierele nu pleacă de pe calculatorul tău. "
            "Pentru fișiere mari, clic dreapta și arhivator: <a href=\"../#instalare\">aplicația pentru Windows, macOS și Linux</a>.</footer>")]
    for a, b in rep:
        if a not in html:
            raise SystemExit(f"index.html s-a schimbat; actualizati build_web.py: {a[:40]}")
        html = html.replace(a, b)
    with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8") as fh:
        fh.write(html)
    size = sum(os.path.getsize(os.path.join(OUT, f)) for f in os.listdir(OUT))
    print(f"Gata: website/aplicatie/ ({len(os.listdir(OUT))} fisiere, {size / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
