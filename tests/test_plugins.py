"""Teste automate pentru TOATE plugin-urile incarcate (inclusiv cele noi din plugins/).

    python -m pytest tests          sau          python tests/test_plugins.py

Orice algoritm sau transformare adaugata este testata automat: comprimare,
decomprimare si verificare bit cu bit pe date variate.
"""
import os
import random
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from bitshrink import engine, registry  # noqa: E402
from bitshrink.engine import Config, Source  # noqa: E402

random.seed(7)
_W = "compresie fara greedy parsing optimal dictionar fraza cod".split()
CASES = {
    "gol": b"", "un_octet": b"a", "zerouri": bytes(20000), "aleator": os.urandom(4000),
    "text": " ".join(random.choice(_W) for _ in range(3000)).encode(),
    "periodic": b"ab" * 2000 + b"a" * 777, "amestec": b"x" * 300 + os.urandom(300) + b"yz" * 400,
}


def _image(c=3, h=23, w=37):
    raw = np.random.default_rng(c).integers(0, 256, c * h * w, dtype=np.uint8).tobytes()
    return Source(raw, "image", {"shape": [c, h, w]}, "img", len(raw))


def _video(f=4, h=9, w=16):
    raw = np.random.default_rng(f).integers(0, 256, f * 3 * h * w, dtype=np.uint8).tobytes()
    return Source(raw, "video", {"shape": [f, 3, h, w], "fps": 10.0}, "vid", len(raw))


def test_toti_algoritmii_fara_pierderi():
    assert registry.ALGORITHMS, "niciun algoritm incarcat"
    assert not registry.LOAD_ERRORS, registry.LOAD_ERRORS
    for key in registry.ALGORITHMS:
        for name, data in CASES.items():
            r = engine.run(Source(data, "file", {}, name, len(data)), Config(key), trace_limit=500)
            assert r.error is None and r.verified, (key, name, r.error)


def test_toate_transformarile_reversibile():
    sources = {"file": Source(CASES["text"], "file", {}, "t", 0), "image": _image(), "video": _video()}
    for key, t in registry.TRANSFORMS.items():
        for kind in t.kinds:
            r = engine.run(sources[kind], Config("rle-opt", {}, [(key, {})]))
            assert r.error is None and r.verified, (key, kind, r.error)


def test_variante_de_parametri():
    src = Source(CASES["text"], "file", {}, "t", 0)
    for order in (0, 1, 2):
        assert engine.run(src, Config("arith", {"order": order})).verified
    assert engine.run(src, Config("lz77-opt", {"window_bits": 12, "effort": 4})).verified
    assert engine.run(src, Config("lzw-fp", {"max_bits": 12})).verified


def test_arhiva_corupta_respinsa():
    r = engine.run(Source(CASES["text"], "file", {}, "t", 0), Config("lz77-opt"))
    bad = bytearray(r.archive)
    bad[-15] ^= 0x01
    try:
        engine.decompress(bytes(bad))
        raise AssertionError("arhiva corupta acceptata")
    except ValueError:
        pass


if __name__ == "__main__":
    for fn in [v for k, v in dict(globals()).items() if k.startswith("test_")]:
        fn()
        print("OK ", fn.__name__)
