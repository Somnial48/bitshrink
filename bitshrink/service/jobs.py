"""Executia joburilor: fiecare ruleaza intr-un proces separat, cu timp si memorie
limitate, ca un fisier ostil sa nu poata bloca sau dobori serviciul."""
from __future__ import annotations

import json
import multiprocessing as mp
import os
import secrets
import shutil
import threading
import time
import traceback
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field

_CTX = mp.get_context("spawn")


def archive_name(name: str) -> str:
    """Numele arhivei: „poza.png” -> „poza.bshk”; un folder („X.tar”, facut de folder.js) -> „X.tar.bshk”, ca la quick.pack."""
    return (name if name.lower().endswith(".tar") else os.path.splitext(name)[0]) + ".bshk"


@dataclass
class Settings:
    work_dir: str = field(default_factory=lambda: os.environ.get("BITSHRINK_WORK", os.path.join(
        os.environ.get("TMPDIR", "/tmp") if os.name != "nt" else os.environ.get("TEMP", "."), "bitshrink-work")))
    max_upload: int = int(os.environ.get("BITSHRINK_MAX_UPLOAD", 512 * 1024 ** 2))
    max_output: int = int(os.environ.get("BITSHRINK_MAX_OUTPUT", 2 * 1024 ** 3))
    max_disk: int = int(os.environ.get("BITSHRINK_MAX_DISK", 20 * 1024 ** 3))
    workers: int = int(os.environ.get("BITSHRINK_WORKERS", max(1, (os.cpu_count() or 2) - 1)))
    max_queue: int = int(os.environ.get("BITSHRINK_MAX_QUEUE", 64))
    job_timeout: int = int(os.environ.get("BITSHRINK_JOB_TIMEOUT", 900))
    ttl: int = int(os.environ.get("BITSHRINK_TTL", 300))          # 5 minute, apoi fisierele se sterg
    memory_limit: int = int(os.environ.get("BITSHRINK_MEMORY_LIMIT", 0))
    token: str = os.environ.get("BITSHRINK_TOKEN", "")
    trust_proxy: bool = os.environ.get("BITSHRINK_TRUST_PROXY", "") == "1"
    rate_post: int = int(os.environ.get("BITSHRINK_RATE_POST", 60))    # POST-uri pe minut, per client


def _write_result(job_dir: str, payload: dict) -> None:
    tmp = os.path.join(job_dir, "result.tmp")
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(payload, fh, ensure_ascii=False)
    os.replace(tmp, os.path.join(job_dir, "result.json"))


def _progress(job_dir: str, i: int, n: int, name: str, text: str) -> None:
    tmp = os.path.join(job_dir, "progress.tmp")
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump({"i": i, "n": n, "name": name, "text": text}, fh, ensure_ascii=False)
    os.replace(tmp, os.path.join(job_dir, "progress.json"))


def _local(kind: str, job_dir: str, args: dict) -> dict:
    """Doar in aplicatia de calculator: fisiere de pe disc, rezultatul langa original (ca un arhivator).
    O cale care nu reuseste nu le opreste pe celelalte."""
    from .. import engine, quick
    paths = args["paths"]
    items = []
    if kind == "packone_local":                               # toate elementele selectate intr-o singura arhiva
        say = lambda text: _progress(job_dir, 0, 1, f"{len(paths)} obiecte → o singură arhivă", text)   # noqa: E731
        t0 = time.perf_counter()
        try:
            o = quick.pack_many(paths, args.get("objective", "echilibrat"), args.get("password"), say=say,
                                name_out=args.get("name"))
            items.append({"path": o.source, "ok": True, "action": o.action, "out": o.out, "line": o.line(),
                          "in_bytes": o.in_bytes, "out_bytes": o.out_bytes, "label": o.label,
                          "seconds": round(time.perf_counter() - t0, 3)})
        except (ValueError, OSError, MemoryError) as e:
            items.append({"path": paths[0], "ok": False, "line": f"{len(paths)} obiecte: {e}"})
        _progress(job_dir, 1, 1, "", "Gata")
        return {"items": items, "failed": sum(1 for x in items if not x["ok"])}
    for i, path in enumerate(paths):
        name = os.path.basename(path.rstrip("/\\")) or path
        say = lambda text, i=i, name=name: _progress(job_dir, i, len(paths), name, text)   # noqa: E731
        say("Pornesc...")
        try:
            if kind == "test_local":
                with open(path, "rb") as fh:
                    blob = fh.read()
                say("Decomprim în memorie și verific eticheta SHA-256...")
                t0 = time.perf_counter()
                src, header, _ = engine.decompress(blob, password=args.get("password"))
                items.append({"path": path, "ok": True, "action": "testat",
                              "line": f"{name}: corectă, {len(src.raw):,} octeți verificați".replace(",", "."),
                              "algo": header["algo"]["key"], "seconds": round(time.perf_counter() - t0, 3)})
                continue
            t0 = time.perf_counter()
            if kind == "pack_local":
                o = quick.pack_many([path], args.get("objective", "echilibrat"), args.get("password"), say=say,
                                    name_out=args.get("name") if len(paths) == 1 else None)
            else:
                o = quick.unpack(path, args.get("password"), say=say, dest=args.get("dest") or None,
                                 subfolder=bool(args.get("subfolder")), entries=args.get("entries"),
                                 strip=args.get("strip") or "")
            items.append({"path": path, "ok": True, "action": o.action, "out": o.out, "line": o.line(),
                          "in_bytes": o.in_bytes, "out_bytes": o.out_bytes, "label": o.label,
                          "seconds": round(time.perf_counter() - t0, 3)})
        except engine.ArchiveError as e:
            items.append({"path": path, "ok": False, "line": f"{name}: {e}", "archive_error": True})
        except (ValueError, OSError, MemoryError) as e:
            items.append({"path": path, "ok": False, "line": f"{name}: {e}"})
    _progress(job_dir, len(paths), len(paths), "", "Gata")
    return {"items": items, "failed": sum(1 for x in items if not x["ok"])}


def _worker(kind: str, job_dir: str, args: dict, memory_limit: int) -> None:
    """Corpul procesului copil."""
    os.environ["BITSHRINK_NO_PLUGINS"] = "1"
    if memory_limit:
        try:
            import resource
            resource.setrlimit(resource.RLIMIT_AS, (memory_limit, memory_limit))
        except (ImportError, ValueError, OSError):
            pass
    try:
        from .. import advisor, engine
        if kind == "analyze":
            out = advisor.analyze(args["path"], args["name"], args["objective"], args["fidelity"], args["budget"])
        elif kind == "lab":
            from .. import lab
            out = lab.run_lab(args.get("path"), args.get("name"), args.get("demo"), args.get("algos"), args.get("sample", 262144))
        elif kind == "compress":
            src = advisor.load_for(args["path"], args["name"], args["fidelity"])
            cfg = engine.Config.from_dict(args["config"])
            r = engine.run(src, cfg, password=args.get("password"))
            if r.error or not r.verified:
                raise ValueError(r.error or "Verificarea a esuat; arhiva nu a fost livrata")
            note, original, before = src.meta.get("nota"), src.source_bytes, r.archive_len
            if src.fidelity == "octeti":                       # arhiva nu iese mai mare decat originalul
                from .. import quick
                files = quick.folder_files_total(src.raw)
                original = files if files >= 0 else src.source_bytes
                r, kept = quick._keep_original_size(src, r, files >= 0, original, args.get("password"), "", lambda t: None)
                if r.archive_len < before:
                    note = f"Metoda aleasă ar fi mărit fișierul; am păstrat varianta care nu-l mărește: {r.label}."
            with open(os.path.join(job_dir, "output"), "wb") as fh:
                fh.write(r.archive)
            out = {"filename": archive_name(args["name"]), "archive_bytes": r.archive_len,
                   "source_bytes": src.source_bytes, "raw_bytes": r.raw_len, "label": r.label, "verified": True,
                   "fidelity": src.fidelity, "percent": round(100 * r.archive_len / max(original, 1), 2),
                   "original_bytes": original, "kept_size": r.archive_len < before,
                   "seconds": round(r.t_compress + r.t_transform, 3), "protected": bool(args.get("password")),
                   "note": note, "expires_s": args.get("ttl", 300)}
        elif kind == "decompress":
            with open(args["path"], "rb") as fh:
                blob = fh.read()
            src, header, dt = engine.decompress(blob, args["max_output"], args.get("password"))
            scratch = os.path.join(job_dir, "scratch")
            os.makedirs(scratch, exist_ok=True)
            data, name = engine.restored_bytes(src, scratch)
            with open(os.path.join(job_dir, "output"), "wb") as fh:
                fh.write(data)
            shutil.rmtree(scratch, ignore_errors=True)
            out = {"filename": engine.safe_name(name), "bytes": len(data), "seconds": round(dt, 3),
                   "algo": header["algo"]["key"], "chain": [s["key"] for s in header["chain"]],
                   "fidelity": header.get("fidelity", "octeti"), "verified": True, "expires_s": args.get("ttl", 300)}
        elif kind in ("pack_local", "packone_local", "unpack_local", "test_local"):
            out = _local(kind, job_dir, args)
        else:
            raise ValueError("Tip de job necunoscut")
        _write_result(job_dir, {"status": "done", "result": out})
    except ValueError as e:
        _write_result(job_dir, {"status": "error", "error": str(e)})
    except MemoryError:
        _write_result(job_dir, {"status": "error", "error": "Memorie insuficienta pentru acest fisier"})
    except Exception:                                                 # noqa: BLE001
        traceback.print_exc()
        _write_result(job_dir, {"status": "error", "error": "Eroare interna la procesare"})


class JobManager:
    def __init__(self, settings: Settings):
        self.s = settings
        os.makedirs(os.path.join(settings.work_dir, "uploads"), exist_ok=True)
        os.makedirs(os.path.join(settings.work_dir, "jobs"), exist_ok=True)
        self._lock = threading.Lock()
        self._jobs: dict[str, dict] = {}
        self._uploads: dict[str, dict] = {}
        self._pool = ThreadPoolExecutor(settings.workers, thread_name_prefix="bitshrink")
        self._stop = threading.Event()
        self._janitor = threading.Thread(target=self._clean_loop, daemon=True)
        self._janitor.start()

    # -------------------------------------------- incarcari
    def new_upload(self, name: str) -> tuple[str, str]:
        uid = secrets.token_urlsafe(24)
        d = os.path.join(self.s.work_dir, "uploads", uid)
        os.makedirs(d)
        path = os.path.join(d, "input")
        with self._lock:
            self._uploads[uid] = {"name": name, "path": path, "dir": d, "t": time.time()}
        return uid, path

    def upload(self, uid: str) -> dict | None:
        with self._lock:
            u = self._uploads.get(uid)
            if u:
                u["t"] = time.time()
            return u

    def drop_upload(self, uid: str) -> bool:
        with self._lock:
            u = self._uploads.pop(uid, None)
        if u:
            shutil.rmtree(u["dir"], ignore_errors=True)
        return bool(u)

    def disk_used(self) -> int:
        total = 0
        for root, _, files in os.walk(self.s.work_dir):
            for f in files:
                try:
                    total += os.path.getsize(os.path.join(root, f))
                except OSError:
                    pass
        return total

    # -------------------------------------------- joburi
    def queue_len(self) -> int:
        with self._lock:
            return sum(1 for j in self._jobs.values() if j["status"] in ("queued", "running"))

    def submit(self, kind: str, args: dict) -> str | None:
        with self._lock:
            active = sum(1 for j in self._jobs.values() if j["status"] in ("queued", "running"))
            if active >= self.s.max_queue:
                return None
            jid = secrets.token_urlsafe(24)
            d = os.path.join(self.s.work_dir, "jobs", jid)
            os.makedirs(d)
            self._jobs[jid] = {"id": jid, "kind": kind, "status": "queued", "dir": d, "t": time.time()}
        self._pool.submit(self._run, jid, kind, d, args)
        return jid

    def _run(self, jid: str, kind: str, d: str, args: dict) -> None:
        with self._lock:
            job = self._jobs.get(jid)
            if job is None:
                return
            job["status"] = "running"
        p = _CTX.Process(target=_worker, args=(kind, d, args, self.s.memory_limit), daemon=True)
        p.start()
        p.join(self.s.job_timeout)
        timed_out = p.is_alive()
        if timed_out:
            p.kill()
            p.join(5)
        res = {"status": "error", "error": "Procesarea a depasit timpul permis" if timed_out else
               "Procesul a fost oprit (probabil memorie insuficienta)"}
        rp = os.path.join(d, "result.json")
        if not timed_out and os.path.exists(rp):
            with open(rp, encoding="utf-8") as fh:
                res = json.load(fh)
        with self._lock:
            if jid in self._jobs:
                self._jobs[jid].update(res)
                self._jobs[jid]["t"] = time.time()

    def job(self, jid: str) -> dict | None:
        with self._lock:
            j = self._jobs.get(jid)
            j = dict(j) if j else None
        if j and j["status"] == "running":
            try:
                with open(os.path.join(j["dir"], "progress.json"), encoding="utf-8") as fh:
                    j["progress"] = json.load(fh)
            except (OSError, ValueError):
                pass
        return j

    def output(self, jid: str) -> str | None:
        j = self.job(jid)
        if not j or j["status"] != "done":
            return None
        p = os.path.join(j["dir"], "output")
        return p if os.path.exists(p) else None

    # -------------------------------------------- curatenie
    def _clean_loop(self) -> None:
        while not self._stop.wait(30):
            self.clean()

    def clean(self) -> None:
        cutoff = time.time() - self.s.ttl
        with self._lock:
            old_j = [k for k, j in self._jobs.items() if j["t"] < cutoff and j["status"] not in ("queued", "running")]
            jobs = [self._jobs.pop(k)["dir"] for k in old_j]
            old_u = [k for k, u in self._uploads.items() if u["t"] < cutoff]
            ups = [self._uploads.pop(k)["dir"] for k in old_u]
        for d in jobs + ups:
            shutil.rmtree(d, ignore_errors=True)

    def shutdown(self) -> None:
        self._stop.set()
        self._pool.shutdown(wait=False, cancel_futures=True)
