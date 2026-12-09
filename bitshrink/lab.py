"""Laboratorul de comparare: ruleaza algoritmii pe acelasi esantion si intoarce,
pe langa cifrele finale, tot ce trebuie pentru animatii: curba marimii
comprimate de-a lungul fisierului si deciziile fiecarui algoritm pe primii octeti.

Fara logica de interfata: e folosit de serviciul web, de site si de teste.
"""
from __future__ import annotations

import base64
import os

import numpy as np

from . import demo, engine, registry
from .engine import Config, Source

KINDS = ["literal", "copiere", "repetitie", "fraza", "octet"]
MAX_SAMPLE = 2 * 1024 * 1024
POINTS = 120            # puncte pe curba cursei
VIEW = 1500             # octeti pentru redarea deciziilor


def demo_names() -> list[str]:
    return list(demo.DEMOS)


def _curve(segments, n: int, payload: int) -> list[int] | None:
    """Octeti comprimati dupa fiecare 1/POINTS din intrare (ultimul punct = marimea reala)."""
    if not segments or n == 0:
        return None
    ends = np.fromiter((s.start + s.length for s in segments), dtype=np.float64, count=len(segments))
    bits = np.fromiter((s.bits for s in segments), dtype=np.float64, count=len(segments))
    if ends[-1] < n * 0.999:          # urma nu acopera tot esantionul
        return None
    cum = np.cumsum(bits)
    xs = np.linspace(n / POINTS, n, POINTS)
    ys = np.interp(xs, np.concatenate(([0.0], ends)), np.concatenate(([0.0], cum)))
    scale = payload / ys[-1] if ys[-1] > 0 else 0.0
    return [int(round(v * scale)) for v in ys]


def run_lab(path: str | None = None, name: str | None = None, demo_name: str | None = None,
            algos: list[str] | None = None, sample: int = 256 * 1024, variants: bool = True, view: int = VIEW) -> dict:
    sample = max(1024, min(int(sample), MAX_SAMPLE))
    if demo_name:
        if demo_name not in demo.DEMOS:
            raise ValueError("Set demonstrativ necunoscut")
        src = demo.load_demo(demo_name)
        total = len(src.raw)
        meta = dict(src.meta)
        raw = src.raw
        if len(raw) > sample:
            raw = raw[:sample]
            meta = {"esantion": sample}          # forma nu mai corespunde unui esantion
        src = Source(raw, "file", meta if "shape" not in meta else {"shape": meta["shape"]}, src.name, total)
        if len(raw) < total:
            src.meta = {"esantion": sample}
    elif path:
        total = os.path.getsize(path)
        with open(path, "rb") as fh:
            raw = fh.read(sample)
        src = Source(raw, "file", {"esantion": sample} if total > len(raw) else {}, engine.safe_name(name or path), total)
    else:
        raise ValueError("Lipseste fisierul sau setul demonstrativ")
    n = len(src.raw)
    if n == 0:
        raise ValueError("Fisierul este gol")
    keys = [k for k in (algos or list(registry.ALGORITHMS)) if k in registry.ALGORITHMS]
    if not keys:
        raise ValueError("Niciun algoritm valid selectat")
    cfgs = [Config(k) for k in keys]
    if variants and "sca" in keys:
        cfgs.insert(keys.index("sca") + 1, Config("sca", {"mod": "rapid"}))
    rows = []
    for cfg in cfgs:
        a = registry.ALGORITHMS[cfg.algo]
        r = engine.run(src, cfg, allow_partial=True)             # timpi curati, cu verificare
        segments = None
        if not r.error:
            try:                                                 # a doua rulare, doar pentru urma deciziilor
                segments = engine.compress(src, cfg, trace_limit=n, allow_partial=True).segments
            except Exception:                                    # noqa: BLE001
                segments = None
        label = "SCA rapid" if cfg.algo == "sca" and cfg.params.get("mod") == "rapid" else r.label
        row = {"key": cfg.algo, "label": label, "family": a.family, "config": cfg.to_dict(),
               "error": r.error, "verified": bool(r.verified)}
        if not r.error:
            tc = r.t_compress + r.t_transform
            row.update({
                "bytes": r.payload_len, "percent": round(100 * r.payload_len / n, 3),
                "bits_per_byte": round(8 * r.payload_len / n, 4),
                "comp_s": round(tc, 4), "dec_s": round(r.t_decompress, 4),
                "comp_mbs": round(n / max(tc, 1e-6) / 1e6, 3), "dec_mbs": round(n / max(r.t_decompress, 1e-6) / 1e6, 3),
                "stats": {k: v for k, v in (r.stats or {}).items() if isinstance(v, (int, float, str))},
                "curve": _curve(segments, n, r.payload_len),
                "segs": [[s.start, s.length, KINDS.index(s.kind) if s.kind in KINDS else 0, round(float(s.bits), 2)]
                         for s in (segments or []) if s.start < view],
            })
        rows.append(row)
    return {
        "name": src.name, "total_bytes": total, "sample_bytes": n, "partial": n < total,
        "entropy0": round(engine.entropy0(src.raw), 4), "points": POINTS, "kinds": KINDS,
        "preview": base64.b64encode(src.raw[:view]).decode("ascii"), "rows": rows,
    }
