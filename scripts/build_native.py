#!/usr/bin/env python3
"""Compileaza nucleul C in bitshrink/_native/. Fara dependente in afara de un compilator C.

    python scripts/build_native.py              build de productie
    python scripts/build_native.py --sanitize   cu AddressSanitizer + UBSan (pentru fuzzing)
"""
import os
import platform
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "native", "bitshrink_core.c")
OUT_DIR = os.path.join(ROOT, "bitshrink", "_native")


def lib_name() -> str:
    ext = {"Windows": ".dll", "Darwin": ".dylib"}.get(platform.system(), ".so")
    arch = platform.machine().lower().replace("amd64", "x86_64").replace("aarch64", "arm64")
    return f"bitshrink_core-{platform.system().lower()}-{arch}{ext}"


def build(sanitize: bool = False) -> str:
    os.makedirs(OUT_DIR, exist_ok=True)
    out = os.path.join(OUT_DIR, lib_name())
    if platform.system() == "Windows" and shutil.which("cl") and not shutil.which("gcc"):
        cmd = ["cl", "/nologo", "/O2", "/LD", SRC, f"/Fe:{out}", f"/Fo:{OUT_DIR}\\"]
    else:
        cc = os.environ.get("CC") or next((c for c in ("cc", "clang", "gcc") if shutil.which(c)), None)
        if not cc:
            raise SystemExit("Nu am gasit un compilator C (cc, clang, gcc sau cl).")
        cmd = [cc, "-std=c99", "-fPIC", "-shared", SRC, "-o", out, "-lm", "-w"]
        cmd += ["-O1", "-g", "-fsanitize=address,undefined"] if sanitize else ["-O3"]
        cmd.append("-pthread")                          # SCA 2: segmente si blocuri in paralel
        if platform.system() == "Linux":
            cmd.append("-D_GNU_SOURCE")
    subprocess.run(cmd, check=True, cwd=ROOT)
    print("Nucleu nativ:", os.path.relpath(out, ROOT))
    return out


if __name__ == "__main__":
    try:
        build("--sanitize" in sys.argv)
    except subprocess.CalledProcessError as e:
        sys.exit(f"Compilarea a esuat: {e}")
