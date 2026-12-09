"""Gazduirea site-ului (scripts/gazduieste_site.py): aceleasi antete pentru fiecare gazduire, servire locala/in retea."""
import json
import os
import sys
import threading
import urllib.request

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts"))

import gazduieste_site as g  # noqa: E402


def test_configurari_pentru_fiecare_gazduire(tmp_path):
    g.write_host_configs(str(tmp_path))
    csp = g.SECURITY["Content-Security-Policy"]
    assert "unsafe-inline" not in csp and "'wasm-unsafe-eval'" in csp           # CSP strict, WebAssembly permis
    headers = (tmp_path / "_headers").read_text()
    assert csp in headers and "application/wasm" in headers                      # Netlify, Cloudflare Pages
    vercel = json.loads((tmp_path / "vercel.json").read_text())
    assert {h["key"] for h in vercel["headers"][0]["headers"]} == set(g.SECURITY)
    ht = (tmp_path / ".htaccess").read_text()
    assert "AddType application/wasm .wasm" in ht and csp in ht and "-Indexes" in ht
    assert (tmp_path / ".nojekyll").exists()                                      # GitHub Pages


def test_publicare_cu_unelte_oficiale(monkeypatch):
    monkeypatch.setattr(g.shutil, "which", lambda name: "/usr/bin/npx")
    for where in g.PUBLISH:
        cmd = g.publish_cmd(where)
        assert cmd[:2] == ["/usr/bin/npx", "--yes"] and g.OUT in cmd
    with pytest.raises(SystemExit):
        g.publish_cmd("necunoscut")
    monkeypatch.setattr(g.shutil, "which", lambda name: None)
    with pytest.raises(SystemExit, match="netlify.com/drop"):                    # fara Node.js: varianta fara unelte
        g.publish_cmd("netlify")


def test_servire_cu_antete(tmp_path, monkeypatch):
    (tmp_path / "aplicatie").mkdir()
    (tmp_path / "index.html").write_text("<a href='aplicatie/'>x</a>", encoding="utf-8")
    (tmp_path / "aplicatie" / "m.wasm").write_bytes(b"\0asm\1\0\0\0")
    monkeypatch.setattr(g, "OUT", str(tmp_path))
    srv = g.http.server.ThreadingHTTPServer(("127.0.0.1", 0), g.Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        base = f"http://127.0.0.1:{srv.server_address[1]}/"
        with urllib.request.urlopen(base + "aplicatie/m.wasm") as r:
            assert r.headers["Content-Type"] == "application/wasm"
            assert r.headers["Content-Security-Policy"] == g.SECURITY["Content-Security-Policy"]
        with urllib.request.urlopen(base) as r:
            assert b"aplicatie/" in r.read()
    finally:
        srv.shutdown()
    assert g.lan_ip().count(".") == 3
