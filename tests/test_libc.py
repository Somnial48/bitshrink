"""libbitshrink (C) fata de versiunea Python: arhivele circula in ambele sensuri, iar recomandarea,
folderele si urma bit cu bit dau aceleasi rezultate. Biblioteca se compileaza aici, intr-un folder temporar."""
import json
import os
import shutil
import subprocess
import sys

import pytest

ROOT = os.path.join(os.path.dirname(__file__), "..")
sys.path.insert(0, ROOT)

from bitshrink import advisor, bittrace, demo, engine, quick  # noqa: E402
from bitshrink.engine import Config, Source  # noqa: E402

LIB = ["bs_crypto.c", "bs_json.c", "bs_registry.c", "bs_archive.c", "bs_fs.c", "bs_advisor.c", "bs_quick.c", "bs_trace.c"]
CLI = r'''
#include "bitshrink.h"
#include "bs_lib.h"
#include "bs_fs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
    char err[256] = "";
    bs_buf d = {0};
    if (!strcmp(argv[1], "c")) {                        /* c in out config [parola] */
        bs_read_file(argv[2], &d, -1);
        bj *cj = bj_parse(argv[4], strlen(argv[4])); bs_config cfg;
        if (bs_config_from_json(cj, &cfg, err)) { printf("ERR %s\n", err); return 1; }
        bs_run_result r;
        if (bs_archive_compress(d.p ? d.p : (const uint8_t *)"", (int64_t)d.n, "file", NULL, argv[2], &cfg, argc > 5 ? argv[5] : NULL, 0, &r)) { printf("ERR %s\n", r.err); return 1; }
        FILE *f = fopen(argv[3], "wb"); fwrite(r.archive.p, 1, r.archive.n, f); fclose(f);
        char *lab = bs_config_label(&cfg); printf("OK %s\n", lab); return 0;
    }
    if (!strcmp(argv[1], "d")) {                        /* d in out [parola] */
        bs_read_file(argv[2], &d, -1);
        bs_restored o;
        if (bs_archive_decompress(d.p, (int64_t)d.n, argc > 4 ? argv[4] : NULL, BS_MAX_OUTPUT, &o, err)) { printf("ERR %s\n", err); return 1; }
        bs_buf f = {0}; char name[300];
        if (bs_restored_file(&o, &f, name, sizeof(name), err)) { printf("ERR %s\n", err); return 1; }
        FILE *fo = fopen(argv[3], "wb"); fwrite(f.p, 1, f.n, fo); fclose(fo);
        printf("OK %s\n", name); return 0;
    }
    if (!strcmp(argv[1], "analyze")) {
        bj *a = bs_analyze(argv[2], NULL, argv[3], 60, NULL, NULL, err);
        if (!a) { printf("ERR %s\n", err); return 1; }
        puts(bj_dumps(a)); return 0;
    }
    if (!strcmp(argv[1], "feat")) {                     /* asistentul: trasaturi + decizia „doar stocare” */
        bs_profile p; bs_buf pr = {0}; int t[9];
        if (bs_inspect_file(argv[2], bs_basename(argv[2]), &p) || bs_asistent_proba(argv[2], p.size, &pr)) { printf("ERR\n"); return 1; }
        bs_asistent_trasaturi(pr.p, pr.n, p.size, p.stride, t);
        for (int i = 0; i < 9; i++) printf("%d ", t[i]);
        printf("%d\n", bs_asistent_stocheaza(t)); return 0;
    }
    if (!strcmp(argv[1], "trace")) {
        bs_read_file(argv[2], &d, -1);
        bj *t = bs_bittrace(d.p, (int64_t)d.n, "x", atoi(argv[3]), atoi(argv[4]), err);
        if (!t) { printf("ERR %s\n", err); return 1; }
        puts(bj_dumps(t)); return 0;
    }
    bs_outcome o;
    int r = !strcmp(argv[1], "pack") ? bs_pack(argv[2], "echilibrat", NULL, NULL, NULL, &o, err) : bs_unpack(argv[2], NULL, NULL, NULL, &o, err);
    if (r) { printf("ERR %s\n", err); return 1; }
    printf("OK %s\n", o.out);
    return 0;
}
'''


@pytest.fixture(scope="module")
def cli(tmp_path_factory):
    if os.name == "nt":
        pytest.skip("pe Windows aplicatia C se verifica la construire (scripts/build_app.py)")
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        pytest.skip("fara compilator C")
    d = tmp_path_factory.mktemp("libc")
    src = d / "cli.c"
    src.write_text(CLI, encoding="utf-8")
    exe = d / "cli"
    lib = [os.path.join(ROOT, "native", "lib", f) for f in LIB] + [os.path.join(ROOT, "native", "bitshrink_core.c")]
    cmd = [cc, "-std=c99", "-O2", "-w", "-pthread", "-D_DARWIN_C_SOURCE", "-D_GNU_SOURCE", "-I" + os.path.join(ROOT, "native", "lib"),
           "-o", str(exe), str(src), *lib, "-lm"]
    subprocess.run(cmd, check=True, capture_output=True)
    return lambda *a: subprocess.run([str(exe), *map(str, a)], capture_output=True, text=True)


DATA = (open(os.path.join(ROOT, "README.md"), "rb").read() * 4) + os.urandom(3000) + bytes(5000)
CFGS = [Config("store"), Config("rle-opt"), Config("lzw-fp"), Config("lz77-opt"), Config("arith", {"order": 2}), Config("cm-mix"),
        Config("lz-arith"), Config("sca"), Config("sca", {"mod": "rapid"}), Config("sca", {"versiune": 1}),
        Config("arith", {}, [("bwt", {}), ("mtf", {})]), Config("lz-arith", {}, [("delta-stride", {"stride": 4})])]


@pytest.mark.parametrize("cfg", CFGS, ids=lambda c: c.label)
@pytest.mark.parametrize("parola", [None, "parolă ăîșț"])
def test_arhive_in_ambele_sensuri(cli, tmp_path, cfg, parola):
    inp = tmp_path / "in.bin"
    inp.write_bytes(DATA)
    pw = [parola] if parola else []
    a = tmp_path / "py.bshk"
    a.write_bytes(engine.compress(Source(DATA, "file", {}, "in.bin", len(DATA)), cfg, password=parola).archive)
    r = cli("d", a, tmp_path / "out", *pw)
    assert r.stdout.startswith("OK") and (tmp_path / "out").read_bytes() == DATA, r.stdout
    b = tmp_path / "c.bshk"
    r = cli("c", inp, b, json.dumps(cfg.to_dict()), *pw)
    assert r.stdout.strip() == "OK " + cfg.label, r.stdout                     # aceeasi eticheta ca in Python
    src, _, _ = engine.decompress(b.read_bytes(), password=parola)
    assert src.raw == DATA


def test_arhive_refuzate(cli, tmp_path):
    a = tmp_path / "a.bshk"
    arch = engine.compress(Source(DATA, "file", {}, "x", len(DATA)), Config("arith"), password="corect").archive
    a.write_bytes(arch)
    assert "Parola gresita" in cli("d", a, tmp_path / "o", "gresit").stdout
    assert "protejata cu parola" in cli("d", a, tmp_path / "o").stdout
    bad = bytearray(engine.compress(Source(DATA, "file", {}, "x", len(DATA)), Config("arith")).archive)
    bad[len(bad) // 2] ^= 1
    a.write_bytes(bytes(bad))
    assert "corupta" in cli("d", a, tmp_path / "o").stdout
    a.write_bytes(b"BSHK\x03\x00\x00\x00\x00\x05{}" + bytes(40))
    assert cli("d", a, tmp_path / "o").stdout.startswith("ERR")


def test_imagine_pixeli_restaurata_ca_png(cli, tmp_path):
    from PIL import Image
    src = demo.load_demo("Imagine: captura de ecran")
    a = tmp_path / "img.bshk"
    a.write_bytes(engine.compress(src, Config("cm-mix", {}, [("color-sub", {}), ("pred-med", {})])).archive)
    r = cli("d", a, tmp_path / "out.png")
    assert r.stdout.startswith("OK") and r.stdout.strip().endswith("_restaurat.png")
    import numpy as np
    want = np.frombuffer(src.raw, dtype=np.uint8).reshape(src.meta["shape"]).transpose(1, 2, 0)
    got = np.asarray(Image.open(tmp_path / "out.png"))
    assert (got.reshape(want.shape) == want).all()


def test_recomandarea_estimeaza_la_fel(cli, tmp_path):
    f = tmp_path / "server.log"
    f.write_bytes(demo.load_demo("Log de server web (text repetitiv)").raw)
    py = advisor.analyze(str(f), objective="maxim")
    c = json.loads(cli("analyze", f, "maxim").stdout)
    assert {r["label"]: r.get("est_bytes") for r in py["ranking"]} == {r["label"]: r.get("est_bytes") for r in c["ranking"]}
    assert c["profile"]["label"] == py["profile"]["label"] and c["recommended"]["label"] == py["recommended"]["label"]


def test_urma_bit_cu_bit_identica(cli, tmp_path):
    raw = demo.load_demo("Cod sursa + documentatie (text real)").raw[:1024]
    f = tmp_path / "t.bin"
    f.write_bytes(raw)
    for order in (0, 1, 2):
        py = bittrace.build(raw, "x", order=order, limit=1024)
        c = json.loads(cli("trace", f, order, 1024).stdout)
        for k in ("input", "output", "body_bytes", "bits", "n"):
            assert py[k] == c[k], (order, k)
        assert abs(py["total_bits"] - c["total_bits"]) < 2e-3            # rotunjire: Python „la par”, C „in sus”
        assert py["decisions"]["segs"] == c["decisions"]["segs"]


def _tree(p):
    out = {}
    for r, ds, fs in os.walk(p):
        for d in ds:
            out[os.path.relpath(os.path.join(r, d), p) + "/"] = None
        for fn in fs:
            out[os.path.relpath(os.path.join(r, fn), p)] = open(os.path.join(r, fn), "rb").read()
    return out


def test_foldere_in_ambele_sensuri(cli, tmp_path):
    src = tmp_path / "proiect ăîș"
    (src / "sub" / "gol").mkdir(parents=True)
    (src / "documente").mkdir()
    (src / "readme.md").write_bytes(DATA[:20000])
    (src / "sub" / "date.csv").write_bytes(b"1,2,3\n" * 3000)
    (src / "documente" / ("nume foarte lung " + "x" * 120 + " țară.txt")).write_bytes(b"diacritice\n" * 50)
    want = _tree(src)
    r = cli("pack", src)
    assert r.stdout.startswith("OK"), r.stdout
    o = quick.unpack(r.stdout[3:].strip())                                    # C -> Python
    assert _tree(o.out) == want
    o2 = quick.pack(str(src))                                                 # Python -> C
    r = cli("unpack", o2.out)
    assert r.stdout.startswith("OK") and _tree(r.stdout[3:].strip()) == want


def test_asistentul_decide_la_fel_in_python_si_c(cli, tmp_path):
    """„Mini AI”-ul: aceleasi trasaturi (numai intregi), aceeasi lista scurta si aceeasi decizie in C si Python."""
    from bitshrink import asistent, detect
    if not asistent.DATE:
        pytest.skip("setul asistentului nu e generat (scripts/antreneaza_asistent.py)")
    cazuri = {"text.md": (b"Raport: compresie fara pierderi, fara greedy.\n" * 9000),
              "date.bin": os.urandom(300_000), "mic.txt": b"abc", "gol.bin": b"",
              "imagine.bmp": bytes((x * 7 + y) & 0xFF for y in range(300) for x in range(900)),
              "log.log": demo.load_demo("Log de server web (text repetitiv)").raw}
    for nume, data in cazuri.items():
        f = tmp_path / nume
        f.write_bytes(data)
        p = detect.inspect_file(str(f), nume)
        t = asistent.trasaturi(asistent.proba(str(f), len(data)), len(data), p.stride)
        c = cli("feat", f).stdout.split()
        assert [int(x) for x in c[:9]] == t and int(c[9]) == int(asistent.stocheaza(t)), nume
    assert asistent.stocheaza(asistent.trasaturi(os.urandom(70000), 70000, 0))      # aleator: doar stocare
    big = tmp_path / "mare.log"                                                    # peste 256 KiB: lista scurta
    big.write_bytes(demo.load_demo("Log de server web (text repetitiv)").raw * 2)
    py = advisor.analyze(str(big), objective="echilibrat")
    c = json.loads(cli("analyze", big, "echilibrat").stdout)
    assert any("Asistentul" in n for n in py["notes"]) and py["notes"] == c["notes"]
    assert [r["label"] for r in py["ranking"]] == [r["label"] for r in c["ranking"]]
    assert len(py["ranking"]) <= 4 and py["recommended"]["label"] == c["recommended"]["label"]
