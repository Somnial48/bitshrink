"""Motorul BitShrink: incarcare, lanturi de transformari, comprimare,
format de arhiva, verificare si comparare. Nu depinde de interfata.

Formatul arhivei .bshk (v3):
    4 octeti  b"BSHK"
    1 octet   versiune (3)
    1 octet   indicatori (bit 0: arhiva protejata cu parola)
    4 octeti  lungimea antetului JSON (big-endian)
    antet JSON: tip, metadate, fidelitate, lungime + SHA-256 date originale,
                lungimea fluxului decodat, algoritm {key, params},
                lant [{key, params, info}, ...]
    flux      datele comprimate
    32 octeti eticheta peste TOT ce e inainte: SHA-256 sau, cu parola, HMAC-SHA-256

SHA-256 detecteaza coruperea. Numai HMAC-ul (cu parola) dovedeste si ca arhiva
nu a fost modificata de cineva care nu cunoaste parola.

Se citesc in continuare si arhivele v2. Algoritmii si transformarile sunt
identificati prin CHEIE (text), deci orice plugin nou merge fara schimbarea formatului.
"""
from __future__ import annotations

import hashlib
import hmac
import json
import os
import re
import secrets
import struct
import time
import zipfile
from dataclasses import dataclass, field

import numpy as np

from . import media, registry
from .registry import ALGORITHMS, TRANSFORMS, resolve_params

MAGIC = b"BSHK"
VERSION = 3
MAX_OUTPUT = 2 * 1024 ** 3          # limita contra "bombelor de decomprimare"
FLAG_KEYED = 1
TAG_LEN = 32
_V3_PREFIX = 10

registry.discover()


class ArchiveError(ValueError):
    """Arhiva este corupta, malitioasa sau nu poate fi deschisa."""


class IncompleteSource(ValueError):
    """Sursa este doar un esantion: nu poate deveni o arhiva a fisierului."""


def safe_name(name) -> str:
    """Numele vine din arhive sau de pe internet: pastram doar ultima componenta."""
    name = os.path.basename(str(name or "").replace("\\", "/").rstrip("/"))
    name = re.sub(r"[\x00-\x1f\x7f<>:\"|?*]", "_", name).strip(" .")
    return name[:200] or "fisier"


# ------------------------------------------------------------ sursa de date
@dataclass
class Source:
    raw: bytes
    kind: str                       # "file" | "image" | "video"
    meta: dict
    name: str
    source_bytes: int

    @property
    def sha256(self) -> str:
        return hashlib.sha256(self.raw).hexdigest()

    @property
    def partial(self) -> bool:
        return bool(self.meta.get("esantion") or self.meta.get("cadre_partiale"))

    @property
    def fidelity(self) -> str:
        return "octeti" if self.kind == "file" else "pixeli"


def load_source(path: str, name: str | None = None, kind: str = "auto",
                max_frames: int | None = None, limit: int | None = None) -> Source:
    """Incarca o sursa. kind="file" pastreaza octetii exacti ai fisierului.
    La kind="auto", imaginile care nu pot fi reprezentate exact trec pe octeti."""
    name = safe_name(name or path)
    requested = kind
    if kind == "auto":
        kind = media.detect_kind(name)
    note = None
    try:
        if kind == "image":
            raw, meta = media.load_image(path)
            return Source(raw, kind, meta, name, os.path.getsize(path))
        if kind == "video":
            raw, meta = media.load_video(path, max_frames)
            return Source(raw, kind, meta, name, os.path.getsize(path))
    except (media.NotRepresentable, RuntimeError, OSError) as e:
        if requested != "auto":
            raise ValueError(str(e)) from e
        note = str(e)
    except Exception as e:                                    # noqa: BLE001  (fisier cu extensie inselatoare)
        if requested != "auto":
            raise ValueError(f"Nu pot decoda fisierul: {e}") from e
        note = f"Nu pot decoda fisierul ca media: {e}"
    with open(path, "rb") as fh:
        raw = fh.read(limit + 1) if limit else fh.read()
    meta = {}
    if note:
        meta["nota"] = note
    if limit and len(raw) > limit:
        raw = raw[:limit]
        meta["esantion"] = limit
    return Source(raw, "file", meta, name, os.path.getsize(path))


def source_from_bytes(data: bytes, name: str) -> Source:
    return Source(data, "file", {}, safe_name(name), len(data))


# ------------------------------------------------------------ configuratie
@dataclass
class Config:
    algo: str
    params: dict = field(default_factory=dict)
    chain: list = field(default_factory=list)       # [(cheie, params), ...]

    def resolved(self, meta: dict | None = None):
        a = ALGORITHMS.get(self.algo)
        if a is None:
            raise ValueError(f"Algoritm necunoscut / plugin lipsa: {self.algo}")
        keys = [k for k, _ in self.chain]
        ap = resolve_params(a.params, {**a.tuned_for(keys, meta or {}), **self.params})
        ch = []
        for key, p in self.chain:
            t = TRANSFORMS.get(key)
            if t is None:
                raise ValueError(f"Transformare necunoscuta / plugin lipsa: {key}")
            ch.append((key, resolve_params(t.params, p)))
        return a, ap, ch

    @property
    def label(self) -> str:
        a = ALGORITHMS.get(self.algo)
        name = a.name if a else self.algo
        if self.params:
            diff = {k: v for k, v in self.params.items() if a and k in a.params and a.params[k].default != v}
            if diff:
                name += "(" + ", ".join(f"{k}={v}" for k, v in diff.items()) + ")"
        if not self.chain:
            return name
        parts = []
        for k, p in self.chain:
            t = TRANSFORMS.get(k)
            s = (t.short or t.name) if t else k
            if p:
                s += "(" + ", ".join(f"{a2}={b2}" for a2, b2 in p.items()) + ")"
            parts.append(s)
        return " → ".join(parts) + " → " + name

    def to_dict(self):
        return {"algo": self.algo, "params": self.params, "chain": [[k, p] for k, p in self.chain]}

    @classmethod
    def from_dict(cls, d: dict) -> "Config":
        return cls(str(d["algo"]), dict(d.get("params") or {}), [(str(k), dict(p or {})) for k, p in d.get("chain") or []])


# ------------------------------------------------------------ rezultate
@dataclass
class RunResult:
    config: Config
    label: str
    archive: bytes = b""
    raw_len: int = 0
    payload_len: int = 0
    t_transform: float = 0.0
    t_compress: float = 0.0
    t_decompress: float = 0.0
    verified: bool = False
    stats: dict = field(default_factory=dict)
    segments: list | None = None
    trace_data: bytes | None = None          # primii octeti ai datelor dupa transformari
    transformed_h0: float = 0.0
    error: str | None = None

    @property
    def archive_len(self) -> int:
        return len(self.archive)

    # Dimensiunile includ antetul si eticheta: exact ce se scrie pe disc.
    @property
    def percent(self) -> float:
        return 100.0 * self.archive_len / self.raw_len if self.raw_len else 0.0

    @property
    def ratio(self) -> float:
        return self.raw_len / self.archive_len if self.archive_len else 0.0

    @property
    def bits_per_byte(self) -> float:
        return 8.0 * self.archive_len / self.raw_len if self.raw_len else 0.0

    @property
    def speed_comp(self) -> float:
        t = self.t_compress + self.t_transform
        return self.raw_len / t / 1e6 if t > 0 else 0.0

    @property
    def speed_decomp(self) -> float:
        return self.raw_len / self.t_decompress / 1e6 if self.t_decompress > 0 else 0.0


def entropy0(data: bytes) -> float:
    n = len(data)
    if not n:
        return 0.0
    c = np.bincount(np.frombuffer(data, dtype=np.uint8), minlength=256)
    c = c[c > 0] / n
    return float(-(c * np.log2(c)).sum()) + 0.0


# ------------------------------------------------------------ arhiva
def _kdf(password: str, salt: bytes) -> bytes:
    return hashlib.scrypt(password.encode("utf-8"), salt=salt, n=2 ** 14, r=8, p=1, dklen=32, maxmem=64 * 1024 * 1024)


def _tag(body: bytes, key: bytes | None) -> bytes:
    return hmac.new(key, body, hashlib.sha256).digest() if key else hashlib.sha256(body).digest()


def _apply_chain(raw: bytes, kind: str, meta: dict, chain):
    data, infos = raw, []
    for key, params in chain:
        t = TRANSFORMS[key]
        if kind not in t.kinds:
            raise ValueError(f"Transformarea '{t.name}' nu se aplica pe tipul '{kind}'")
        data, info = t.forward(data, meta, params)
        infos.append(info)
    return data, infos


def compress(src: Source, cfg: Config, trace_limit: int = 0, password: str | None = None,
             allow_partial: bool = False) -> RunResult:
    """Comprima o sursa. Un esantion nu devine arhiva decat la analiza (allow_partial)."""
    if src.partial and not allow_partial:
        raise IncompleteSource("Sursa este doar un esantion; arhiva ar pierde restul fisierului. "
                               "Incarcati fisierul complet.")
    res = RunResult(cfg, cfg.label, raw_len=len(src.raw))
    algo, ap, chain = cfg.resolved(src.meta)
    t0 = time.perf_counter()
    data, infos = _apply_chain(src.raw, src.kind, src.meta, chain)
    res.t_transform = time.perf_counter() - t0
    if trace_limit:
        res.transformed_h0 = entropy0(data[:1 << 20])
        res.trace_data = data[:trace_limit]
    t0 = time.perf_counter()
    cr = algo.compress(data, ap, trace_limit)
    res.t_compress = time.perf_counter() - t0
    header = {
        "format": "bitshrink", "v": VERSION, "kind": src.kind, "name": safe_name(src.name),
        "meta": src.meta, "raw_len": len(src.raw), "sha256": src.sha256, "fidelity": src.fidelity,
        "payload_raw_len": len(data),
        "algo": {"key": cfg.algo, "params": ap},
        "chain": [{"key": k, "params": p, "info": inf} for (k, p), inf in zip(chain, infos)],
    }
    key = None
    if password:
        salt = secrets.token_bytes(16)
        header["auth"] = {"kdf": "scrypt", "salt": salt.hex()}
        key = _kdf(password, salt)
    hj = json.dumps(compact_header(header), ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    body = MAGIC + bytes([VERSION, FLAG_KEYED if key else 0]) + struct.pack(">I", len(hj)) + hj + cr.data
    res.archive = body + _tag(body, key)
    res.payload_len = len(cr.data)
    res.stats = cr.stats
    res.segments = cr.segments
    return res


# Campurile cu valoarea implicita nu se mai scriu (arhiva mica ramane mica); la citire se completeaza la loc,
# asa ca arhivele vechi, cu toate campurile, se citesc exact ca inainte. La fel in native/lib/bs_archive.c.
def compact_header(h: dict) -> dict:
    h = dict(h)
    for k, default in (("kind", "file"), ("meta", {}), ("fidelity", "octeti"), ("chain", [])):
        if h.get(k) == default:
            del h[k]
    if h.get("payload_raw_len") == h.get("raw_len"):
        del h["payload_raw_len"]
    if isinstance(h.get("algo"), dict) and h["algo"].get("params") == {}:
        h["algo"] = {"key": h["algo"]["key"]}
    return h


def header_defaults(h):
    if isinstance(h, dict):
        h.setdefault("kind", "file")
        h.setdefault("meta", {})
        h.setdefault("chain", [])
        h.setdefault("fidelity", "octeti" if h["kind"] == "file" else "pixeli")
        if "raw_len" in h:
            h.setdefault("payload_raw_len", h["raw_len"])
        if isinstance(h.get("algo"), dict):
            h["algo"].setdefault("params", {})
    return h


def read_header(blob: bytes) -> tuple[dict, bytes]:
    """Antetul si fluxul, fara verificarea etichetei."""
    if len(blob) < 9 or blob[:4] != MAGIC:
        raise ArchiveError("Nu este o arhiva BitShrink (semnatura gresita)")
    ver = blob[4]
    if ver == 2:
        start, end = 9, len(blob)
        hlen = struct.unpack(">I", blob[5:9])[0]
    elif ver == 3:
        if len(blob) < _V3_PREFIX + TAG_LEN:
            raise ArchiveError("Arhiva trunchiata")
        start, end = _V3_PREFIX, len(blob) - TAG_LEN
        hlen = struct.unpack(">I", blob[6:10])[0]
    else:
        raise ArchiveError(f"Versiune de arhiva nesuportata: {ver}")
    if start + hlen > end:
        raise ArchiveError("Antet trunchiat")
    try:
        header = header_defaults(json.loads(blob[start:start + hlen].decode("utf-8")))
    except (UnicodeDecodeError, ValueError, RecursionError) as e:
        raise ArchiveError("Antet JSON invalid") from e
    return header, blob[start + hlen:end]


def _validate_header(h) -> None:
    """Antetul este date nesigure: formele si limitele se verifica inainte de folosire."""
    ok = (isinstance(h, dict) and isinstance(h.get("algo"), dict) and isinstance(h["algo"].get("key"), str)
          and isinstance(h["algo"].get("params", {}), dict)
          and type(h.get("raw_len")) is int and h["raw_len"] >= 0
          and isinstance(h.get("sha256"), str) and isinstance(h.get("meta", {}), dict)
          and h.get("kind") in ("file", "image", "video")
          and isinstance(h.get("chain"), list) and len(h["chain"]) <= 16)
    if not ok:
        raise ArchiveError("Antet invalid (campuri lipsa sau gresite)")
    for s in h["chain"]:
        if not (isinstance(s, dict) and isinstance(s.get("key"), str) and isinstance(s.get("params", {}), dict)
                and isinstance(s.get("info", {}), dict)):
            raise ArchiveError("Antet invalid (lant de transformari)")
    shape = h["meta"].get("shape")
    if shape is not None:
        if not (isinstance(shape, list) and 3 <= len(shape) <= 4 and all(type(x) is int and x > 0 for x in shape)):
            raise ArchiveError("Antet invalid (dimensiuni media)")
        if h["kind"] == "image" and shape[0] not in (1, 3, 4):
            raise ArchiveError("Antet invalid (numar de canale)")
        if int(np.prod(np.array(shape, dtype=object))) != h["raw_len"]:
            raise ArchiveError("Antet invalid (dimensiunile nu corespund datelor)")
    elif h["kind"] != "file":
        raise ArchiveError("Antet invalid (lipsesc dimensiunile)")


def _check_tag(blob: bytes, header: dict, password: str | None) -> None:
    if blob[4] != 3:
        return
    keyed = bool(blob[5] & FLAG_KEYED)
    if keyed and not password:
        raise ArchiveError("Arhiva este protejata cu parola")
    key = None
    if keyed:
        auth = header.get("auth")
        try:
            salt = bytes.fromhex(auth["salt"])
        except (TypeError, KeyError, ValueError) as e:
            raise ArchiveError("Date de autentificare invalide") from e
        if not 8 <= len(salt) <= 64:
            raise ArchiveError("Date de autentificare invalide")
        key = _kdf(password, salt)
    if not hmac.compare_digest(_tag(blob[:-TAG_LEN], key), blob[-TAG_LEN:]):
        raise ArchiveError("Parola gresita sau arhiva modificata" if keyed else "Arhiva corupta (eticheta nu corespunde)")


def decompress(blob: bytes, max_output: int = MAX_OUTPUT, password: str | None = None):
    """Returneaza (Source restaurata, antet, durata). Orice arhiva invalida da ArchiveError."""
    try:
        return _decompress(blob, max_output, password)
    except ArchiveError:
        raise
    except (ValueError, KeyError, TypeError, IndexError, AttributeError, OverflowError, MemoryError) as e:
        raise ArchiveError(f"Arhiva invalida: {e}") from e


def _decompress(blob, max_output, password):
    header, payload = read_header(blob)
    _validate_header(header)
    _check_tag(blob, header, password)
    n = header["raw_len"]
    decoded = header.get("payload_raw_len", n)
    if type(decoded) is not int or decoded < 0:
        raise ArchiveError("Antet invalid (lungimea fluxului)")
    if n > max_output or decoded > max_output:
        raise ArchiveError(f"Arhiva declara {max(n, decoded):,} octeti, peste limita de siguranta; refuz.")
    key = header["algo"]["key"]
    a = ALGORITHMS.get(key)
    if a is None:
        raise ArchiveError(f"Lipseste plugin-ul pentru algoritmul '{key}'")
    given = dict(header["algo"]["params"])
    for k, v in a.legacy_params.items():
        given.setdefault(k, v)                         # arhive scrise inainte sa existe parametrul
    if blob[4] == 2 and key == "arith":
        given.setdefault("prec_bits", 11)              # arhivele v2 au precizia fixa
    params = resolve_params(a.params, given)
    bound = a.max_decoded(len(payload), params)
    if bound is not None and decoded > bound:
        raise ArchiveError("Lungimea declarata este imposibila pentru acest flux (posibila bomba de decomprimare)")
    t0 = time.perf_counter()
    data = a.decompress(payload, decoded, params)
    if len(data) != decoded:
        raise ArchiveError("Lungime decomprimata gresita")
    meta = header.get("meta", {})
    for step in reversed(header["chain"]):
        t = TRANSFORMS.get(step["key"])
        if t is None:
            raise ArchiveError(f"Lipseste plugin-ul pentru transformarea '{step['key']}'")
        data = t.inverse(data, meta, resolve_params(t.params, step.get("params", {})), step.get("info", {}))
    dt = time.perf_counter() - t0
    if len(data) != n or hashlib.sha256(data).hexdigest() != header["sha256"]:
        raise ArchiveError("VERIFICARE ESUATA: SHA-256 nu corespunde (date alterate)")
    src = Source(data, header["kind"], meta, safe_name(header.get("name", "fisier")), n)
    return src, header, dt


def run(src: Source, cfg: Config, trace_limit: int = 0, verify: bool = True, password: str | None = None,
        allow_partial: bool = False) -> RunResult:
    """Comprima + (optional) decomprima si verifica. Nu arunca exceptii: eroarea
    se pune in RunResult.error, ca o comparatie sa nu se opreasca."""
    try:
        res = compress(src, cfg, trace_limit, password, allow_partial)
    except Exception as e:                                # noqa: BLE001
        return RunResult(cfg, cfg.label, raw_len=len(src.raw), error=f"{type(e).__name__}: {e}")
    if verify:
        try:
            back, _, dt = decompress(res.archive, password=password)
            res.t_decompress = dt
            res.verified = back.raw == src.raw
        except Exception as e:                            # noqa: BLE001
            res.error = f"Decomprimare: {type(e).__name__}: {e}"
    return res


def compare(src: Source, configs: list[Config], trace_limit: int = 0, progress=None) -> list[RunResult]:
    """Compararea poate rula pe esantioane: rezultatul e o masuratoare, nu o arhiva."""
    out = []
    for k, cfg in enumerate(configs):
        if progress:
            progress(k, len(configs), cfg.label)
        out.append(run(src, cfg, trace_limit, allow_partial=True))
    if progress:
        progress(len(configs), len(configs), "gata")
    return out


def pareto_front(results: list[RunResult]) -> list[RunResult]:
    """Configuratiile ne-dominate: nicio alta nu e si mai mica SI mai rapida."""
    ok = [r for r in results if not r.error]
    front = []
    for r in ok:
        t = r.t_compress + r.t_transform
        dominated = any((o.archive_len <= r.archive_len and o.t_compress + o.t_transform <= t)
                        and (o.archive_len < r.archive_len or o.t_compress + o.t_transform < t)
                        for o in ok)
        if not dominated:
            front.append(r)
    return sorted(front, key=lambda r: r.t_compress + r.t_transform)


# ------------------------------------------------------------ presetari
def preset_chains(kind: str) -> dict[str, list]:
    """Lanturi de transformari sugerate pentru fiecare tip de date."""
    tf = registry.transforms_for(kind)
    out = {"fără transformare": []}
    if kind == "file":
        if "bwt" in tf and "mtf" in tf:
            out["BWT → MTF"] = [("bwt", {}), ("mtf", {})]
    elif kind == "image":
        for k in ("pred-sub", "pred-up", "pred-grad", "pred-med"):
            if k in tf:
                out[tf[k].name] = [(k, {})]
        if "color-sub" in tf and "pred-med" in tf:
            out["Culoare + MED"] = [("color-sub", {}), ("pred-med", {})]
    elif kind == "video":
        if "video-delta" in tf:
            out["Diferente intre cadre"] = [("video-delta", {})]
            if "pred-up" in tf:
                out["Diferente + predictie sus"] = [("video-delta", {}), ("pred-up", {})]
        if "video-mc" in tf:
            out["Compensare de miscare"] = [("video-mc", {})]
    return out


def default_configs(kind: str) -> list[Config]:
    cfgs = []
    for chain in preset_chains(kind).values():
        for key in ALGORITHMS:
            cfgs.append(Config(key, {}, list(chain)))
    return cfgs


# ------------------------------------------------------------ export
def restored_bytes(src: Source, workdir: str) -> tuple[bytes, str]:
    """Datele restaurate gata de descarcat: (continut, nume_fisier)."""
    name = safe_name(src.name)
    base = os.path.splitext(name)[0] or "fisier"
    if src.kind == "image":
        return media.image_bytes(src.raw, src.meta), base + "_restaurat.png"
    if src.kind == "video":
        path = media.video_file(src.raw, src.meta, os.path.join(workdir, base + "_restaurat"))
        if os.path.isdir(path):
            zpath = path + ".zip"
            with zipfile.ZipFile(zpath, "w", zipfile.ZIP_STORED) as zf:    # fara Deflate (foloseste Huffman)
                for fn in sorted(os.listdir(path)):
                    zf.write(os.path.join(path, fn), fn)
            with open(zpath, "rb") as fh:
                return fh.read(), os.path.basename(zpath)
        with open(path, "rb") as fh:
            return fh.read(), os.path.basename(path)
    return src.raw, name



