#!/usr/bin/env python3
"""Construieste „bshk”, programul BitShrink cel mai mic: doar comprimare si decomprimare, din linia de comanda.
Fara fereastra, server sau interfata; aceeasi biblioteca (native/lib), deci aceleasi arhive .bshk ca aplicatia.

    python scripts/build_mini.py              pentru sistemul curent (macOS: binar universal arm64 + x86_64)
    python scripts/build_mini.py --windows    in plus bshk.exe (cu MinGW-w64, si de pe macOS/Linux)

Rezultatul: dist/bshk/  (bshk sau bshk.exe, plus README.txt)
"""
import os
import platform
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "dist", "bshk")
LIB = ["bs_crypto.c", "bs_json.c", "bs_registry.c", "bs_archive.c", "bs_fs.c", "bs_advisor.c", "bs_quick.c"]   # fara bs_trace
FLAGS = ["-std=c99", "-O2", "-DNDEBUG", "-w", "-ffunction-sections", "-fdata-sections",
         "-I" + os.path.join(ROOT, "native", "lib")]


def sources():
    return ([os.path.join(ROOT, "native", "bitshrink_core.c")] + [os.path.join(ROOT, "native", "lib", f) for f in LIB]
            + [os.path.join(ROOT, "native", "mini", "bshk.c")])


def run(*cmd):
    print("$", " ".join(os.path.basename(c) if c.endswith(".c") else c for c in cmd[:6]), "...", flush=True)
    subprocess.run(cmd, check=True)


def build_native() -> str:
    exe = os.path.join(OUT, "bshk")
    sysname = platform.system()
    if sysname == "Darwin":
        run("clang", *FLAGS, "-D_DARWIN_C_SOURCE", "-arch", "arm64", "-arch", "x86_64", "-mmacosx-version-min=11.0",
            "-pthread", "-Wl,-dead_strip", "-o", exe, *sources(), "-lm")
    elif sysname == "Windows":
        exe += ".exe"
        run(os.environ.get("CC", "gcc"), *FLAGS, "-D_WIN32_WINNT=0x0A00", "-Wl,--gc-sections", "-s", "-o", exe, *sources(),
            "-lbcrypt", "-lshell32", "-ladvapi32", "-lm", "-static")
        return exe
    else:
        run(os.environ.get("CC", "cc"), *FLAGS, "-D_GNU_SOURCE", "-pthread", "-Wl,--gc-sections", "-s", "-o", exe, *sources(), "-lm")
        return exe
    subprocess.run(["strip", "-x", exe], check=False)
    return exe


def build_windows() -> str | None:
    cc = shutil.which("x86_64-w64-mingw32-gcc")
    if not cc:
        print("ATENTIE: lipseste x86_64-w64-mingw32-gcc; bshk.exe nu a fost construit.")
        return None
    exe = os.path.join(OUT, "bshk.exe")
    run(cc, *FLAGS, "-D_WIN32_WINNT=0x0A00", "-Wl,--gc-sections", "-s", "-o", exe, *sources(),
        "-lbcrypt", "-lshell32", "-ladvapi32", "-lm", "-static")
    return exe


README = """bshk - BitShrink, varianta cea mai mica: doar comprimare si decomprimare
=========================================================================

Comprimare fara pierderi, verificata SHA-256, fara metode greedy si fara Huffman.
Arhivele .bshk sunt aceleasi ca in aplicatia BitShrink (se deschid in oricare dintre ele).

  bshk c poze/              -> poze.tar.bshk (folderul intreg)
  bshk c raport.pdf         -> raport.pdf.bshk
  bshk c -j a.txt b.pdf poze/  -> Arhivă.tar.bshk (toate intr-o singura arhiva, ca .zip)
  bshk x raport.pdf.bshk    -> raport (2).pdf  (nimic nu se suprascrie)
  bshk t arhiva.bshk        verifica, fara sa scrie nimic
  bshk l arhiva.bshk        ce contine
  bshk -1 ...  rapid    |    bshk -9 ...  cea mai mica arhiva (masoara toti algoritmii)
  bshk c -p PAROLA ...      arhiva protejata cu parola

Windows: trageti fisiere sau foldere peste bshk.exe; arhivele se dezarhiveaza, restul se comprima.
"""


def smoke_test(exe: str) -> None:
    """Verificare dupa construire: comprimare + decomprimare prin stdin/stdout, octet cu octet identic."""
    data = ("BitShrink: verificare dupa construire, fara greedy si fara Huffman.\n" * 200).encode() + bytes(range(256))
    arh = subprocess.run([exe, "-q", "c", "-"], input=data, capture_output=True, timeout=120)
    if arh.returncode != 0 or arh.stdout[:4] != b"BSHK":
        sys.exit(f"EROARE: {os.path.basename(exe)} nu comprima corect: {arh.stderr.decode(errors='replace')}")
    back = subprocess.run([exe, "-q", "x", "-"], input=arh.stdout, capture_output=True, timeout=120)
    if back.returncode != 0 or back.stdout != data:
        sys.exit(f"EROARE: {os.path.basename(exe)} nu restaureaza exact datele.")
    print(f"Verificat: {os.path.basename(exe)} ({len(data)} -> {len(arh.stdout)} octeti, restaurat identic)")


def main():
    os.makedirs(OUT, exist_ok=True)
    built = [build_native()] if platform.system() != "Windows" or "--windows" not in sys.argv else []
    if "--windows" in sys.argv and platform.system() != "Windows":
        built.append(build_windows())
    with open(os.path.join(OUT, "README.txt"), "w", encoding="utf-8") as fh:
        fh.write(README)
    for exe in filter(None, built):
        if exe.endswith(".exe") == (platform.system() == "Windows"):             # doar ce ruleaza pe acest sistem
            smoke_test(exe)
        print(f"Gata: {os.path.relpath(exe, ROOT)} ({os.path.getsize(exe) / 1024:.0f} KB)")


if __name__ == "__main__":
    main()
