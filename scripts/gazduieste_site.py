#!/usr/bin/env python3
"""Fisierul de gazduire a site-ului: pregateste TOT site-ul BitShrink intr-un singur folder, gata de urcat
pe orice gazduire statica (GitHub Pages, Netlify, Cloudflare Pages, Vercel, Apache/cPanel, nginx), sau il serveste local.
Site-ul nu are server: comprimarea ruleaza in browser (WebAssembly), deci orice gazduire gratuita de fisiere merge.

    python scripts/gazduieste_site.py                 construieste site-gata/ si site-gata.zip (ZIP fara comprimare)
    python scripts/gazduieste_site.py --serveste      ...si il serveste la http://127.0.0.1:8080 (alt port: --port 9000)
    python scripts/gazduieste_site.py --retea         ...si il serveste in reteaua locala (Wi-Fi), pentru prezentari:
                                                      colegii il deschid de pe telefon/laptop la adresa afisata
    python scripts/gazduieste_site.py --publica netlify|cloudflare|vercel|surge
                                                      ...si il publica pe internet cu unealta oficiala a gazduirii
                                                      (prin npx, cere Node.js; prima data cere autentificarea)
    python scripts/gazduieste_site.py --rapid         fara masuratori noi (pastreaza website/data.js existent)

Cel mai simplu, fara cont de programator: https://app.netlify.com/drop si trageti folderul site-gata/ in pagina.

Ce contine site-gata/:
    index.html, style.css, site.js, labview.js, data.js, config.js   prezentarea, cu cifre masurate
    aplicatie/                                                        aplicatia BitShrink in WebAssembly (in browser,
                                                                      fisierele nu pleaca de pe calculator)
    _headers                                                          antetele de securitate (Netlify / Cloudflare Pages)
    vercel.json                                                       aceleasi antete pentru Vercel
    .htaccess                                                         aceleasi antete pentru Apache (gazduiri cPanel)
    .nojekyll                                                         GitHub Pages: fisierele se servesc asa cum sunt

Pentru gazduirile care primesc UN singur fisier ramane website/bitshrink-site.html (doar prezentarea),
generat cu `python scripts/build_site.py --single`.
"""
import http.server
import json
import os
import socket
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SITE = os.path.join(ROOT, "website")
OUT = os.path.join(ROOT, "site-gata")
CSP = ("default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; worker-src 'self'; img-src 'self' data:; "
       "style-src 'self' https://fonts.googleapis.com; font-src https://fonts.gstatic.com; connect-src 'self'; "
       "frame-ancestors 'none'; base-uri 'none'; form-action 'none'")
SECURITY = {"X-Content-Type-Options": "nosniff", "X-Frame-Options": "DENY", "Referrer-Policy": "no-referrer",
            "Content-Security-Policy": CSP}
SKIP = {"bitshrink-site.html"}               # varianta „un singur fisier” are cod inline: nu merge cu CSP-ul de mai sus


def run(*args) -> None:
    print("$", " ".join(args), flush=True)
    subprocess.run([sys.executable, *args], check=True, cwd=ROOT)


def build(measure: bool) -> None:
    if measure:
        run(os.path.join("scripts", "build_site.py"), "--single")
    if shutil.which("emcc"):
        run(os.path.join("scripts", "build_web.py"))
    elif not os.path.exists(os.path.join(SITE, "aplicatie", "bitshrink-wasm.wasm")):
        print("ATENTIE: lipseste emscripten (emcc), iar aplicatia din browser nu a fost construita inca; "
              "site-ul va avea doar prezentarea. Instalati emscripten: https://emscripten.org", flush=True)
    shutil.rmtree(OUT, ignore_errors=True)
    shutil.copytree(SITE, OUT, ignore=lambda d, names: [n for n in names if n in SKIP or n.startswith(".")])
    write_host_configs(OUT)
    n = sum(len(f) for _, _, f in os.walk(OUT))
    size = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(OUT) for f in fs)
    print(f"Gata: site-gata/ ({n} fisiere, {size / 1e6:.1f} MB)")


def write_host_configs(out: str) -> None:
    """Aceleasi antete de securitate pentru fiecare tip de gazduire (fiecare il citeste doar pe al lui)."""
    with open(os.path.join(out, "_headers"), "w", encoding="utf-8") as fh:              # Netlify, Cloudflare Pages
        fh.write("/*\n" + "".join(f"  {k}: {v}\n" for k, v in SECURITY.items()))
        fh.write("/aplicatie/*.wasm\n  Content-Type: application/wasm\n")
    vercel = {"headers": [{"source": "/(.*)", "headers": [{"key": k, "value": v} for k, v in SECURITY.items()]}]}
    with open(os.path.join(out, "vercel.json"), "w", encoding="utf-8") as fh:
        json.dump(vercel, fh, indent=2)
    with open(os.path.join(out, ".htaccess"), "w", encoding="utf-8") as fh:            # Apache / cPanel
        fh.write("# Generat de scripts/gazduieste_site.py\nAddType application/wasm .wasm\n"
                 "AddDefaultCharset utf-8\nOptions -Indexes\n<IfModule mod_headers.c>\n")
        fh.write("".join(f'  Header always set {k} "{v}"\n' for k, v in SECURITY.items()))
        fh.write("</IfModule>\n")
    open(os.path.join(out, ".nojekyll"), "w").close()                                  # GitHub Pages


def make_zip() -> str:
    path = OUT + ".zip"
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:                    # fara Deflate (Huffman)
        for r, _, fs in os.walk(OUT):
            for f in sorted(fs):
                full = os.path.join(r, f)
                z.write(full, os.path.relpath(full, OUT))
    print("Arhiva:", os.path.relpath(path, ROOT))
    return path


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm",
                      ".js": "text/javascript", ".css": "text/css", ".html": "text/html; charset=utf-8"}

    def __init__(self, *a, **kw):
        super().__init__(*a, directory=OUT, **kw)

    def end_headers(self):
        for k, v in SECURITY.items():
            self.send_header(k, v)
        super().end_headers()


def lan_ip() -> str:
    """Adresa calculatorului in reteaua locala (nu trimite nimic: UDP fara date)."""
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sk:
            sk.connect(("10.255.255.255", 1))
            return sk.getsockname()[0]
    except OSError:
        return "127.0.0.1"


def serve(port: int, lan: bool = False) -> None:
    host = "0.0.0.0" if lan else "127.0.0.1"
    for p in range(port, port + 20):                                    # portul ocupat: incearca urmatorul
        try:
            srv = http.server.ThreadingHTTPServer((host, p), Handler)
            break
        except OSError:
            continue
    else:
        sys.exit(f"Niciun port liber intre {port} si {port + 19}.")
    url = f"http://{lan_ip() if lan else '127.0.0.1'}:{p}/"
    print(f"Site-ul ruleaza la {url}  (aplicatia: {url}aplicatie/; Ctrl+C pentru oprire)", flush=True)
    if lan:
        print("Deschideti adresa de pe orice dispozitiv din aceeasi retea. Se servesc doar fisierele din site-gata/; "
              "comprimarea ruleaza pe dispozitivul fiecaruia.", flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


PUBLISH = {                                                             # uneltele oficiale, rulate prin npx
    "netlify": ["netlify-cli", "deploy", "--dir", "{dir}", "--prod"],
    "cloudflare": ["wrangler", "pages", "deploy", "{dir}", "--project-name", "bitshrink"],
    "vercel": ["vercel", "deploy", "{dir}", "--prod"],
    "surge": ["surge", "{dir}"],
}


def publish_cmd(where: str) -> list:
    if where not in PUBLISH:
        sys.exit(f"Gazduire necunoscuta: {where}. Alegeti: {', '.join(PUBLISH)}.")
    npx = shutil.which("npx")
    if not npx:
        sys.exit("Lipseste Node.js (npx): https://nodejs.org. Alternativ, fara nimic instalat: "
                 "https://app.netlify.com/drop si trageti folderul site-gata/ in pagina.")
    return [npx, "--yes", *[a.replace("{dir}", OUT) for a in PUBLISH[where]]]


def main() -> None:
    args = sys.argv[1:]
    build("--rapid" not in args)
    make_zip()                                                          # mereu: ~1 MB, pentru urcare manuala
    if "--publica" in args:
        cmd = publish_cmd(args[args.index("--publica") + 1] if args.index("--publica") + 1 < len(args) else "")
        print("$", " ".join(cmd), flush=True)
        subprocess.run(cmd, check=True, cwd=ROOT)
    if "--serveste" in args or "--retea" in args:
        port = int(args[args.index("--port") + 1]) if "--port" in args else 8080
        serve(port, lan="--retea" in args)


if __name__ == "__main__":
    main()
