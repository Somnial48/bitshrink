"""Transformata Burrows-Wheeler (BWT) si Move-To-Front (MTF).

BWT permuta blocul astfel incat caracterele cu context asemanator ajung
alaturi (ex. dupa "th" vine aproape mereu "e"). Nu comprima singura, dar
pregateste datele: BWT -> MTF -> Aritmetic (ordin 0) este schema din bzip2,
aici fara Huffman.

Implementare: tablou de sufixe prin dublarea prefixelor (numpy), O(n log^2 n).
"""
import numpy as np

from .. import native
from ..registry import Param, Transform, register_transform


def suffix_array(b: np.ndarray) -> np.ndarray:
    n = len(b)
    rank = b.astype(np.int64)
    sa = np.arange(n)
    k = 1
    while True:
        r2 = np.full(n, -1, dtype=np.int64)
        if k < n:
            r2[:n - k] = rank[k:]
        sa = np.lexsort((r2, rank))
        a, c = rank[sa], r2[sa]
        diff = np.empty(n, dtype=bool)
        diff[0] = True
        diff[1:] = (a[1:] != a[:-1]) | (c[1:] != c[:-1])
        new = np.empty(n, dtype=np.int64)
        new[sa] = np.cumsum(diff) - 1
        rank = new
        if rank.max() == n - 1 or k >= n:
            return sa
        k *= 2


def bwt_block(block: bytes):
    """Returneaza (ultima coloana fara '$', indexul randului cu '$')."""
    n = len(block)
    b = np.frombuffer(block, dtype=np.uint8)
    sa = suffix_array(b)
    # randurile sortate ale lui s$: randul 0 = "$", apoi sufixele in ordinea sa
    prev_idx = sa - 1                       # caracterul dinaintea fiecarui sufix
    primary = int(np.nonzero(sa == 0)[0][0]) + 1
    last = np.empty(n, dtype=np.uint8)
    last[0] = b[n - 1]                      # randul 0 ("$") e precedat de ultimul caracter
    rest = np.delete(prev_idx, primary - 1)  # fara randul sufixului 0 (precedat de "$")
    last[1:] = b[rest]
    return last.tobytes(), primary


def ibwt_block(last: bytes, primary: int) -> bytes:
    n = len(last)
    sym = np.empty(n + 1, dtype=np.int32)
    L = np.frombuffer(last, dtype=np.uint8).astype(np.int32)
    sym[:primary] = L[:primary]
    sym[primary] = -1                       # "$" cel mai mic
    sym[primary + 1:] = L[primary:]
    order = np.argsort(sym, kind="stable")
    lf = np.empty(n + 1, dtype=np.int64)
    lf[order] = np.arange(n + 1)
    lf_l, sym_l = lf.tolist(), sym.tolist()
    out = bytearray(n)
    row = 0
    for t in range(n - 1, -1, -1):
        out[t] = sym_l[row]
        row = lf_l[row]
    return bytes(out)


@register_transform
class BWT(Transform):
    key = "bwt"
    short = "BWT"
    name = "Burrows-Wheeler (BWT)"
    kinds = {"file", "image", "video"}
    description = "Grupeaza caracterele cu context similar; se combina cu MTF + codare aritmetica."
    params = {"block_kb": Param(1024, "Bloc (KB)", "Dimensiunea blocului sortat.", min=16, max=8192, step=16)}

    def forward(self, data, meta, params):
        bs = params["block_kb"] * 1024
        out, prim = bytearray(), []
        for s in range(0, len(data), bs):
            l, p = native.bwt_forward(data[s:s + bs]) if native.available() else bwt_block(data[s:s + bs])
            out += l
            prim.append(p)
        return bytes(out), {"primaries": prim}

    def inverse(self, data, meta, params, info):
        bs = params["block_kb"] * 1024
        out = bytearray()
        prim = info["primaries"]
        if len(prim) != (len(data) + bs - 1) // bs or not all(isinstance(p, int) and 1 <= p <= bs for p in prim):
            raise ValueError("BWT: indecsi invalizi (date corupte)")
        for k, s in enumerate(range(0, len(data), bs)):
            block = data[s:s + bs]
            if prim[k] > len(block):
                raise ValueError("BWT: index in afara blocului")
            out += native.bwt_inverse(block, prim[k]) if native.available() else ibwt_block(block, prim[k])
        return bytes(out)


@register_transform
class MTF(Transform):
    key = "mtf"
    short = "MTF"
    name = "Move-To-Front (MTF)"
    kinds = {"file", "image", "video"}
    description = "Inlocuieste fiecare octet cu pozitia lui intr-o lista recenta; dupa BWT apar multe valori mici."
    params = {}

    def forward(self, data, meta, params):
        if native.available():
            return native.mtf(data, False), {}
        table = list(range(256))
        out = bytearray(len(data))
        for i, c in enumerate(data):
            k = table.index(c)
            out[i] = k
            if k:
                del table[k]
                table.insert(0, c)
        return bytes(out), {}

    def inverse(self, data, meta, params, info):
        if native.available():
            return native.mtf(data, True)
        table = list(range(256))
        out = bytearray(len(data))
        for i, k in enumerate(data):
            c = table[k]
            out[i] = c
            if k:
                del table[k]
                table.insert(0, c)
        return bytes(out)
