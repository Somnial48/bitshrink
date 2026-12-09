"""Testeaza API-ul serviciului de la un capat la altul."""
import os
import sys
import tempfile
import time

import pytest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
os.environ.update(BITSHRINK_WORK=tempfile.mkdtemp(), BITSHRINK_MAX_UPLOAD=str(4 << 20), BITSHRINK_RATE_POST="10000")
pytest.importorskip("httpx")
from fastapi.testclient import TestClient  # noqa: E402

from bitshrink.service.app import app  # noqa: E402

TEXT = b"serviciul de compresie functioneaza corect\n" * 400


@pytest.fixture(scope="module")
def c():
    with TestClient(app) as client:
        yield client


def wait(c, jid):
    for _ in range(600):
        r = c.get(f"/api/jobs/{jid}").json()
        if r["status"] in ("done", "error"):
            return r
        time.sleep(0.05)
    raise AssertionError("job blocat")



def test_circuit_complet_identic(c):
    u = c.post("/api/uploads", files={"file": ("../../a.log", TEXT)}, data={"objective": "maxim"}).json()
    assert u["name"] == "a.log"
    a = wait(c, u["job_id"])["result"]
    assert a["recommended"]["percent"] < 20
    j = c.post(f"/api/uploads/{u['upload_id']}/compress", json={"config": a["recommended"]["config"]}).json()["job_id"]
    assert wait(c, j)["result"]["verified"]
    arc = c.get(f"/api/jobs/{j}/download").content
    d = c.post("/api/decompress", files={"file": ("a.bshk", arc)}).json()["job_id"]
    assert wait(c, d)["status"] == "done"
    assert c.get(f"/api/jobs/{d}/download").content == TEXT


def test_stocare_disponibila_in_serviciu(c):
    assert "store" in {a["key"] for a in c.get("/api/catalog").json()["algorithms"]}


def test_limite_si_acces(c):
    assert c.post("/api/uploads", files={"file": ("m", bytes(6 << 20))}).status_code == 413
    assert c.post("/api/decompress", headers={"origin": "https://rau.example"}, files={"file": ("a", b"x")}).status_code == 403
    assert c.get("/api/jobs/inexistent").status_code == 404
    assert c.get("/").headers["x-frame-options"] == "DENY"


def test_configuratie_invalida(c):
    u = c.post("/api/uploads", files={"file": ("a", b"abc")}).json()
    wait(c, u["job_id"])
    for cfg in ({"algo": "nope"}, {"algo": "arith", "params": {"order": 9}}, {"algo": "arith", "chain": [["x", {}]]}):
        assert c.post(f"/api/uploads/{u['upload_id']}/compress", json={"config": cfg}).status_code == 400


def test_arhiva_stricata_e_refuzata(c):
    r = wait(c, c.post("/api/decompress", files={"file": ("a.bshk", b"nu e arhiva")}).json()["job_id"])
    assert r["status"] == "error" and "BitShrink" in r["error"]
