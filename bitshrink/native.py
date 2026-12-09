"""Legatura cu nucleul C (bitshrink/_native). Daca lipseste, algoritmii de baza
folosesc implementarile Python (flux identic), iar cei noi nu sunt disponibili."""
from __future__ import annotations

import ctypes as C
import os
import platform
import sys

from .registry import Segment

ABI = 3
_KINDS = ["literal", "copiere", "repetitie", "fraza", "octet"]
_ALGOS = {
    "rle": (0, True), "lzw": (1, True), "lz77": (3, True), "arith": (4, False), "cm": (2, False), "la": (4, True),
    "sca": (5, True), "sca2": (5, True),
}
_OPTIONAL = {"sca", "sca2"}  # adaugati dupa ABI 3: o biblioteca veche ramane utilizabila fara ei
_missing: set = set()
_ERR = {-1: "tampon insuficient", -2: "date corupte", -3: "memorie insuficienta", -4: "parametri invalizi"}


class _Seg(C.Structure):
    _fields_ = [("start", C.c_int32), ("length", C.c_int32), ("bits", C.c_float), ("kind", C.c_int32)]


def _candidates():
    arch = platform.machine().lower().replace("amd64", "x86_64").replace("aarch64", "arm64")
    ext = {"Windows": ".dll", "Darwin": ".dylib"}.get(platform.system(), ".so")
    name = f"bitshrink_core-{platform.system().lower()}-{arch}{ext}"
    roots = [os.path.join(os.path.dirname(os.path.abspath(__file__)), "_native")]
    if getattr(sys, "_MEIPASS", None):
        roots.insert(0, os.path.join(sys._MEIPASS, "bitshrink", "_native"))
    return [os.path.join(r, name) for r in roots]


def _load():
    if os.environ.get("BITSHRINK_NO_NATIVE"):
        return None
    for path in _candidates():
        if not os.path.exists(path):
            continue
        try:
            lib = C.CDLL(path)
            lib.bs_abi.restype = C.c_int
            if lib.bs_abi() != ABI:
                continue
        except (OSError, AttributeError):
            continue
        for name, (nint, stats) in _ALGOS.items():
            pre = "bs_" + name
            if name in _OPTIONAL and not hasattr(lib, pre + "_compress"):
                _missing.add(name)
                continue
            f = getattr(lib, pre + "_compress")
            f.restype = C.c_int64
            f.argtypes = [C.c_char_p, C.c_int64, C.c_void_p, C.c_int64] + [C.c_int] * nint + \
                [C.c_void_p, C.c_int64, C.POINTER(C.c_int64)] + ([C.POINTER(C.c_int64)] if stats else [])
            g = getattr(lib, pre + "_decompress")
            g.restype = C.c_int64
            nd = {"rle": 0, "lzw": 1, "lz77": 1, "arith": 4, "cm": 2, "la": 1, "sca": 3, "sca2": 3}[name]
            g.argtypes = [C.c_char_p, C.c_int64, C.c_void_p, C.c_int64] + [C.c_int] * nd
        if hasattr(lib, "bs_set_threads"):
            lib.bs_set_threads.restype = None
            lib.bs_set_threads.argtypes = [C.c_int]
        lib.bs_bwt_forward.restype = C.c_int64
        lib.bs_bwt_forward.argtypes = [C.c_char_p, C.c_int64, C.c_void_p, C.POINTER(C.c_int64)]
        lib.bs_bwt_inverse.restype = C.c_int64
        lib.bs_bwt_inverse.argtypes = [C.c_char_p, C.c_int64, C.c_int64, C.c_void_p]
        for f in (lib.bs_mtf_forward, lib.bs_mtf_inverse):
            f.restype = None
            f.argtypes = [C.c_char_p, C.c_int64, C.c_void_p]
        lib.bs_med.restype = C.c_int64
        lib.bs_med.argtypes = [C.c_char_p, C.c_int64, C.c_void_p, C.c_int64, C.c_int64, C.c_int]
        lib.bs_mc_forward.restype = C.c_int64
        lib.bs_mc_forward.argtypes = [C.c_char_p] + [C.c_int64] * 4 + [C.c_int, C.c_int, C.c_void_p, C.c_void_p]
        lib.bs_mc_inverse.restype = C.c_int64
        lib.bs_mc_inverse.argtypes = [C.c_char_p] + [C.c_int64] * 4 + [C.c_int, C.c_char_p, C.c_int64, C.c_void_p]
        return lib
    return None


_lib = _load()


def available() -> bool:
    return _lib is not None


def has(name: str) -> bool:
    """Exista functia in biblioteca incarcata? (o biblioteca veche nu are algoritmii adaugati ulterior)"""
    return _lib is not None and name not in _missing


def stale() -> bool:
    """Biblioteca incarcata e mai veche decat sursa: trebuie recompilata (scripts/build_native.py)."""
    return _lib is not None and bool(_missing)


def set_threads(n: int) -> None:
    """Numarul de fire pentru SCA 2 (0 = automat, 1 = fara fire). Rezultatul nu depinde de el."""
    if _lib is not None and hasattr(_lib, "bs_set_threads"):
        _lib.bs_set_threads(int(n))


def _buf(n: int):
    ba = bytearray(max(n, 1))
    return ba, (C.c_char * len(ba)).from_buffer(ba)


def _fail(what: str, r: int):
    raise ValueError(f"{what}: {_ERR.get(r, r)}")


def compress(name: str, data: bytes, args: tuple, trace_limit: int, nstats: int):
    """Returneaza (flux, statistici, segmente | None)."""
    f = getattr(_lib, f"bs_{name}_compress")
    has_stats = _ALGOS[name][1]
    cap = 3 * len(data) + 4096
    seg_n = C.c_int64(0)
    segs = (_Seg * trace_limit)() if trace_limit else None
    stats = (C.c_int64 * max(nstats, 1))()
    while True:
        ba, raw = _buf(cap)
        extra = [stats] if has_stats else []
        r = f(data, len(data), C.addressof(raw), cap, *args, segs, trace_limit, C.byref(seg_n), *extra)
        if r != -1:
            break
        del raw
        cap *= 4
    if r < 0:
        _fail(name, r)
    out = bytes(memoryview(raw)[:r])
    seg_list = None
    if trace_limit:
        seg_list = [Segment(s.start, s.length, _KINDS[s.kind], float(s.bits)) for s in segs[:seg_n.value]]
    return out, list(stats), seg_list


def decompress(name: str, comp: bytes, out_len: int, args: tuple) -> bytes:
    ba, raw = _buf(out_len)
    r = getattr(_lib, f"bs_{name}_decompress")(comp, len(comp), C.addressof(raw), out_len, *args)
    if r < 0:
        _fail(name, r)
    if r != out_len:
        raise ValueError(f"{name}: lungime gresita (date corupte)")
    return bytes(memoryview(raw)[:r])


def bwt_forward(block: bytes):
    ba, raw = _buf(len(block))
    p = C.c_int64(0)
    r = _lib.bs_bwt_forward(block, len(block), C.addressof(raw), C.byref(p))
    if r < 0:
        _fail("bwt", r)
    return bytes(memoryview(raw)[:r]), p.value


def bwt_inverse(block: bytes, primary: int) -> bytes:
    ba, raw = _buf(len(block))
    r = _lib.bs_bwt_inverse(block, len(block), primary, C.addressof(raw))
    if r < 0:
        _fail("bwt", r)
    return bytes(memoryview(raw)[:r])


def mtf(data: bytes, inverse: bool) -> bytes:
    ba, raw = _buf(len(data))
    (_lib.bs_mtf_inverse if inverse else _lib.bs_mtf_forward)(data, len(data), C.addressof(raw))
    return bytes(memoryview(raw)[:len(data)])


def med(data: bytes, h: int, w: int, inverse: bool) -> bytes:
    ba, raw = _buf(len(data))
    r = _lib.bs_med(data, len(data), C.addressof(raw), h, w, int(inverse))
    if r < 0:
        _fail("med", r)
    return bytes(memoryview(raw)[:len(data)])


def mc_forward(data: bytes, f: int, c: int, h: int, w: int, bs: int, rng: int):
    nb = ((h + bs - 1) // bs) * ((w + bs - 1) // bs)
    mv_n = 2 * nb * (f - 1)
    ba, raw = _buf(len(data))
    mb, mraw = _buf(mv_n)
    r = _lib.bs_mc_forward(data, f, c, h, w, bs, rng, C.addressof(raw), C.addressof(mraw))
    if r < 0:
        _fail("mc", r)
    return bytes(memoryview(mraw)[:mv_n]), bytes(memoryview(raw)[:len(data)])


def mc_inverse(res: bytes, f: int, c: int, h: int, w: int, bs: int, mv: bytes) -> bytes:
    ba, raw = _buf(len(res))
    r = _lib.bs_mc_inverse(res, f, c, h, w, bs, mv, len(mv), C.addressof(raw))
    if r < 0:
        _fail("mc", r)
    return bytes(memoryview(raw)[:len(res)])
