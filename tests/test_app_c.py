"""Aplicatia C (native/app): serverul local raspunde ca serviciul Python, iar interfata merge neschimbata.
Se compileaza aici fara fereastra (win_none.c) si se porneste cu --server."""
import json
import os
import shutil
import subprocess
import sys
import time

import pytest

ROOT = os.path.join(os.path.dirname(__file__), "..")
sys.path.insert(0, ROOT)
httpx = pytest.importorskip("httpx")

from bitshrink import engine  # noqa: E402
from bitshrink.engine import Config, Source  # noqa: E402

LIB = ["bs_crypto.c", "bs_json.c", "bs_registry.c", "bs_archive.c", "bs_fs.c", "bs_advisor.c", "bs_quick.c", "bs_trace.c"]
APP = ["http.c", "api.c", "demo.c", "lab.c", "integrate.c", "main.c", "win_none.c"]
TEXT = open(os.path.join(ROOT, "README.md"), "rb").read() * 3


@pytest.fixture(scope="module")
def app(tmp_path_factory):
    if os.name == "nt":
        pytest.skip("pe Windows aplicatia C se verifica la construire (scripts/build_app.py)")
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        pytest.skip("fara compilator C")
    d = tmp_path_factory.mktemp("app")
    subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "embed_static.py"), str(d / "static_data.c")], check=True, capture_output=True)
    exe = d / "BitShrink"
    src = [os.path.join(ROOT, "native", "bitshrink_core.c")] + [os.path.join(ROOT, "native", "lib", f) for f in LIB] + \
          [os.path.join(ROOT, "native", "app", f) for f in APP] + [str(d / "static_data.c")]
    subprocess.run([cc, "-std=c99", "-O2", "-w", "-pthread", "-D_DARWIN_C_SOURCE", "-D_GNU_SOURCE",
                    "-I" + os.path.join(ROOT, "native", "lib"), "-I" + os.path.join(ROOT, "native", "app"),
                    "-o", str(exe), *src, "-lm"], check=True, capture_output=True)
    p = subprocess.Popen([str(exe), "--server"], stdout=subprocess.PIPE, text=True)
    port, token = p.stdout.readline().split()
    base = f"http://127.0.0.1:{port}"
    client = httpx.Client(base_url=base, headers={"X-BitShrink-Token": token}, timeout=120)
    yield {"c": client, "base": base, "token": token, "exe": exe}
    p.kill()


def wait(c, jid):
    for _ in range(2400):
        r = c.get(f"/api/jobs/{jid}").json()
        if r["status"] in ("done", "error"):
            return r
        time.sleep(0.05)
    raise AssertionError("job blocat")


def test_securitate(app):
    base, token = app["base"], app["token"]
    assert httpx.get(base + "/api/catalog").status_code == 403                               # fara jeton
    assert httpx.get(base + "/api/catalog", headers={"X-BitShrink-Token": "x" * 32}).status_code == 403
    assert httpx.get(base + "/api/catalog", headers={"X-BitShrink-Token": token, "Host": "rau.example"}).status_code == 403
    assert httpx.get(base + "/api/catalog", cookies={"bstok": token}).status_code == 200      # cookie-ul din boot.js
    r = httpx.post(base + "/api/local/run", headers={"X-BitShrink-Token": token, "Origin": "https://rau.example"}, json={})
    assert r.status_code == 403
    r = httpx.get(base + "/")
    assert r.status_code == 200 and "boot.js" in r.text and "default-src 'self'" in r.headers["content-security-policy"]
    assert r.headers["x-frame-options"] == "DENY"


def test_catalog_ca_in_python(app):
    from bitshrink import registry
    c = app["c"].get("/api/catalog").json()
    assert [a["key"] for a in c["algorithms"]] == list(registry.ALGORITHMS)
    for a in c["algorithms"]:
        py = registry.ALGORITHMS[a["key"]].params
        assert {k: v["default"] for k, v in a["params"].items()} == {k: p.default for k, p in py.items()}
    assert c["desktop"] and c["demos"]


def test_incarca_analizeaza_comprima_descarca(app):
    c = app["c"]
    u = c.post("/api/uploads", files={"file": ("../../raport.md", TEXT)}, data={"objective": "maxim"}).json()
    assert u["name"] == "raport.md"
    a = wait(c, u["job_id"])["result"]
    assert a["recommended"] and a["ranking"]
    j = c.post(f"/api/uploads/{u['upload_id']}/compress", json={"config": a["recommended"]["config"], "password": "p ăîș"}).json()
    r = wait(c, j["job_id"])
    assert r["status"] == "done" and r["result"]["verified"] and r["result"]["protected"]
    arch = c.get(f"/api/jobs/{j['job_id']}/download")
    assert "raport.bshk" in arch.headers["content-disposition"]
    src, _, _ = engine.decompress(arch.content, password="p ăîș")                            # Python citeste arhiva C
    assert src.raw == TEXT


def test_continut_comprimat_si_5_minute(app, tmp_path):
    """Date deja comprimate: se masoara doar metodele care pot ajuta (rapid); rezultatul se pastreaza 5 minute;
    o metoda aleasa care ar mari fisierul primeste mesajul corect (nu „deja comprimat”)."""
    from bitshrink import advisor
    c = app["c"]
    rnd = os.urandom(300_000)
    u = c.post("/api/uploads", files={"file": ("film.mp4", rnd)}).json()
    a = wait(c, u["job_id"])["result"]
    keys = sorted(r["config"]["algo"] for r in a["ranking"])
    assert keys == ["lz-arith", "sca", "store"] and a["recommended"]["config"]["algo"] == "store"
    assert any("deja comprimat" in n for n in a["notes"])
    (tmp_path / "film.mp4").write_bytes(rnd)
    py = advisor.analyze(str(tmp_path / "film.mp4"), "film.mp4", "echilibrat")             # Python: aceiasi candidati
    assert sorted(r["config"]["algo"] for r in py["ranking"]) == keys
    j = c.post(f"/api/uploads/{u['upload_id']}/compress", json={"config": {"algo": "rle-opt", "params": {}, "chain": []}}).json()
    r = wait(c, j["job_id"])["result"]
    assert r["expires_s"] == 300 and r["kept_size"] and "Stocare" in r["note"] and "deja comprimat" not in r["note"]
    t = c.post("/api/uploads", files={"file": ("t.txt", TEXT)}).json()
    assert len(wait(c, t["job_id"])["result"]["ranking"]) >= 9                            # text: toate metodele


def test_restaureaza_arhiva_python(app):
    c = app["c"]
    arch = engine.compress(Source(TEXT, "file", {}, "date.txt", len(TEXT)), Config("lz-arith")).archive
    j = c.post("/api/decompress", files={"file": ("date.txt.bshk", arch)}).json()
    r = wait(c, j["job_id"])["result"]
    assert r["filename"] == "date.txt" and r["algo"] == "lz-arith"
    assert c.get(f"/api/jobs/{j['job_id']}/download").content == TEXT
    z = c.get("/api/bundle", params={"jobs": j["job_id"]})
    assert z.status_code == 200 and z.content[:4] == b"PK\x03\x04"


def test_bit_cu_bit_si_laboratorul(app):
    c = app["c"]
    demos = c.get("/api/catalog").json()["demos"]
    t = c.post("/api/bittrace", data={"demo": demos[1], "order": "2", "limit": "256"}).json()
    assert t["n"] == 256 and len(t["bits"]["p0"]) == 2048
    t = c.post("/api/bittrace", files={"file": ("a.txt", TEXT)}, data={"order": "1", "limit": "512"}).json()
    assert t["n"] == 512
    j = c.post("/api/lab", data={"demo": demos[2], "sample_kb": "64", "algos": "arith,sca,store"}).json()
    lab = wait(c, j["job_id"])["result"]
    assert [r["label"] for r in lab["rows"]] == ["Aritmetic", "SCA", "SCA rapid", "Stocare (referinta)"]
    assert all(r["verified"] and len(r["curve"]) == 120 for r in lab["rows"])


def test_arhivatorul_local(app, tmp_path):
    c = app["c"]
    (tmp_path / "doc.txt").write_bytes(TEXT)
    (tmp_path / "sub").mkdir()
    (tmp_path / "sub" / "a.csv").write_bytes(b"1,2,3\n" * 500)
    lst = c.get("/api/local/list", params={"path": str(tmp_path)}).json()
    assert [x["name"] for x in lst["items"]] == ["sub", "doc.txt"]
    r = wait(c, c.post("/api/local/run", json={"action": "pack", "paths": [str(tmp_path / "doc.txt"), str(tmp_path / "sub")]}).json()["job_id"])
    assert r["result"]["failed"] == 0
    outs = [x["out"] for x in r["result"]["items"]]
    info = c.get("/api/local/info", params={"path": outs[0]}).json()
    assert info["archive"]["raw_len"] == len(TEXT) and info["archive"]["name"] == "doc.txt"
    assert wait(c, c.post("/api/local/run", json={"action": "test", "paths": outs}).json()["job_id"])["result"]["failed"] == 0
    assert wait(c, c.post("/api/local/run", json={"action": "unpack", "paths": outs}).json()["job_id"])["result"]["failed"] == 0
    assert (tmp_path / "doc (2).txt").read_bytes() == TEXT
    assert (tmp_path / "sub (2)" / "a.csv").read_bytes() == b"1,2,3\n" * 500
    assert c.get("/api/local/list", params={"path": "relativ"}).status_code == 400
    tr = c.get("/api/local/trace", params={"path": str(tmp_path / "doc.txt"), "order": 1, "limit": 128}).json()
    assert tr["n"] == 128


def test_consola(app, tmp_path):
    f = tmp_path / "x.log"
    f.write_bytes(TEXT)
    r = subprocess.run([str(app["exe"]), "--consola", "--rapid", str(f)], capture_output=True, text=True)
    assert r.returncode == 0 and "verificat" in r.stdout
    src, _, _ = engine.decompress((tmp_path / "x.log.bshk").read_bytes())
    assert src.raw == TEXT
    r = subprocess.run([str(app["exe"]), "--consola", str(tmp_path / "x.log.bshk")], capture_output=True, text=True)
    assert r.returncode == 0 and (tmp_path / "x (2).log").read_bytes() == TEXT


def test_actiuni_fortate_din_meniu(app, tmp_path):
    """--comprima / --dezarhiveaza: ce cere meniul de clic dreapta (Quick Actions, Explorer)."""
    exe = str(app["exe"])
    f = tmp_path / "doc.txt"
    f.write_bytes(TEXT)
    r = subprocess.run([exe, "--consola", "--dezarhiveaza", str(f)], capture_output=True, text=True)
    assert r.returncode == 1 and "Nu este o arhivă BitShrink" in r.stdout and not (tmp_path / "doc.txt.bshk").exists()
    d = tmp_path / "Folder ăș" / "sub"
    d.mkdir(parents=True)
    (d / "a.txt").write_bytes(TEXT)
    for p in (f, tmp_path / "Folder ăș"):                                            # cate un element: arhiva lui
        r = subprocess.run([exe, "--consola", "--comprima", str(p)], capture_output=True, text=True)
        assert r.returncode == 0, r.stdout
        assert "Măsor" not in r.stdout                                                # clic dreapta: fara masurare
    assert (tmp_path / "doc.txt.bshk").exists() and (tmp_path / "Folder ăș.tar.bshk").exists()
    assert engine.read_header((tmp_path / "doc.txt.bshk").read_bytes())[0]["algo"]["key"] == "sca"
    r = subprocess.run([exe, "--consola", "--comprima", str(tmp_path / "doc.txt.bshk")], capture_output=True, text=True)
    assert r.returncode == 0 and (tmp_path / "doc.txt.bshk.bshk").exists()          # o arhiva se comprima, nu se desface
    shutil.rmtree(tmp_path / "Folder ăș")
    r = subprocess.run([exe, "--consola", "--dezarhiveaza", str(tmp_path / "Folder ăș.tar.bshk")], capture_output=True, text=True)
    assert r.returncode == 0 and (tmp_path / "Folder ăș" / "sub" / "a.txt").read_bytes() == TEXT


def test_mai_multe_fisiere_intr_o_singura_arhiva(app, tmp_path):
    """Ca la .zip: clic dreapta pe mai multe elemente (--comprima cu mai multe cai) si butonul din Arhivator
    („pack_one”) fac O SINGURA arhiva „Arhivă.tar.bshk”, restaurata ca folder; Python o citeste la fel."""
    from bitshrink import quick
    exe = str(app["exe"])
    sel = tmp_path / "sel"
    (sel / "Poze" / "sub").mkdir(parents=True)
    (sel / "gol").mkdir()
    (sel / "raport ăș.md").write_bytes(TEXT)
    (sel / "date.csv").write_bytes(b"1,2,3\n" * 900)
    (sel / "Poze" / "foto.jpg").write_bytes(os.urandom(40_000))
    (sel / "Poze" / "sub" / "r.txt").write_bytes(TEXT[:3000])
    items = [str(sel / n) for n in ("raport ăș.md", "date.csv", "Poze", "gol")]
    r = subprocess.run([exe, "--consola", "--comprima", *items], capture_output=True, text=True)
    assert r.returncode == 0 and "Măsor" not in r.stdout, r.stdout
    arh = sel / "Arhivă.tar.bshk"
    h = engine.read_header(arh.read_bytes())[0]
    assert h["algo"]["key"] == "sca" and [c["key"] for c in h["chain"]] == ["tar-split"]
    orig = sum(os.path.getsize(os.path.join(dp, f)) for dp, _, fs in os.walk(sel) for f in fs if f != "Arhivă.tar.bshk")
    assert arh.stat().st_size < orig
    back = tmp_path / "back"
    back.mkdir()
    shutil.copy(arh, back)
    o = quick.unpack(str(back / "Arhivă.tar.bshk"))                                  # Python restaureaza arhiva C
    out = back / "Arhivă"
    assert o.out == str(out) and (out / "raport ăș.md").read_bytes() == TEXT and (out / "gol").is_dir()
    assert (out / "Poze" / "foto.jpg").read_bytes() == (sel / "Poze" / "foto.jpg").read_bytes()
    assert (out / "Poze" / "sub" / "r.txt").read_bytes() == TEXT[:3000]
    # din Arhivator: „Comprimă într-o singură arhivă” (cu masurare, ca restul aplicatiei)
    c = app["c"]
    res = wait(c, c.post("/api/local/run", json={"action": "pack_one", "paths": items[:2]}).json()["job_id"])["result"]
    assert res["failed"] == 0 and res["items"][0]["out"].endswith("Arhivă (2).tar.bshk")
    shutil.rmtree(back)
    back.mkdir()
    shutil.copy(res["items"][0]["out"], back / "x.tar.bshk")
    assert wait(c, c.post("/api/local/run", json={"action": "unpack", "paths": [str(back / "x.tar.bshk")]}).json()["job_id"])["result"]["failed"] == 0
    assert (back / "x" / "date.csv").read_bytes() == b"1,2,3\n" * 900
    # arhiva Python cu mai multe elemente se restaureaza in C
    o = quick.pack_fast([str(sel / "date.csv"), str(sel / "Poze")])
    shutil.copy(o.out, back / "py.tar.bshk")
    assert subprocess.run([exe, "--consola", "--dezarhiveaza", str(back / "py.tar.bshk")], capture_output=True).returncode == 0
    assert (back / "py" / "Poze" / "sub" / "r.txt").read_bytes() == TEXT[:3000]
    # aceeasi cale de doua ori (macOS o trimite si prin „openFiles”): o data, nu „același nume”
    r = subprocess.run([exe, "--consola", "--comprima", str(sel / "date.csv"), str(sel / "gol"), str(sel / "date.csv")], capture_output=True, text=True)
    assert r.returncode == 0 and (sel / "Arhivă (2).tar.bshk").exists(), r.stdout
    # nume identice in varf: refuzat, nu se suprascrie nimic
    (sel / "Poze" / "date.csv").write_bytes(b"alt")
    r = subprocess.run([exe, "--consola", "--comprima", str(sel / "date.csv"), str(sel / "Poze" / "date.csv")], capture_output=True, text=True)
    assert r.returncode == 1 and "același nume" in r.stdout


@pytest.mark.skipif(sys.platform not in ("darwin", "linux"), reason="integrarea macOS/Linux")
def test_integrare_meniu_clic_dreapta(app, tmp_path):
    """macOS: doua Quick Actions in ~/Library/Services; Linux: scripturi Files/Nemo. HOME e un folder temporar."""
    env = dict(os.environ, HOME=str(tmp_path), XDG_DATA_HOME=str(tmp_path / "share"))
    (tmp_path / "share" / "nautilus").mkdir(parents=True)
    r = subprocess.run([str(app["exe"]), "--integreaza"], capture_output=True, text=True, env=env)
    assert r.returncode == 0 and "Gata" in r.stdout
    if sys.platform == "darwin":
        import plistlib
        svc = tmp_path / "Library" / "Services"
        types = {}
        for title in ("Comprimă cu BitShrink", "Dezarhivează cu BitShrink"):
            w = svc / (title + ".workflow") / "Contents"
            info = plistlib.loads((w / "Info.plist").read_bytes())["NSServices"][0]
            doc = plistlib.loads((w / "document.wflow").read_bytes())
            assert info["NSMenuItem"]["default"] == title and info["NSRequiredContext"]["NSApplicationIdentifier"] == "com.apple.finder"
            assert doc["workflowMetaData"]["workflowTypeIdentifier"] == "com.apple.Automator.servicesMenu"
            cmd = doc["actions"][0]["action"]["ActionParameters"]["COMMAND_STRING"]
            assert ("--comprima" if "Comprim" in title else "--dezarhiveaza") in cmd and '"$@"' in cmd
            types[title] = info["NSSendFileTypes"]
        assert types == {"Comprimă cu BitShrink": ["public.item"], "Dezarhivează cu BitShrink": ["md.utm.bitshrink.arhiva"]}
        subprocess.run([str(app["exe"]), "--dezintegreaza"], capture_output=True, text=True, env=env, check=True)
        assert not any(svc.iterdir())
    else:
        s = tmp_path / "share" / "nautilus" / "scripts"
        assert "--comprima" in (s / "Comprimă cu BitShrink").read_text() and "--dezarhiveaza" in (s / "Dezarhivează cu BitShrink").read_text()
        subprocess.run([str(app["exe"]), "--dezintegreaza"], capture_output=True, text=True, env=env, check=True)
        assert not (s / "Comprimă cu BitShrink").exists()


def _folder_tar_bytes(tmp_path):
    """Un tar de folder BitShrink cu „fotografii” (continut aleator) si cateva fisiere text."""
    import random
    from bitshrink import quick
    rnd = random.Random(7)
    d = tmp_path / "Poze"
    (d / "an 2026").mkdir(parents=True)
    for i in range(25):
        (d / "an 2026" / f"IMG_{i:03d}.jpg").write_bytes(rnd.randbytes(rnd.randint(300, 40000)))
    (d / "note.txt").write_bytes(TEXT)
    quick._tar_folder(str(d), str(tmp_path / "Poze.tar"))
    return (tmp_path / "Poze.tar").read_bytes()


def test_tar_split_python_si_c(app, tmp_path):
    """tar-split: aceeasi transformare in Python si C, arhivele se citesc in ambele sensuri."""
    c = app["c"]
    data = _folder_tar_bytes(tmp_path)
    cfg = Config("sca", {}, [("tar-split", {})])
    arch = engine.compress(Source(data, "file", {}, "Poze.tar", len(data)), cfg).archive
    j = c.post("/api/decompress", files={"file": ("Poze.tar.bshk", arch)}).json()                 # C citeste arhiva Python
    assert wait(c, j["job_id"])["status"] == "done" and c.get(f"/api/jobs/{j['job_id']}/download").content == data
    u = c.post("/api/uploads", files={"file": ("Poze.tar", data)}, data={"objective": "rapid"}).json()
    wait(c, u["job_id"])
    j = c.post(f"/api/uploads/{u['upload_id']}/compress", json={"config": cfg.to_dict()}).json()
    r = wait(c, j["job_id"])
    assert r["status"] == "done" and r["result"]["verified"]
    carch = c.get(f"/api/jobs/{j['job_id']}/download").content
    src, _, _ = engine.decompress(carch)                                                       # Python citeste arhiva C
    assert src.raw == data
    assert abs(len(carch) - len(arch)) < 64                                                     # acelasi flux, cu alt antet


def test_arhiva_nu_iese_mai_mare(app, tmp_path):
    """Continut deja comprimat: arhiva ramane practic cat originalul (fisier: stocare; folder: antete tar separate)."""
    import random
    from bitshrink import quick
    rnd = random.Random(3)
    f = tmp_path / "video.mp4"
    f.write_bytes(rnd.randbytes(300_000))
    d = tmp_path / "Poze"
    d.mkdir()
    sizes = [rnd.randint(500, 60_000) for _ in range(40)]
    for i, n in enumerate(sizes):
        (d / f"IMG_{i:03d}.jpg").write_bytes(rnd.randbytes(n))
    r = subprocess.run([str(app["exe"]), "--consola", str(f), str(d)], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout
    assert (tmp_path / "video.mp4.bshk").stat().st_size - 300_000 < 256                  # doar antetul
    extra = (tmp_path / "Poze.tar.bshk").stat().st_size - sum(sizes)
    assert extra < 2048, extra                                                          # tar-ul ar adauga ~30 KB
    o = quick.pack(str(d), say=lambda t: None)                                          # la fel in Python
    assert o.out_bytes - sum(sizes) < 2048 and o.in_bytes == sum(sizes)
    for name in ("video.mp4.bshk", "Poze.tar.bshk"):                                     # antetul compact se citeste
        engine.decompress((tmp_path / name).read_bytes())


def test_arhivatorul_ca_winrar(app, tmp_path):
    """Serverul C: arhiva cu nume ales, continutul ei, extragere selectiva / in alt folder / in folder nou, parola."""
    sys.path.insert(0, os.path.dirname(__file__))
    from arhivator_scenariu import scenariu
    c = app["c"]
    scenariu(lambda url, body: c.post(url, json=body), lambda jid: wait(c, jid), tmp_path)
