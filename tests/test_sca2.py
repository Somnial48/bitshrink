"""SCA 2: reversibilitate, determinism cu orice numar de fire, compatibilitatea arhivelor SCA 1."""
import os
import sys

import pytest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

from bitshrink import engine, native, registry  # noqa: E402
from bitshrink.engine import Config, Source  # noqa: E402

pytestmark = pytest.mark.skipif(not native.has("sca2"), reason="nucleul C nu contine SCA 2 (scripts/build_native.py)")


def _src(data: bytes, meta=None) -> Source:
    return Source(data, "file", meta or {}, "t.bin", len(data))


def _mixt(n: int) -> bytes:
    """Text, repetitii, zgomot si zerouri, ca sa treaca prin toate ramurile (inclusiv blocuri stocate)."""
    parts, i = [], 0
    rnd = os.urandom(n)
    while sum(map(len, parts)) < n:
        k = i % 4
        parts.append(b"linia %d: compresie fara greedy si fara huffman\n" % i * 40 if k == 0 else
                     rnd[i * 70000 % max(1, n - 70000):][:70000] if k == 1 else
                     bytes(5000) if k == 2 else parts[0][:3000] * 3)
        i += 1
    return b"".join(parts)[:n]


CAZURI = {"gol": b"", "unu": b"a", "zerouri": bytes(200000), "aleator": os.urandom(80000),
          "periodic": b"abc" * 7000 + b"x", "text": b"compresie fara greedy si fara huffman\n" * 900,
          "mixt": _mixt(300000)}


@pytest.mark.parametrize("mod", ["maxim", "rapid"])
@pytest.mark.parametrize("nume", list(CAZURI))
def test_sca2_reversibil(nume, mod):
    data = CAZURI[nume]
    r = engine.run(_src(data), Config("sca", {"mod": mod, "versiune": 2, "mem_bits": 18}))
    assert r.verified, (nume, mod, r.error)


def test_sca2_imagine_cu_pas():
    w, h = 300, 200
    data = bytes(((x * 3 + y * 5) ^ (x * y >> 4)) & 0xFF for y in range(h) for x in range(w))
    r = engine.run(_src(data), Config("sca", {"versiune": 2, "stride": w, "mem_bits": 18}))
    v1 = engine.run(_src(data), Config("sca", {"versiune": 1, "stride": w, "mem_bits": 18}))
    assert r.verified and r.archive_len <= v1.archive_len


def test_sca2_mai_multe_segmente_si_acelasi_rezultat_cu_orice_numar_de_fire():
    data = _mixt((4 << 20) + 300000)                     # 2 segmente
    a = registry.ALGORITHMS["sca"]
    params = registry.resolve_params(a.params, {"versiune": 2, "mem_bits": 16, "effort": 8, "passes": 1})
    try:
        native.set_threads(1)
        unu = a.compress(data, params).data
        native.set_threads(0)
        multe = a.compress(data, params).data
        assert unu == multe                               # firele nu schimba nimic din flux
        assert unu[0] == 2 and unu[1] == 22               # versiunea fluxului, segmente de 4 MiB
        assert a.decompress(multe, len(data), params) == data
        native.set_threads(1)
        assert a.decompress(multe, len(data), params) == data
    finally:
        native.set_threads(0)


def test_sca2_flux_corupt_nu_strica_nimic():
    data = CAZURI["text"] * 3
    a = registry.ALGORITHMS["sca"]
    params = registry.resolve_params(a.params, {"versiune": 2, "mem_bits": 16})
    comp = bytearray(a.compress(data, params).data)
    for i in (0, 1, 2, 5, len(comp) // 2, len(comp) - 1):
        bad = bytearray(comp)
        bad[i] ^= 0x5A
        try:
            out = a.decompress(bytes(bad), len(data), params)
            assert len(out) == len(data)                  # poate decoda altceva, dar nu iese din tampon
        except ValueError:
            pass
    for cut in (0, 1, 3, len(comp) // 3):
        try:
            a.decompress(bytes(comp[:cut]), len(data), params)
        except ValueError:
            pass


def test_arhivele_sca1_vechi_se_citesc(monkeypatch):
    """O arhiva scrisa inainte de SCA 2 nu are 'versiune' in antet: trebuie decodata ca versiunea 1."""
    a = registry.ALGORITHMS["sca"]
    vechi = {k: v for k, v in a.params.items() if k != "versiune"}
    monkeypatch.setattr(type(a), "params", vechi)
    monkeypatch.setattr(type(a), "_fn", staticmethod(lambda p: "sca"))
    data = CAZURI["text"]
    arhiva = engine.compress(_src(data), Config("sca")).archive
    monkeypatch.undo()
    header, _ = engine.read_header(arhiva)
    assert "versiune" not in header["algo"]["params"]
    src, _, _ = engine.decompress(arhiva)
    assert src.raw == data


def test_sca2_nu_comprima_mai_prost_decat_sca1():
    from bitshrink import demo
    for nume in ("Cod sursa + documentatie (text real)", "Log de server web (text repetitiv)"):
        src = demo.load_demo(nume)
        v1 = engine.run(src, Config("sca", {"versiune": 1})).archive_len
        v2 = engine.run(src, Config("sca", {"versiune": 2})).archive_len
        assert v2 <= v1, (nume, v1, v2)


def test_sca2_stocheaza_blocurile_incompresibile():
    data = os.urandom(300000)
    r = engine.run(_src(data), Config("sca", {"versiune": 2}))
    assert r.verified and r.stats["octeti_stocati"] == len(data)
    assert r.payload_len <= len(data) + 64


# ------------------------------------------------------------ SCA 3: coloane de tabel si perechi de cuvinte
def _csv(rows: int) -> bytes:
    import random
    r = random.Random(5)
    oras = ["Chisinau", "Balti", "Cahul", "Orhei"]
    return ("id,oras,suma,stare\n" + "".join(f"{i},{r.choice(oras)},{r.randint(1, 999)}.{r.randint(0, 99):02d},achitat\n"
                                              for i in range(rows))).encode()


@pytest.mark.parametrize("mod", ["maxim", "rapid"])
@pytest.mark.parametrize("nume", list(CAZURI) + ["csv"])
def test_sca3_reversibil(nume, mod):
    data = _csv(3000) if nume == "csv" else CAZURI[nume]
    r = engine.run(_src(data), Config("sca", {"mod": mod, "versiune": 3, "mem_bits": 18}))
    assert r.verified, (nume, mod, r.error)


def test_sca3_implicit_si_flux_marcat():
    a = registry.ALGORITHMS["sca"]
    assert a.params["versiune"].default == 3
    data = _mixt((4 << 20) + 200000)
    params = registry.resolve_params(a.params, {"mem_bits": 16, "effort": 8, "passes": 1})
    try:
        native.set_threads(1)
        unu = a.compress(data, params).data
        native.set_threads(0)
        multe = a.compress(data, params).data
        assert unu == multe and unu[0] == 3                # fluxul SCA 3 incepe cu 3 (un decodor SCA 2 il refuza)
        assert a.decompress(multe, len(data), params) == data
        v2 = registry.resolve_params(a.params, {"versiune": 2, "mem_bits": 16, "effort": 8, "passes": 1})
        with pytest.raises(ValueError):
            a.decompress(multe, len(data), v2)             # fluxul 3 citit ca 2: eroare, nu date gresite
    finally:
        native.set_threads(0)


def test_sca3_castiga_pe_tabele_si_nu_pierde_pe_text():
    for data, minim in ((_csv(6000), 0.05), (CAZURI["text"] * 4, 0.0), (_mixt(400000), 0.0)):
        v2 = engine.run(_src(data), Config("sca", {"versiune": 2})).archive_len
        v3 = engine.run(_src(data), Config("sca", {"versiune": 3})).archive_len
        assert v3 <= v2 * (1 - minim) + 64, (len(data), v2, v3)


def test_arhivele_sca2_se_citesc_si_dupa_sca3():
    data = _csv(2000)
    arh = engine.compress(_src(data), Config("sca", {"versiune": 2})).archive
    header, _ = engine.read_header(arh)
    assert header["algo"]["params"]["versiune"] == 2
    src, _, _ = engine.decompress(arh)
    assert src.raw == data


# ------------------------------------------------------------ SCA 4: retea neuronala mica (optionala)
@pytest.mark.parametrize("mod", ["maxim", "rapid"])
@pytest.mark.parametrize("nume", ["gol", "unu", "aleator", "periodic", "text", "csv"])
def test_sca4_reversibil(nume, mod):
    data = _csv(1500) if nume == "csv" else CAZURI[nume]
    r = engine.run(_src(data), Config("sca", {"mod": mod, "versiune": 4, "mem_bits": 18}))
    assert r.verified, (nume, mod, r.error)


def test_sca4_flux_marcat_determinist_si_compatibil():
    """Fluxul incepe cu 4; acelasi rezultat cu 1 sau N fire (reteaua lucreaza doar cu intregi);
    un decodor SCA 3 il refuza; SCA 3 ramane implicit."""
    a = registry.ALGORITHMS["sca"]
    assert a.params["versiune"].default == 3 and 4 in a.params["versiune"].choices
    data = _mixt((4 << 20) + 150000)
    p4 = registry.resolve_params(a.params, {"versiune": 4, "mem_bits": 16, "effort": 8, "passes": 1})
    try:
        native.set_threads(1)
        unu = a.compress(data, p4).data
        native.set_threads(0)
        multe = a.compress(data, p4).data
        assert unu == multe and unu[0] == 4
        assert a.decompress(multe, len(data), p4) == data
        p3 = registry.resolve_params(a.params, {"versiune": 3, "mem_bits": 16, "effort": 8, "passes": 1})
        with pytest.raises(ValueError):
            a.decompress(multe, len(data), p3)
    finally:
        native.set_threads(0)


def test_sca4_nu_comprima_mai_prost_decat_sca3():
    text = open(os.path.join(os.path.dirname(__file__), "..", "docs", "ALGORITMI.md"), "rb").read()
    for data in (text, _csv(4000)):
        v3 = engine.run(_src(data), Config("sca", {"versiune": 3})).archive_len
        v4 = engine.run(_src(data), Config("sca", {"versiune": 4})).archive_len
        assert v4 <= v3 + 16, (len(data), v3, v4)


def test_verificarea_inclusa_nu_schimba_fluxul():
    """Bitul 0x100 (verificarea inclusa: decodare in paralel cu codarea, comparata octet cu octet) nu schimba
    niciun bit din flux, cu 1 fir (verificare dupa) sau cu mai multe (fir separat), pe 1 sau 2 segmente."""
    import ctypes as C
    f = native._lib.bs_sca2_compress
    f.restype = C.c_int64
    f.argtypes = [C.c_char_p, C.c_int64, C.c_char_p, C.c_int64, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int,
                  C.c_void_p, C.c_int64, C.c_void_p, C.c_void_p]

    def comp(data, mode):
        buf = C.create_string_buffer(len(data) * 2 + 65536)
        n = f(data, len(data), buf, len(buf), 16, 0, mode, 8, 1, None, 0, None, None)
        assert n > 0, n
        return buf.raw[:n]
    try:
        cazuri = [(_mixt(1_300_000), (0x30, 0x31)), (CAZURI["text"], (0x30, 0x40)),
                  (_mixt((4 << 20) + 60_000), (0x30,))]                     # 2 segmente
        for data, moduri in cazuri:
            for threads in (0, 1):
                native.set_threads(threads)
                for mode in moduri:
                    assert comp(data, mode | 0x100) == comp(data, mode), (len(data), threads, mode)
    finally:
        native.set_threads(0)
