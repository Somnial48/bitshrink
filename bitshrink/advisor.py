"""Recomandarea automata: pentru fiecare fisier, MASOARA algoritmii potriviti pe
date reale si alege dupa obiectiv. Alegerea este o comparatie exhaustiva intre
candidatii rulati, fiecare verificat prin decomprimare."""
from __future__ import annotations

import os
import time

import numpy as np

from . import asistent, detect, engine, registry
from .engine import Config, Source

OBJECTIVES = {"maxim": "cea mai mica arhiva", "echilibrat": "marime aproape de minim, timp mult mai mic",
              "rapid": "cel mai scurt timp, cu o compresie decenta"}
WHOLE_LIMIT = 2 << 20
CHUNK = 512 << 10
HEADER_EST = 320
_TOLERANCE = {"maxim": 1.002, "echilibrat": 1.05, "rapid": 1.30}
SAMPLE_FRAMES = 6
SAMPLE_W, SAMPLE_H = 640, 480


def _have(cfgs: list[Config]) -> list[Config]:
    return [c for c in cfgs if c.algo in registry.ALGORITHMS and all(k in registry.TRANSFORMS for k, _ in c.chain)]


COMPRESSED_NOTE = ("Conținut deja comprimat: am măsurat doar stocarea și metodele care pot găsi repetări "
                   "(LZ-aritmetic, SCA); celelalte doar ar fi mărit fișierul, mai încet.")


def _cheie(c: Config) -> str:
    """Cheia de candidat a asistentului (ca as_cheie din bs_advisor.c)."""
    return "bwt-mtf-arith" if [k for k, _ in c.chain] == ["bwt", "mtf"] else c.algo


def byte_candidates(p: detect.Profile) -> list[Config]:
    bm = [("bwt", {}), ("mtf", {})]
    if p.compressed:                                    # JPEG, MP4, ZIP...: modelele statistice nu mai castiga nimic
        out = [Config("store"), Config("lz-arith"), Config("sca")]
    else:
        out = [Config("store"), Config("rle-opt"), Config("arith"), Config("lzw-fp"), Config("lz77-opt"),
               Config("arith", {}, bm), Config("lz-arith"), Config("cm-mix"), Config("sca")]
    if p.name.lower().endswith(".tar"):                 # folder impachetat: antetele tar separate (ca in bs_advisor.c)
        out.append(Config("sca", {}, [("tar-split", {})]))
    if p.stride > 1 and not p.compressed:
        ds = [("delta-stride", {"stride": p.stride})]
        out += [Config("arith", {}, ds), Config("lz-arith", {}, ds), Config("cm-mix", {"stride": p.stride}),
                Config("sca", {"stride": p.stride})]
        if p.stride <= 16:
            out.append(Config("cm-mix", {}, ds))
    return _have(out)


def pixel_candidates(kind: str, channels: int) -> list[Config]:
    if kind == "video":
        d, mc = [("video-delta", {})], [("video-mc", {})]
        out = [Config("store"), Config("rle-opt", {}, d), Config("arith", {}, d), Config("lz-arith", {}, d),
               Config("lz-arith", {}, mc), Config("cm-mix", {}, d), Config("cm-mix", {}, mc),
               Config("sca", {"mod": "rapid"}), Config("sca", {"mod": "rapid"}, d)]
    else:
        med = [("pred-med", {})]
        cm = [("color-sub", {})] + med
        out = [Config("store"), Config("rle-opt"), Config("rle-opt", {}, med), Config("arith", {}, med),
               Config("lz-arith", {}, med), Config("lz-arith"), Config("cm-mix"), Config("cm-mix", {}, med),
               Config("sca"), Config("sca", {}, med)]
        if channels >= 3:
            out += [Config("arith", {}, cm), Config("cm-mix", {}, [("color-sub", {})]), Config("cm-mix", {}, cm)]
    return _have(out)


def _chunks(path: str, size: int) -> list[bytes]:
    """Tot fisierul pana la 2 MiB (estimari exacte); altfel 3 bucati de 512 KiB."""
    with open(path, "rb") as fh:
        if size <= WHOLE_LIMIT:
            return [fh.read()]
        out = []
        for off in (0, size // 2 - CHUNK // 2, size - CHUNK):
            fh.seek(off)
            out.append(fh.read(CHUNK))
        return out


def _crop(src: Source) -> Source:
    """Un decupaj central pastreaza structura 2D la un cost de masurare mic."""
    shape = list(src.meta["shape"])
    h, w = shape[-2:]
    nh, nw = min(h, SAMPLE_H), min(w, SAMPLE_W)
    if (nh, nw) == (h, w):
        return src
    y, x = (h - nh) // 2, (w - nw) // 2
    a = np.frombuffer(src.raw, dtype=np.uint8).reshape(shape)
    a = a[..., y:y + nh, x:x + nw]
    meta = {**src.meta, "shape": list(a.shape)}
    return Source(np.ascontiguousarray(a).tobytes(), src.kind, meta, src.name, len(src.raw))


def _measure(cfgs, sources: list[Source], total: int, budget: float):
    """Ruleaza candidatii in ordinea data, cat timp permite bugetul."""
    t0 = time.perf_counter()
    rows, skipped = [], []
    sample = sum(len(s.raw) for s in sources) or 1
    for cfg in cfgs:
        if time.perf_counter() - t0 > budget and cfg.algo != "store":
            skipped.append(cfg.label)
            continue
        pay, tc, td, ok, err, label = 0, 0.0, 0.0, True, None, cfg.label
        for s in sources:
            r = engine.run(s, cfg, allow_partial=True)
            if r.error or not r.verified:
                err = r.error or "verificare esuata"
                break
            pay += r.payload_len
            tc += r.t_compress + r.t_transform
            td += r.t_decompress
        if err:
            rows.append({"label": label, "config": cfg.to_dict(), "error": err})
            continue
        rows.append({
            "label": label, "config": cfg.to_dict(),
            "est_bytes": int(pay / sample * total) + HEADER_EST,
            "comp_mbs": round(sample / max(tc, 1e-6) / 1e6, 2), "dec_mbs": round(sample / max(td, 1e-6) / 1e6, 2),
            "est_comp_s": round(tc / sample * total, 2), "est_dec_s": round(td / sample * total, 2), "verified": ok,
        })
    return rows, skipped


def choose(rows: list[dict], size: int, objective: str):
    """Indicele recomandat. Sub 1% castig, stocarea este raspunsul onest."""
    ok = [r for r in rows if "error" not in r]
    if not ok:
        return None
    ok.sort(key=lambda r: r["est_bytes"])
    best = ok[0]["est_bytes"]
    if best >= size * 0.99 and size > 0:
        return next((r for r in ok if r["config"]["algo"] == "store"), ok[0])
    pool = [r for r in ok if r["est_bytes"] <= best * _TOLERANCE[objective] and r["config"]["algo"] != "store"]
    return min(pool, key=lambda r: (r["est_comp_s"], r["est_bytes"]))


def _reason(p: detect.Profile, pick: dict, rows: list[dict], size: int, objective: str, fidelity: str) -> str:
    pct = 100 * pick["est_bytes"] / max(size, 1)
    if pick["config"]["algo"] == "store":
        why = "formatul este deja comprimat" if p.compressed else "datele au entropie mare"
        return (f"{p.label}: {why}, iar niciun algoritm nu câștigă peste 1%. Recomand stocarea cu verificare de "
                "integritate; o compresie suplimentară ar costa timp pe degeaba.")
    runner = sorted((r for r in rows if "error" not in r and r is not pick), key=lambda r: r["est_bytes"])
    extra = ""
    if runner:
        extra = f" Următorul candidat: {runner[0]['label']} ({100 * runner[0]['est_bytes'] / max(size, 1):.1f}%)."
    mode = "se restaurează fișierul identic octet cu octet" if fidelity == "octeti" else \
        "se restaurează pixelii identici, nu fișierul original"
    return f"{p.label}: {pick['label']} a ieșit la ~{pct:.1f}% din original, pentru obiectivul „{objective}”; {mode}.{extra}"


def analyze(path: str, name: str | None = None, objective: str = "echilibrat", fidelity: str = "octeti",
            budget: float = 20.0) -> dict:
    if objective not in OBJECTIVES:
        raise ValueError(f"Obiectiv necunoscut: {objective}")
    if fidelity not in ("octeti", "pixeli"):
        raise ValueError(f"Fidelitate necunoscuta: {fidelity}")
    name = engine.safe_name(name or path)
    p = detect.inspect_file(path, name)
    size = p.size
    notes = []
    result = None
    if fidelity == "pixeli":
        if not p.media_kind:
            notes.append("Acest fișier nu are mod pixeli; analiza s-a făcut pe octeți.")
            fidelity = "octeti"
        else:
            result = _pixel_eval(path, name, p, budget)
            if result is None:
                notes.append("Fișierul nu poate fi reprezentat exact în modul pixeli; analiza s-a făcut pe octeți.")
                fidelity = "octeti"
    if fidelity == "octeti":
        cands = byte_candidates(p)
        if objective == "maxim" and not p.compressed and "sca" in registry.ALGORITHMS:
            cands.append(Config("sca", {"versiune": 4}))   # mai lent, putin mai mic (ca in bs_advisor.c)
        nota_asistent = None
        if not p.compressed and size > asistent.MIC and asistent.DATE:   # fisier mare: doar ce castiga la vecini
            t = asistent.trasaturi(asistent.proba(path, size), size, p.stride)
            keep = set(asistent.lista_scurta(t, 3 if objective == "maxim" else 2)) | {"store"}
            cands = [c for c in cands if _cheie(c) in keep]
            nota_asistent = (f"Asistentul (învățat din {len(asistent.DATE)} fișiere măsurate) a ales să măsoare doar: "
                             + ", ".join(c.label for c in cands if c.algo != "store")
                             + "; celelalte metode nu câștigă pe fișiere asemănătoare.")
        chunks = _chunks(path, size)
        srcs = [Source(c, "file", {}, name, len(c)) for c in chunks]
        rows, skipped = _measure(cands, srcs, size, budget)
        if p.compressed:
            notes.append(COMPRESSED_NOTE)
        if nota_asistent:
            notes.append(nota_asistent)
        result = (rows, skipped, size, sum(len(c) for c in chunks) >= size, size)
    rows, skipped, total, exact, ref_size = result
    pick = choose(rows, ref_size, objective)
    if skipped:
        notes.append("Nu au mai încăput în bugetul de analiză: " + ", ".join(skipped) + ".")
    ranking = sorted(rows, key=lambda r: r.get("est_bytes", 1 << 62))
    for r in ranking:
        if "est_bytes" in r:
            r["percent"] = round(100 * r["est_bytes"] / max(ref_size, 1), 2)
    out = {
        "profile": p.to_dict(), "objective": objective, "fidelity": fidelity, "exact": bool(exact),
        "raw_bytes": total, "ranking": ranking, "recommended": pick, "notes": notes,
        "reason": _reason(p, pick, rows, ref_size, objective, fidelity) if pick else "Niciun algoritm nu a reușit.",
        "pixel_hint": None,
    }
    if fidelity == "octeti" and p.media_kind:
        hint = _pixel_eval(path, name, p, min(budget / 3, 6.0))
        if hint:
            hp = choose(hint[0], hint[4], "maxim")
            if hp and hp["config"]["algo"] != "store":
                out["pixel_hint"] = {"label": hp["label"], "percent": round(100 * hp["est_bytes"] / max(size, 1), 2),
                                     "smaller": hp["est_bytes"] < (pick or {}).get("est_bytes", size)}
    return out


def _pixel_eval(path, name, p, budget):
    try:
        limit = SAMPLE_FRAMES if p.media_kind == "video" else None
        src = engine.load_source(path, name=name, kind=p.media_kind, max_frames=limit)
    except (ValueError, OSError):
        return None
    if src.kind != p.media_kind:
        return None
    total = len(src.raw)
    if p.media_kind == "video":
        total = _video_raw_size(path, src)
    small = _crop(src)
    rows, skipped = _measure(pixel_candidates(p.media_kind, small.meta["shape"][-3]), [small], total, budget)
    return rows, skipped, total, small is src and not src.partial, p.size


def _video_raw_size(path: str, src: Source) -> int:
    import cv2
    cap = cv2.VideoCapture(path)
    n = int(cap.get(cv2.CAP_PROP_FRAME_COUNT) or 0)
    cap.release()
    f, c, h, w = src.meta["shape"]
    return max(n, f) * c * h * w


def load_for(path: str, name: str, fidelity: str) -> Source:
    """Sursa COMPLETA pentru arhivare, conform fidelitatii alese."""
    if fidelity == "pixeli":
        kind = detect.inspect_file(path, name).media_kind
        if kind:
            return engine.load_source(path, name=name, kind=kind)
    return engine.load_source(path, name=name, kind="file")
