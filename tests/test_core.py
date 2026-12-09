"""Teste pentru nucleul nativ, securitatea arhivelor si recomandare."""
import json
import os
import random
import struct
import sys

import numpy as np
import pytest
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import main as cli  # noqa: E402
from bitshrink import advisor, detect, engine, native, registry  # noqa: E402
from bitshrink.engine import ArchiveError, Config, Source  # noqa: E402

R = random.Random(11)
SAMPLES = [b"", b"a", bytes(9000), bytes(R.randrange(256) for _ in range(2500)), b"ab" * 1500 + b"a" * 400,
           bytes(R.choice(b"abc") for _ in range(4000)), (b"linia de text repetata, " * 300)]


def forge(h: dict, payload: bytes = b"\0" * 5) -> bytes:
    j = json.dumps(h).encode()
    return b"BSHK\x02" + struct.pack(">I", len(j)) + j + payload


BASE = {"kind": "file", "name": "x", "meta": {}, "raw_len": 3, "sha256": "0" * 64, "algo": {"key": "store", "params": {}}, "chain": []}


@pytest.mark.skipif(not native.available(), reason="nucleul nativ nu este compilat")
@pytest.mark.parametrize("key,params", [("rle-opt", {}), ("lzw-fp", {"max_bits": 12}), ("lz77-opt", {}),
                                        ("lz77-opt", {"window_bits": 10, "effort": 2, "nice_len": 16}),
                                        ("arith", {"order": 0}), ("arith", {"order": 2, "prec_bits": 11, "ctx_bits": 10})])
def test_fluxuri_identice_c_python(key, params, monkeypatch):
    a = registry.ALGORITHMS[key]
    p = registry.resolve_params(a.params, params)
    for d in SAMPLES:
        c = a.compress(d, p)
        lib = native._lib
        monkeypatch.setattr(native, "_lib", None)
        assert a.compress(d, p).data == c.data
        assert a.decompress(c.data, len(d), p) == d
        monkeypatch.setattr(native, "_lib", lib)


@pytest.mark.skipif(not native.available(), reason="nucleul nativ nu este compilat")
def test_bwt_c_egal_python():
    from bitshrink.transforms import bwt_mtf
    for d in SAMPLES[1:]:
        assert native.bwt_forward(d) == bwt_mtf.bwt_block(d)


def test_numele_din_arhiva_nu_iese_din_folder(tmp_path):
    sub = tmp_path / "a" / "b"
    sub.mkdir(parents=True)
    s = Source(bytes(3), "image", {"shape": [1, 1, 3], "mode": "L"}, "../../evil.png", 3)
    p = sub / "x.bshk"
    p.write_bytes(engine.run(s, Config("store")).archive)
    cli.main(["decompress", str(p)])
    assert not (tmp_path / "evil_restaurat.png").exists()
    assert (sub / "restaurat_evil_restaurat.png").exists()


@pytest.mark.parametrize("name", ["../../x", "..\\..\\x", "/etc/passwd", "a\x00b", "", "..", "CON:"])
def test_safe_name(name):
    out = engine.safe_name(name)
    assert out and "/" not in out and "\\" not in out and "\x00" not in out and out not in (".", "..")


def test_esantionul_nu_devine_arhiva(tmp_path):
    f = tmp_path / "mare.bin"
    f.write_bytes(os.urandom(5000))
    src = engine.load_source(str(f), limit=1000)
    assert src.partial
    r = engine.run(src, Config("store"))
    assert r.error and "esantion" in r.error
    assert engine.run(src, Config("store"), allow_partial=True).verified


def test_video_nu_pierde_cadre(tmp_path):
    cv2 = pytest.importorskip("cv2")
    v = str(tmp_path / "v.avi")
    wr = cv2.VideoWriter(v, cv2.VideoWriter_fourcc(*"MJPG"), 10, (32, 32))
    for i in range(50):
        wr.write(np.full((32, 32, 3), i * 4, np.uint8))
    wr.release()
    assert engine.load_source(v).meta["shape"][0] == 50
    assert engine.load_source(v, max_frames=30).partial


def test_imagini_nereprezentabile_raman_pe_octeti(tmp_path):
    p16 = tmp_path / "a.png"
    Image.fromarray((np.arange(1024, dtype=np.uint16).reshape(16, 64) * 60).astype(np.uint16)).save(p16)
    gif = tmp_path / "b.gif"
    fr = [Image.fromarray(np.full((8, 8), i * 40, np.uint8)) for i in range(5)]
    fr[0].save(gif, save_all=True, append_images=fr[1:])
    for p in (p16, gif):
        s = engine.load_source(str(p))
        assert s.kind == "file" and s.raw == p.read_bytes() and s.meta.get("nota")
        with pytest.raises(ValueError):
            engine.load_source(str(p), kind="image")


@pytest.mark.parametrize("c", [1, 3, 4])
def test_export_imagine_identic(c, tmp_path):
    a = np.random.default_rng(c).integers(0, 256, (9, 7, c), dtype=np.uint8)
    q = tmp_path / "i.png"
    Image.fromarray(a.squeeze()).save(q)
    src = engine.load_source(str(q))
    r = engine.run(src, Config("rle-opt", {}, [("pred-grad", {})]))
    back, _, _ = engine.decompress(r.archive)
    data, _ = engine.restored_bytes(back, str(tmp_path))
    out = tmp_path / "o.png"
    out.write_bytes(data)
    assert np.array_equal(np.asarray(Image.open(out)).squeeze(), a.squeeze())


def test_parola_detecteaza_modificarea():
    s = Source(b"date secrete " * 200, "file", {}, "t", 2600)
    r = engine.run(s, Config("lz77-opt"), password="corect")
    assert r.verified
    with pytest.raises(ArchiveError):
        engine.decompress(r.archive)
    with pytest.raises(ArchiveError):
        engine.decompress(r.archive, password="gresit")
    for pos in (12, len(r.archive) // 2, len(r.archive) - 1):
        bad = bytearray(r.archive)
        bad[pos] ^= 1
        with pytest.raises(ArchiveError):
            engine.decompress(bytes(bad), password="corect")


def test_antetul_este_acoperit_de_eticheta():
    r = engine.run(Source(b"abc" * 50, "file", {}, "nume.txt", 150), Config("rle-opt"))
    i = r.archive.find(b"nume.txt")
    bad = bytearray(r.archive)
    bad[i] = ord("X")
    with pytest.raises(ArchiveError):
        engine.decompress(bytes(bad))


@pytest.mark.parametrize("key,params", [("arith", {}), ("rle-opt", {}), ("lz77-opt", {}), ("lzw-fp", {}), ("store", {})])
def test_bomba_de_decomprimare(key, params):
    h = {**BASE, "raw_len": 10 ** 9, "algo": {"key": key, "params": params}}
    with pytest.raises(ArchiveError, match="imposibila"):
        engine.decompress(forge(h, b"\0" * 8))


@pytest.mark.parametrize("patch", [{"raw_len": "x"}, {"raw_len": -1}, {"algo": 3}, {"chain": 3}, {"chain": [1]},
                                   {"meta": {"shape": [0, 1, 1]}, "kind": "image"}, {"meta": {"shape": "ab"}, "kind": "image"},
                                   {"kind": "exe"}, {"algo": {"key": "nu-exista", "params": {}}}])
def test_anteturi_ostile(patch):
    with pytest.raises(ArchiveError):
        engine.decompress(forge({**BASE, **patch}, b"abc"))


def test_fuzz_arhive_doar_archive_error():
    rnd = random.Random(21)
    text = b"compresie fara pierderi " * 40
    img = np.random.default_rng(0).integers(0, 9, 192, dtype=np.uint8).tobytes()
    base = [engine.run(Source(text, "file", {}, "t", len(text)), Config(k, {}, ch)).archive for k, ch in
            (("lz77-opt", []), ("lzw-fp", [("bwt", {}), ("mtf", {})]), ("rle-opt", []), ("arith", []))]
    base.append(engine.run(Source(img, "image", {"shape": [3, 8, 8]}, "i", 192), Config("rle-opt", {}, [("pred-up", {})])).archive)
    for _ in range(1500):
        b = bytearray(rnd.choice(base))
        hl = struct.unpack(">I", b[6:10])[0]
        for _ in range(rnd.randint(1, 4)):
            b[rnd.randrange(10, 10 + hl) if rnd.random() < .7 else rnd.randrange(len(b))] = rnd.randrange(256)
        # re-sigilam eticheta, ca mutatiile sa ajunga in decodor
        import hashlib
        b[-32:] = hashlib.sha256(bytes(b[:-32])).digest()
        try:
            engine.decompress(bytes(b))
        except ArchiveError:
            pass


def test_arhive_v2_se_citesc():
    d = b"abcabc" * 50
    a = registry.ALGORITHMS["rle-opt"]
    c = a.compress(d, {}).data
    import hashlib
    blob = forge({**BASE, "raw_len": len(d), "sha256": hashlib.sha256(d).hexdigest(), "algo": {"key": "rle-opt", "params": {}}}, c)
    assert engine.decompress(blob)[0].raw == d


def test_cheie_duplicata_respinsa():
    from bitshrink.registry import Algorithm, register_algorithm

    class Falsa(Algorithm):
        key = "lz77-opt"
    Falsa.__module__ = "plugin_rau"
    with pytest.raises(ValueError):
        register_algorithm(Falsa)


@pytest.mark.parametrize("head,name,label", [
    (b"\x89PNG\r\n\x1a\n" + bytes(40), "a.bin", "Imagine PNG"), (b"\xff\xd8\xff\xe0" + bytes(40), "a", "Imagine JPEG"),
    (bytes(4) + b"ftypisom" + bytes(40), "a", "Video MP4/MOV"), (b"PK\x03\x04" + bytes(40), "a.docx", "Document Word"),
    (b"RIFF\0\0\0\0WAVEfmt " + bytes(40), "a", "Audio WAV"), (b"a,b\n1,2\n3,4\n5,6\n", "x", "Tabel CSV/TSV"),
    (b'{"a": 1}', "x", "Date JSON"), (b"%PDF-1.7" + bytes(40), "fals.txt", "Document PDF"),
])
def test_detectare_dupa_continut(head, name, label):
    assert detect.inspect_bytes(head, head, name, len(head)).label == label


def test_recomanda_stocare_pe_aleator(tmp_path):
    f = tmp_path / "r.bin"
    f.write_bytes(os.urandom(70000))
    a = advisor.analyze(str(f))
    assert a["recommended"]["config"]["algo"] == "store"


@pytest.mark.parametrize("obj", list(advisor.OBJECTIVES))
def test_recomandarea_e_realizabila(obj, tmp_path):
    f = tmp_path / "t.log"
    data = b"".join(b"GET /pagina/%d HTTP/1.1 200\n" % (i % 37) for i in range(4000))
    f.write_bytes(data)
    a = advisor.analyze(str(f), objective=obj)
    assert a["exact"] and a["recommended"]["percent"] < 30
    src = advisor.load_for(str(f), "t.log", "octeti")
    r = engine.run(src, Config.from_dict(a["recommended"]["config"]))
    assert r.verified and abs(r.archive_len - a["recommended"]["est_bytes"]) < 400


def test_fara_metode_interzise():
    root = os.path.join(os.path.dirname(__file__), "..")
    interzise = ("import zlib", "import bz2", "import lzma", "import gzip", "ZIP_DEFLATED", "import heapq", "huffman_tree")
    for folder, _, files in os.walk(os.path.join(root, "bitshrink")):
        for fn in files:
            if fn.endswith((".py", ".c")):
                txt = open(os.path.join(folder, fn), encoding="utf-8").read()
                for w in interzise:
                    assert w not in txt, (fn, w)


# ------------------------------------------------------------ SCA (algoritmul echipei)
def test_sca_reversibil_in_ambele_moduri():
    from bitshrink import registry
    from bitshrink.engine import Config, Source, run
    if "sca" not in registry.ALGORITHMS:
        pytest.skip("nucleul C nu contine SCA (rulati scripts/build_native.py)")
    import os as _os
    cazuri = {"gol": b"", "unu": b"a", "zerouri": bytes(200000), "aleator": _os.urandom(30000),
              "periodic": b"abc" * 7000 + b"x", "text": b"compresie fara greedy si fara huffman\n" * 900,
              "amestec": b"x" * 300 + _os.urandom(300) + b"yz" * 400 + _os.urandom(64) * 60}
    for mod in ("maxim", "rapid"):
        for nume, d in cazuri.items():
            r = run(Source(d, "file", {}, nume, len(d)), Config("sca", {"mod": mod}), trace_limit=500)
            assert r.error is None and r.verified, (mod, nume, r.error)


def test_sca_nu_e_mai_slab_decat_modelul_statistic_singur():
    """In modul maxim, arbitrajul poate alege oricand doar predictia statistica."""
    from bitshrink import demo, registry
    from bitshrink.engine import Config, run
    if "sca" not in registry.ALGORITHMS or "cm-mix" not in registry.ALGORITHMS:
        pytest.skip("nucleul C lipseste")
    for nume in ("Log de server web (text repetitiv)", "CSV senzor temperatura (numeric)"):
        src = demo.load_demo(nume)
        sca, cm = run(src, Config("sca")), run(src, Config("cm-mix"))
        assert sca.verified and cm.verified
        assert sca.payload_len <= cm.payload_len * 1.01 + 64, (nume, sca.payload_len, cm.payload_len)


def test_sca_respinge_date_corupte():
    from bitshrink import native
    if not native.has("sca"):
        pytest.skip("nucleul C nu contine SCA")
    import random as _r
    d = b"jeton de copiere urmat de literal " * 300
    comp, _, _ = native.compress("sca", d, (16, 0, 0, 16, 2), 0, 3)
    rng = _r.Random(3)
    for _ in range(200):
        m = bytearray(comp)
        for _k in range(3):
            m[rng.randrange(len(m))] ^= 1 << rng.randrange(8)
        try:
            out = native.decompress("sca", bytes(m), len(d), (16, 0, 0))
            assert len(out) == len(d)          # fara depasiri; continutul e respins apoi de SHA-256
        except ValueError:
            pass


def test_laboratorul_de_comparare():
    from bitshrink import lab
    r = lab.run_lab(demo_name="CSV senzor temperatura (numeric)", sample=64 * 1024)
    assert all(x["verified"] for x in r["rows"] if not x["error"])
    assert any(x.get("curve") and len(x["curve"]) == r["points"] for x in r["rows"])


def test_actiuni_rapide_fisier_si_folder(tmp_path):
    from bitshrink import quick
    f = tmp_path / "note.txt"
    f.write_bytes(b"compresie fara greedy si fara Huffman. " * 400)
    a = quick.handle(str(f))
    assert a.action == "comprimat" and a.out.endswith("note.txt.bshk") and a.out_bytes < a.in_bytes
    assert quick.handle(str(f)).out.endswith("note.txt (2).bshk")          # nimic nu se suprascrie
    b = quick.handle(a.out)
    assert b.action == "restaurat" and b.out.endswith("note (2).txt")
    assert open(b.out, "rb").read() == f.read_bytes()
    d = tmp_path / "dosar"
    (d / "sub").mkdir(parents=True)
    (d / "gol").mkdir()
    (d / "a.bin").write_bytes(bytes(range(256)) * 20)
    (d / "sub" / "b.txt").write_text("salut")
    arc = quick.handle(str(d))
    assert arc.out.endswith("dosar.tar.bshk")
    back = quick.handle(arc.out)
    assert back.out.endswith("dosar (2)")
    assert open(os.path.join(back.out, "a.bin"), "rb").read() == (d / "a.bin").read_bytes()
    assert open(os.path.join(back.out, "sub", "b.txt")).read() == "salut" and os.path.isdir(os.path.join(back.out, "gol"))


def test_actiuni_rapide_nu_despacheteaza_tar_strain(tmp_path):
    import tarfile
    from bitshrink import quick
    (tmp_path / "x.txt").write_text("abc" * 100)
    t = tmp_path / "al_meu.tar"
    with tarfile.open(t, "w") as tf:
        tf.add(tmp_path / "x.txt", arcname="x.txt")
    arc = quick.pack(str(t))
    out = quick.unpack(arc.out)
    assert os.path.isfile(out.out) and out.out.endswith("al_meu (2).tar")   # ramane fisier tar, neatins
