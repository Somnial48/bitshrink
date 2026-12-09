"""bshk (native/mini/bshk.c): programul mic, doar comprimare/decomprimare, cu aceleasi arhive ca aplicatia."""
import os
import shutil
import subprocess
import sys

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

from bitshrink import engine  # noqa: E402
from bitshrink.engine import Config, Source  # noqa: E402

LIB = ["bs_crypto.c", "bs_json.c", "bs_registry.c", "bs_archive.c", "bs_fs.c", "bs_advisor.c", "bs_quick.c"]
TEXT = ("Raport anual: compresie fără pierderi, verificată SHA-256, fără greedy și fără Huffman.\n" * 300).encode()


@pytest.fixture(scope="module")
def bshk(tmp_path_factory):
    if os.name == "nt":
        pytest.skip("pe Windows bshk.exe se verifica la construire (scripts/build_mini.py)")
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        pytest.skip("fara compilator C")
    exe = tmp_path_factory.mktemp("mini") / "bshk"
    src = [os.path.join(ROOT, "native", "bitshrink_core.c")] + [os.path.join(ROOT, "native", "lib", f) for f in LIB] + \
          [os.path.join(ROOT, "native", "mini", "bshk.c")]
    subprocess.run([cc, "-std=c99", "-O2", "-w", "-pthread", "-D_DARWIN_C_SOURCE", "-D_GNU_SOURCE",
                    "-I" + os.path.join(ROOT, "native", "lib"), "-o", str(exe), *src, "-lm"], check=True, capture_output=True)
    return str(exe)


def run(exe, *args, **kw):
    return subprocess.run([exe, *args], capture_output=True, **kw)


def test_fisier_folder_si_restaurare(bshk, tmp_path):
    f = tmp_path / "raport.md"
    f.write_bytes(TEXT)
    d = tmp_path / "Proiect ăș" / "sub"
    d.mkdir(parents=True)
    (d / "a.txt").write_bytes(TEXT[:5000])
    (tmp_path / "Proiect ăș" / "gol.bin").write_bytes(b"")
    r = run(bshk, "-q", "c", str(f), str(tmp_path / "Proiect ăș"), text=True)
    assert r.returncode == 0 and r.stdout.count("verificat") == 2, r.stdout
    assert run(bshk, "t", str(tmp_path / "raport.md.bshk")).returncode == 0                  # optiuni si dupa comanda
    info = run(bshk, "l", str(tmp_path / "Proiect ăș.tar.bshk"), text=True).stdout
    assert "folder" in info and "sca" in info and "versiunea 3" in info
    shutil.move(str(tmp_path / "Proiect ăș"), str(tmp_path / "orig"))
    assert run(bshk, "-q", str(tmp_path / "Proiect ăș.tar.bshk")).returncode == 0          # automat: dezarhiveaza
    assert (tmp_path / "Proiect ăș" / "sub" / "a.txt").read_bytes() == TEXT[:5000]
    assert (tmp_path / "Proiect ăș" / "gol.bin").read_bytes() == b""


def test_comenzi_gresite(bshk, tmp_path):
    f = tmp_path / "x.txt"
    f.write_bytes(b"abc")
    r = run(bshk, "-q", "x", str(f), text=True)
    assert r.returncode == 1 and "nu este o arhiva" in r.stdout and not (tmp_path / "x.txt.bshk").exists()
    assert run(bshk, "--necunoscut").returncode == 2
    assert run(bshk).returncode == 2


def test_parola(bshk, tmp_path):
    f = tmp_path / "secret.txt"
    f.write_bytes(TEXT)
    assert run(bshk, "-q", "c", "-p", "parolă ăîș", str(f)).returncode == 0
    a = tmp_path / "secret.txt.bshk"
    r = run(bshk, "-q", "x", str(a), text=True)
    assert r.returncode == 1 and "parol" in r.stdout
    with pytest.raises(engine.ArchiveError):
        engine.decompress(a.read_bytes(), password="gresita")
    src, _, _ = engine.decompress(a.read_bytes(), password="parolă ăîș")                    # Python citeste arhiva bshk
    assert src.raw == TEXT


def test_stdin_stdout_si_compatibilitate(bshk):
    r = run(bshk, "-q", "c", "-", input=TEXT)
    assert r.returncode == 0 and r.stdout[:4] == b"BSHK"
    src, header, _ = engine.decompress(r.stdout)
    assert src.raw == TEXT and header["algo"]["key"] == "sca" and header["algo"]["params"]["versiune"] == 3
    for cfg in (Config("lz77-opt"), Config("sca", {"versiune": 2}), Config("cm-mix"), Config("store")):   # arhive Python
        arh = engine.compress(Source(TEXT, "file", {}, "t.txt", len(TEXT)), cfg).archive
        back = run(bshk, "-q", "x", "-", input=arh)
        assert back.returncode == 0 and back.stdout == TEXT, cfg.label


def test_impreuna_intr_o_singura_arhiva(bshk, tmp_path):
    (tmp_path / "a.txt").write_bytes(TEXT)
    (tmp_path / "F" / "s").mkdir(parents=True)
    (tmp_path / "F" / "s" / "b.bin").write_bytes(bytes(range(256)) * 40)
    r = run(bshk, "-q", "c", "-j", str(tmp_path / "a.txt"), str(tmp_path / "F"), text=True)
    assert r.returncode == 0 and "Arhivă.tar.bshk" in r.stdout, r.stdout
    (tmp_path / "out").mkdir()
    shutil.move(str(tmp_path / "Arhivă.tar.bshk"), str(tmp_path / "out"))
    assert run(bshk, "-q", "x", str(tmp_path / "out" / "Arhivă.tar.bshk")).returncode == 0
    assert (tmp_path / "out" / "Arhivă" / "a.txt").read_bytes() == TEXT
    assert (tmp_path / "out" / "Arhivă" / "F" / "s" / "b.bin").read_bytes() == bytes(range(256)) * 40
    assert run(bshk, "x", "-j", str(tmp_path / "a.txt")).returncode == 2


def test_nu_iese_mai_mare(bshk, tmp_path):
    f = tmp_path / "video.mp4"
    data = os.urandom(200_000)
    f.write_bytes(data)
    assert run(bshk, "-q", "c", str(f)).returncode == 0
    assert (tmp_path / "video.mp4.bshk").stat().st_size - len(data) < 256


def test_asistentul_la_actiunea_rapida(bshk, tmp_path):
    """Fara masurare: continut deja comprimat -> stocare (instant); randuri de lungime fixa -> SCA cu pas;
    acelasi raspuns ca quick.pack_fast din Python."""
    import random
    sys.path.insert(0, os.path.join(ROOT, "scripts"))
    import analiza_fisiere as af
    from bitshrink import quick
    cazuri = {"film.mp4": (os.urandom(400_000), "store", None),
              "poza.bmp": (af.g_bmp(random.Random(5)), "sca", "stride"),
              "raport.md": (TEXT, "sca", None)}
    for nume, (data, algo, param) in cazuri.items():
        f = tmp_path / nume
        f.write_bytes(data)
        assert run(bshk, "-q", "c", str(f)).returncode == 0
        h, _ = engine.read_header((tmp_path / (nume + ".bshk")).read_bytes())
        assert h["algo"]["key"] == algo and (param is None or param in h["algo"]["params"]), (nume, h["algo"])
        py = quick.pack_fast([str(f)])                                               # Python decide la fel
        assert engine.read_header(open(py.out, "rb").read())[0]["algo"] == h["algo"], nume
