"""Urma „bit cu bit” a codorului aritmetic, pentru animatia din aplicatie.

Ruleaza EXACT acelasi codor binar ca algoritmul `arith` (range coder ca in LZMA, model de
context de ordin 0/1/2) pe primii octeti ai unui fisier si inregistreaza, pentru fiecare bit:
probabilitatea prezisa, bitul real, costul (-log2 p), intervalul [low, low + range) dupa
codare si cati octeti de iesire existau in acel moment. Testele verifica faptul ca octetii
produsi aici sunt identici cu cei ai algoritmului `arith`, deci animatia nu este o simulare
aproximativa, ci codorul real.

Fara logica de interfata: rezultatul e un dictionar JSON pentru /api/bittrace si /api/local/trace.
"""
from __future__ import annotations

import base64
import math

from . import engine, registry
from .algorithms.arith import _ctx_fn

LIMIT = 1024                    # octeti animati, implicit
MAX_LIMIT = 4096
_TOP = 1 << 24
KINDS = ["literal", "copiere", "repetitie", "fraza", "octet"]


def trace(data: bytes, order: int = 1, shift: int = 5, ctx_bits: int = 12, prec_bits: int = 15,
          limit: int = LIMIT) -> dict:
    """Codeaza data[:limit] si intoarce urma completa, bit cu bit."""
    if order not in (0, 1, 2):
        raise ValueError("Ordinul modelului trebuie sa fie 0, 1 sau 2")
    limit = max(1, min(int(limit), MAX_LIMIT))
    data = bytes(data[:limit])
    nctx, ctxf = _ctx_fn(order, ctx_bits)
    one = 1 << prec_bits
    probs = [one >> 1] * (nctx * 256)
    out = bytearray()
    low, rng, cache, cache_size = 0, 0xFFFFFFFF, 0, 1
    p1 = p2 = 0
    # o intrare pe bit: probabilitatea lui 0, bitul, intervalul dupa codare, iesirea si deplasarile
    p0s, bits, lows, rngs, outs, shifts = [], [], [], [], [], []
    ctxs, costs = [], []                                   # o intrare pe octet

    def shift_low():
        nonlocal low, cache, cache_size
        if low < 0xFF000000 or low > 0xFFFFFFFF:
            carry, temp = low >> 32, cache
            while True:
                out.append((temp + carry) & 0xFF)
                temp = 0xFF
                cache_size -= 1
                if cache_size == 0:
                    break
            cache = (low >> 24) & 0xFF
        cache_size += 1
        low = (low & 0x00FFFFFF) << 8

    for byte in data:
        ctx = ctxf(p1, p2)
        base = ctx << 8
        node = 1
        cost = 0.0
        for k in range(7, -1, -1):
            bit = (byte >> k) & 1
            idx = base | node
            p = probs[idx]
            bound = (rng >> prec_bits) * p
            p0s.append(p)
            bits.append(bit)
            if bit == 0:
                cost -= math.log2(p / one)
                rng = bound
                probs[idx] = p + ((one - p) >> shift)
            else:
                cost -= math.log2((one - p) / one)
                low += bound
                rng -= bound
                probs[idx] = p - (p >> shift)
            node = (node << 1) | bit
            n = 0
            while rng < _TOP:
                rng = (rng << 8) & 0xFFFFFFFF
                shift_low()
                n += 1
            lows.append(low)
            rngs.append(rng)
            outs.append(len(out))
            shifts.append(n)
        ctxs.append(ctx if order else -1)
        costs.append(round(cost, 4))
        p2, p1 = p1, byte
    body = len(out)
    for _ in range(5):                                     # golirea finala, ca in `arith`
        shift_low()
    return {
        "order": order, "prec_bits": prec_bits, "shift": shift, "n": len(data),
        "input": base64.b64encode(data).decode("ascii"),
        "output": base64.b64encode(bytes(out)).decode("ascii"), "body_bytes": body,
        "bits": {"p0": p0s, "bit": bits, "low": lows, "range": rngs, "out": outs, "shift": shifts},
        "bytes": {"ctx": ctxs, "cost": costs},
        "total_bits": round(sum(costs), 3),
    }


def decisions(data: bytes, limit: int = LIMIT) -> dict | None:
    """Deciziile celui mai bun algoritm disponibil pe aceiasi octeti (SCA daca exista nucleul C)."""
    data = bytes(data[:max(1, min(int(limit), MAX_LIMIT))])
    for key in ("sca", "cm-mix", "lz77-opt"):
        if key not in registry.ALGORITHMS:
            continue
        try:
            src = engine.Source(data, "file", {}, "urma", len(data))
            r = engine.compress(src, engine.Config(key), trace_limit=len(data), allow_partial=True)
        except Exception:                                   # noqa: BLE001
            continue
        if not r.segments:
            continue
        a = registry.ALGORITHMS[key]
        return {"key": key, "label": a.name, "kinds": KINDS, "payload_bytes": r.payload_len,
                "segs": [[s.start, s.length, KINDS.index(s.kind) if s.kind in KINDS else 0, round(float(s.bits), 3)]
                         for s in r.segments]}
    return None


def build(data: bytes, name: str, order: int = 1, limit: int = LIMIT) -> dict:
    """Tot ce are nevoie vizualizarea: urma codorului si deciziile algoritmului echipei."""
    if not data:
        raise ValueError("Fisierul este gol")
    out = trace(data, order=order, limit=limit)
    out["name"] = name
    out["decisions"] = decisions(data, limit)
    return out
