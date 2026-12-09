"""Aplicatia de calculator: animatia bit cu bit, arhivatorul local si iconitele pachetelor."""
import base64
import os
import struct
import sys
import tempfile
import time

import pytest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
os.environ.setdefault("BITSHRINK_WORK", tempfile.mkdtemp())
os.environ.setdefault("BITSHRINK_RATE_POST", "10000")
os.environ.setdefault("BITSHRINK_MAX_UPLOAD", str(4 << 20))      # aceleasi setari ca test_service.py (acelasi proces)

from bitshrink import bittrace, native  # noqa: E402
from bitshrink.algorithms.arith import ArithmeticCoder  # noqa: E402


# ------------------------------------------------------------ animatia este codorul real
@pytest.mark.parametrize("order", [0, 1, 2])
@pytest.mark.parametrize("data", [b"abracadabra " * 90, bytes(range(256)) * 3, bytes(400), b"x"])
def test_urma_e_identica_cu_algoritmul_arith(order, data, monkeypatch):
    params = {"order": order, "shift": 5, "ctx_bits": 12, "prec_bits": 15}
    t = bittrace.trace(data, order=order, limit=4096)
    asteptat = ArithmeticCoder().compress(data, params).data
    monkeypatch.setattr(native, "available", lambda: False)             # si varianta Python
    assert base64.b64decode(t["output"]) == asteptat == ArithmeticCoder().compress(data, params).data
    assert len(t["bits"]["p0"]) == 8 * len(data) == len(t["bits"]["out"])
    assert t["bits"]["out"][-1] == t["body_bytes"] <= len(asteptat)
    # costul inregistrat pe octet este cel al algoritmului (segmentele lui `arith`)
    segs = ArithmeticCoder().compress(data, params, trace_limit=len(data)).segments
    assert len(segs) == len(t["bytes"]["cost"])
    assert all(abs(s.bits - c) < 1e-3 for s, c in zip(segs, t["bytes"]["cost"]))


def test_urma_respecta_limita_si_ordinul():
    t = bittrace.trace(os.urandom(9000), limit=99999)
    assert t["n"] == bittrace.MAX_LIMIT
    with pytest.raises(ValueError):
        bittrace.trace(b"abc", order=3)
    with pytest.raises(ValueError):
        bittrace.build(b"", "gol")


# ------------------------------------------------------------ API-ul local, doar in aplicatia de calculator
pytest.importorskip("httpx")
from fastapi.testclient import TestClient  # noqa: E402

from bitshrink.service.app import app  # noqa: E402

TOKEN = "jeton-de-test-" + "x" * 20


@pytest.fixture(scope="module")
def c():
    with TestClient(app, base_url="http://127.0.0.1:8765") as client:
        yield client


@pytest.fixture
def desktop(monkeypatch):
    monkeypatch.setenv("BITSHRINK_DESKTOP", "1")
    monkeypatch.setenv("BITSHRINK_LOCAL_TOKEN", TOKEN)
    return {"X-BitShrink-Token": TOKEN}


def wait(c, jid):
    for _ in range(1200):
        r = c.get(f"/api/jobs/{jid}").json()
        if r["status"] in ("done", "error"):
            return r
        time.sleep(0.05)
    raise AssertionError("job blocat")


def test_local_lipseste_in_serviciul_public(c, monkeypatch):
    monkeypatch.delenv("BITSHRINK_DESKTOP", raising=False)
    monkeypatch.setenv("BITSHRINK_LOCAL_TOKEN", TOKEN)
    assert c.get("/api/local/places", headers={"X-BitShrink-Token": TOKEN}).status_code == 404


def test_local_cere_jetonul_si_gazda_locala(c, desktop):
    assert c.get("/api/local/places").status_code == 403
    assert c.get("/api/local/places", headers={"X-BitShrink-Token": "gresit"}).status_code == 403
    rebind = dict(desktop, Host="atacator.example:8765")                  # DNS rebinding
    assert c.get("/api/local/places", headers=rebind).status_code == 403
    assert c.get("/api/local/places", headers=desktop).status_code == 200
    assert c.get("/api/local/list?path=relativ", headers=desktop).status_code == 400


def test_local_comprima_testeaza_restaureaza(c, desktop, tmp_path):
    data = b"arhivatorul local scrie rezultatul langa original\n" * 300
    (tmp_path / "doc.txt").write_bytes(data)
    (tmp_path / "sub").mkdir()
    (tmp_path / "sub" / "a.csv").write_bytes(b"1,2,3\n" * 500)
    lst = c.get("/api/local/list", params={"path": str(tmp_path)}, headers=desktop).json()
    assert [x["name"] for x in lst["items"]] == ["sub", "doc.txt"]           # folderele primele

    j = c.post("/api/local/run", headers=desktop, json={"action": "pack", "paths": [str(tmp_path / "doc.txt"), str(tmp_path / "sub")]}).json()
    r = wait(c, j["job_id"])
    assert r["status"] == "done" and r["result"]["failed"] == 0, r
    outs = [x["out"] for x in r["result"]["items"]]
    assert outs == [str(tmp_path / "doc.txt.bshk"), str(tmp_path / "sub.tar.bshk")]

    info = c.get("/api/local/info", params={"path": outs[0]}, headers=desktop).json()
    assert info["archive"]["raw_len"] == len(data) and info["archive"]["name"] == "doc.txt"

    t = wait(c, c.post("/api/local/run", headers=desktop, json={"action": "test", "paths": outs}).json()["job_id"])
    assert t["result"]["failed"] == 0

    u = wait(c, c.post("/api/local/run", headers=desktop, json={"action": "unpack", "paths": outs}).json()["job_id"])
    assert u["result"]["failed"] == 0
    assert (tmp_path / "doc (2).txt").read_bytes() == data                  # nimic nu se suprascrie
    assert (tmp_path / "sub (2)" / "a.csv").read_bytes() == b"1,2,3\n" * 500

    tr = c.get("/api/local/trace", params={"path": str(tmp_path / "doc.txt"), "order": 1, "limit": 256}, headers=desktop).json()
    assert tr["n"] == 256 and tr["name"] == "doc.txt"


def test_bittrace_public(c):
    r = c.post("/api/bittrace", files={"file": ("a.txt", b"fara greedy, fara huffman " * 20)}, data={"order": "2", "limit": "256"})
    assert r.status_code == 200 and r.json()["n"] == 256 and r.json()["order"] == 2
    assert c.post("/api/bittrace", data={"demo": "nu-exista"}).status_code == 400
    assert c.post("/api/bittrace", data={"order": "1"}).status_code == 400


# ------------------------------------------------------------ iconitele pachetelor: fara Deflate cu Huffman
def test_iconitele_sunt_valide(tmp_path):
    scripts = os.path.join(os.path.dirname(__file__), "..", "scripts")
    sys.path.insert(0, scripts)
    try:
        import make_icons
    finally:
        sys.path.remove(scripts)
    pytest.importorskip("PIL")
    out = make_icons.build(str(tmp_path))
    icns = open(out["icns"], "rb").read()
    assert icns[:4] == b"icns" and struct.unpack(">I", icns[4:8])[0] == len(icns)
    ico = open(out["ico"], "rb").read()
    assert ico[:4] == b"\x00\x00\x01\x00" and struct.unpack("<H", ico[4:6])[0] >= 5
    for png in make_icons.pngs_in(icns) + make_icons.pngs_in(ico):
        assert make_icons.only_stored_blocks(png)                         # compress_level=0: blocuri necomprimate
    # .icns mari: JPEG 2000 fara pierderi (codor aritmetic MQ, fara Huffman), pixel cu pixel identic
    from PIL import Image
    import io
    master = make_icons.draw(1024)
    i, jp2 = 8, 0
    while i < len(icns):
        kind, ln = icns[i:i + 4], struct.unpack(">I", icns[i + 4:i + 8])[0]
        data = icns[i + 8:i + ln]
        if data[:12] == b"\x00\x00\x00\x0cjP  \r\n\x87\n":
            px = dict(make_icons.ICNS_TYPES)[kind]
            img = Image.open(io.BytesIO(data))
            img.load()
            assert img.convert("RGBA").tobytes() == master.resize((px, px), Image.LANCZOS).tobytes(), kind
            jp2 += 1
        i += ln
    assert jp2 >= 3 and len(icns) < 400_000
    # fundalul .dmg: TIFF cu paleta, PackBits optim (RLE, nu greedy) si mic
    tif = open(out["dmg_bg"], "rb").read()
    img = Image.open(io.BytesIO(tif))
    img.load()
    assert tif[:4] == b"II*\x00" and img.info.get("compression") == "packbits" and len(tif) < 200_000
    rand = bytes([7] * 300 + list(range(50)) + [9, 9] + [1] * 3)
    enc = make_icons.packbits_optim(rand)                                # optim: 3 repetitii + 1 bloc literal + 2 repetitii
    assert len(enc) == 2 + 2 + 2 + 51 + 2 + 2
    dec, i = bytearray(), 0                                              # decodorul PackBits (TIFF)
    while i < len(enc):
        h = enc[i] - 256 if enc[i] > 127 else enc[i]
        if h >= 0:
            dec += enc[i + 1:i + 2 + h]
            i += 2 + h
        else:
            dec += bytes([enc[i + 1]]) * (1 - h)
            i += 2
    assert bytes(dec) == rand


def test_python_mai_multe_fisiere_si_actiunea_rapida(tmp_path, monkeypatch):
    """quick.pack_many: o singura arhiva „Arhivă.tar.bshk”; quick.pack_fast: fara masurarea algoritmilor."""
    from bitshrink import advisor, quick
    (tmp_path / "D").mkdir()
    (tmp_path / "D" / "x.txt").write_bytes(b"BitShrink " * 500)
    (tmp_path / "a.md").write_bytes(b"# Titlu\n" * 300)
    o = quick.pack_many([str(tmp_path / "a.md"), str(tmp_path / "D")], objective="rapid")
    assert os.path.basename(o.out) == "Arhivă.tar.bshk" and o.in_bytes == 5000 + 2400
    monkeypatch.setattr(advisor, "analyze", lambda *a, **k: (_ for _ in ()).throw(AssertionError("a masurat")))
    f = quick.pack_fast([str(tmp_path / "a.md")])
    assert f.label.startswith("SCA") and f.out.endswith("a.md.bshk")
    g = quick.pack_fast([str(tmp_path / "D")])
    assert "tar" in g.label and g.out.endswith("D.tar.bshk")
    os.rename(o.out, str(tmp_path / "Z.tar.bshk"))
    r = quick.unpack(str(tmp_path / "Z.tar.bshk"))
    assert (tmp_path / "Z" / "D" / "x.txt").read_bytes() == b"BitShrink " * 500
    assert (tmp_path / "Z" / "a.md").read_bytes() == b"# Titlu\n" * 300 and r.action == "restaurat"


def test_arhivatorul_ca_winrar_python(c, desktop, tmp_path, monkeypatch):
    """Serverul Python (local.py): acelasi scenariu ca serverul C; „Deschide” un fisier din arhiva."""
    sys.path.insert(0, os.path.dirname(__file__))
    from arhivator_scenariu import scenariu
    scenariu(lambda url, body: c.post(url, json=body, headers=desktop), lambda jid: wait(c, jid), tmp_path)
    from bitshrink.service import local
    deschise = []
    monkeypatch.setattr(local, "_open_with_system", deschise.append)
    r = c.post("/api/local/open", headers=desktop, json={"path": str(tmp_path / "Totul.bshk"), "entry": "Proiect/Poze/Vara/jurnal.md",
                                                          "strip": "Proiect/Poze/Vara"}).json()
    assert r["ok"] and deschise == [r["out"]] and r["out"].endswith("jurnal.md")
    assert open(r["out"], "rb").read() == b"ziua 1: plaja\n" * 300
