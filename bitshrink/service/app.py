"""API-ul si interfata web. Comprimarea propriu-zisa e in engine/advisor, in procese separate.

Variabile de mediu: vezi Settings din jobs.py si docs/DEPLOY.md.
"""
from __future__ import annotations

import hmac
import json
import os
import platform
import sys
import tempfile
import threading
import time
import zipfile
from collections import defaultdict, deque
from contextlib import asynccontextmanager
from pathlib import Path
from urllib.parse import urlsplit

from fastapi import FastAPI, File, Form, HTTPException, Request, UploadFile
from fastapi.responses import FileResponse, JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field
from starlette.background import BackgroundTask

from .. import advisor, bittrace, demo, engine, integrate, lab, native, registry
from . import local
from .jobs import JobManager, Settings

DESKTOP = os.environ.get("BITSHRINK_DESKTOP") == "1"        # pornit de desktop.py, doar pe acest calculator

STATIC = Path(__file__).parent / "static"
SITE = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parents[2])) / "website"
settings = Settings()
manager: JobManager | None = None
MAX_PASSWORD = 256
BUDGET = float(os.environ.get("BITSHRINK_ANALYZE_BUDGET", 15))
_HEADERS = {
    "X-Content-Type-Options": "nosniff", "X-Frame-Options": "DENY", "Referrer-Policy": "no-referrer",
    "Content-Security-Policy": "default-src 'self'; img-src 'self' data:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'",
}


class _TooLarge(Exception):
    pass


class BodyLimit:
    """Limita aplicata pe flux: functioneaza si cand lipseste Content-Length."""

    def __init__(self, app):
        self.app = app

    async def __call__(self, scope, receive, send):
        if scope["type"] != "http":
            return await self.app(scope, receive, send)
        limit = settings.max_upload + 1024 * 1024
        declared = dict(scope["headers"]).get(b"content-length")
        started = False

        async def reply_413():
            body = json.dumps({"detail": "Fisierul depaseste limita serviciului"}).encode()
            await send({"type": "http.response.start", "status": 413,
                        "headers": [(b"content-type", b"application/json"), (b"content-length", str(len(body)).encode())]})
            await send({"type": "http.response.body", "body": body})

        if declared and declared.isdigit() and int(declared) > limit:
            return await reply_413()
        seen = 0

        async def counted():
            nonlocal seen
            msg = await receive()
            if msg["type"] == "http.request":
                seen += len(msg.get("body", b""))
                if seen > limit:
                    raise _TooLarge()
            return msg

        async def tracked(msg):
            nonlocal started
            if msg["type"] == "http.response.start":
                started = True
            await send(msg)

        try:
            await self.app(scope, counted, tracked)
        except _TooLarge:
            if not started:
                await reply_413()


@asynccontextmanager
async def lifespan(_):
    global manager
    manager = JobManager(settings)
    yield
    manager.shutdown()


app = FastAPI(title="BitShrink", docs_url=None, redoc_url=None, openapi_url=None, lifespan=lifespan)
app.add_middleware(BodyLimit)
app.include_router(local.router)
_hits: dict[str, deque] = defaultdict(deque)
_hits_lock = threading.Lock()


def client_ip(request: Request) -> str:
    if settings.trust_proxy:
        forwarded = request.headers.get("x-forwarded-for")
        if forwarded:
            return forwarded.split(",")[-1].strip()       # adaugata de proxy-ul nostru
    return request.client.host if request.client else "?"


def _rate_ok(ip: str) -> bool:
    now = time.monotonic()
    with _hits_lock:
        if len(_hits) > 100_000:
            _hits.clear()
        q = _hits[ip]
        while q and q[0] < now - 60:
            q.popleft()
        if len(q) >= settings.rate_post:
            return False
        q.append(now)
        return True


@app.middleware("http")
async def guard(request: Request, call_next):
    path = request.url.path
    unsafe = request.method not in ("GET", "HEAD", "OPTIONS")
    if unsafe:
        # blocheaza cererile trimise de alte site-uri din browserul vizitatorului
        origin = request.headers.get("origin")
        if origin and urlsplit(origin).netloc != request.headers.get("host"):
            return JSONResponse({"detail": "Origine nepermisa"}, 403, headers=_HEADERS)
    if path.startswith("/api/") and path != "/api/health" and settings.token:
        given = request.headers.get("x-api-key", "")
        if not hmac.compare_digest(given.encode(), settings.token.encode()):
            return JSONResponse({"detail": "Cheie API lipsa sau gresita"}, 401, headers=_HEADERS)
    if unsafe and not _rate_ok(client_ip(request)):
        return JSONResponse({"detail": "Prea multe cereri; reincercati peste un minut"}, 429, headers=_HEADERS)
    response = await call_next(request)
    for k, v in _HEADERS.items():
        response.headers[k] = v
    return response


def _capacity() -> None:
    if manager.disk_used() > settings.max_disk:
        raise HTTPException(503, "Serviciul este plin momentan")


async def _store(upload: UploadFile, path: str) -> int:
    total = 0
    with open(path, "wb") as fh:
        while chunk := await upload.read(1 << 20):
            total += len(chunk)
            if total > settings.max_upload:
                raise HTTPException(413, "Fisierul depaseste limita serviciului")
            fh.write(chunk)
    return total


def _submit(kind: str, args: dict) -> str:
    jid = manager.submit(kind, args)
    if jid is None:
        raise HTTPException(429, "Coada de procesare este plina")
    return jid


def _check_choice(value: str, allowed, what: str) -> None:
    if value not in allowed:
        raise HTTPException(400, f"{what} invalid")


def _check_password(p: str | None) -> str | None:
    if p and len(p) > MAX_PASSWORD:
        raise HTTPException(400, "Parola este prea lunga")
    return p or None


@app.get("/api/health")
def health():
    return {"status": "ok", "algorithms": len(registry.ALGORITHMS)}


@app.get("/api/catalog")
def catalog():
    return {
        "algorithms": [{"key": k, "name": a.name, "family": a.family, "description": a.description,
                        "why_not_greedy": a.why_not_greedy,
                        "params": {n: {"default": p.default, "label": p.label, "min": p.min, "max": p.max,
                                       "choices": p.choices} for n, p in a.params.items()}}
                       for k, a in registry.ALGORITHMS.items()],
        "transforms": [{"key": k, "name": t.name, "kinds": sorted(t.kinds)} for k, t in registry.TRANSFORMS.items()],
        "objectives": advisor.OBJECTIVES, "max_upload": settings.max_upload,
        "demos": lab.demo_names(), "site": (SITE / "index.html").exists(), "native": native.available(), "native_stale": native.stale(),
        "desktop": DESKTOP, "shell_menu": platform.system() in ("Windows", "Linux"), "shell_note": integrate.MAC_NOTE,
    }


class ShellRequest(BaseModel):
    on: bool


@app.post("/api/integrare")
def shell_menu(req: ShellRequest, request: Request):
    """Doar in aplicatia de calculator. Antetul propriu opreste cererile venite din alte pagini web."""
    if not DESKTOP or request.headers.get("x-bitshrink") != "1":
        raise HTTPException(404, "Indisponibil")
    try:
        return {"message": integrate.install() if req.on else integrate.uninstall()}
    except OSError as e:
        raise HTTPException(500, f"Nu am putut modifica meniul: {e}") from e


@app.post("/api/lab")
async def lab_compare(file: UploadFile | None = File(None), demo: str | None = Form(None),
                      sample_kb: int = Form(256), algos: str | None = Form(None)):
    """Compararea algoritmilor pe un esantion: cifre, curbe si decizii pentru animatii."""
    if sample_kb not in (64, 256, 1024):
        raise HTTPException(400, "Esantion invalid")
    keys = [k for k in (algos or "").split(",") if k] or None
    if keys and (len(keys) > 32 or any(k not in registry.ALGORITHMS for k in keys)):
        raise HTTPException(400, "Algoritm necunoscut")
    args = {"algos": keys, "sample": sample_kb * 1024}
    uid = None
    if file is not None and file.filename:
        _capacity()
        name = engine.safe_name(file.filename)
        uid, path = manager.new_upload(name)
        try:
            await _store(file, path)
        except HTTPException:
            manager.drop_upload(uid)
            raise
        args.update(path=path, name=name)
    elif demo:
        _check_choice(demo, lab.demo_names(), "Set demonstrativ")
        args["demo"] = demo
    else:
        raise HTTPException(400, "Trimiteti un fisier sau alegeti un set demonstrativ")
    return {"job_id": _submit("lab", args), "upload_id": uid}


@app.post("/api/bittrace")
async def bit_trace(file: UploadFile | None = File(None), demo_name: str | None = Form(None, alias="demo"),
                    order: int = Form(1), limit: int = Form(bittrace.LIMIT)):
    """Animatia bit cu bit: codorul aritmetic real pe primii octeti (cel mult 4 KB)."""
    if order not in (0, 1, 2):
        raise HTTPException(400, "Ordin invalid")
    limit = max(1, min(limit, bittrace.MAX_LIMIT))
    if file is not None and file.filename:
        data, name = await file.read(limit), engine.safe_name(file.filename)
    elif demo_name:
        _check_choice(demo_name, lab.demo_names(), "Set demonstrativ")
        data, name = demo.load_demo(demo_name).raw[:limit], demo_name
    else:
        raise HTTPException(400, "Trimiteti un fisier sau alegeti un set demonstrativ")
    try:
        return bittrace.build(data, name, order=order, limit=limit)
    except ValueError as e:
        raise HTTPException(400, str(e)) from e


@app.post("/api/uploads")
async def create_upload(file: UploadFile = File(...), objective: str = Form("echilibrat"), fidelity: str = Form("octeti")):
    _check_choice(objective, advisor.OBJECTIVES, "Obiectiv")
    _check_choice(fidelity, ("octeti", "pixeli"), "Mod")
    _capacity()
    name = engine.safe_name(file.filename)
    uid, path = manager.new_upload(name)
    try:
        await _store(file, path)
    except HTTPException:
        manager.drop_upload(uid)
        raise
    jid = _submit("analyze", {"path": path, "name": name, "objective": objective, "fidelity": fidelity, "budget": BUDGET})
    return {"upload_id": uid, "job_id": jid, "name": name}


@app.post("/api/uploads/{uid}/analyze")
def reanalyze(uid: str, objective: str = Form("echilibrat"), fidelity: str = Form("octeti")):
    u = manager.upload(uid)
    if not u:
        raise HTTPException(404, "Fisier inexistent sau expirat")
    _check_choice(objective, advisor.OBJECTIVES, "Obiectiv")
    _check_choice(fidelity, ("octeti", "pixeli"), "Mod")
    return {"job_id": _submit("analyze", {"path": u["path"], "name": u["name"], "objective": objective,
                                          "fidelity": fidelity, "budget": BUDGET})}


class CompressRequest(BaseModel):
    config: dict
    fidelity: str = "octeti"
    password: str | None = Field(default=None, max_length=MAX_PASSWORD)


@app.post("/api/uploads/{uid}/compress")
def compress_upload(uid: str, req: CompressRequest):
    u = manager.upload(uid)
    if not u:
        raise HTTPException(404, "Fisier inexistent sau expirat")
    _check_choice(req.fidelity, ("octeti", "pixeli"), "Mod")
    try:
        cfg = engine.Config.from_dict(req.config)
        if len(cfg.chain) > 8:
            raise ValueError("Lant prea lung")
        cfg.resolved({})
    except (KeyError, TypeError, ValueError, AttributeError) as e:
        raise HTTPException(400, f"Configuratie invalida: {e}") from e
    _capacity()
    return {"job_id": _submit("compress", {"path": u["path"], "name": u["name"], "fidelity": req.fidelity,
                                           "config": cfg.to_dict(), "password": _check_password(req.password),
                                           "ttl": settings.ttl})}


@app.post("/api/decompress")
async def decompress_upload(file: UploadFile = File(...), password: str | None = Form(None)):
    _capacity()
    name = engine.safe_name(file.filename)
    uid, path = manager.new_upload(name)
    try:
        await _store(file, path)
    except HTTPException:
        manager.drop_upload(uid)
        raise
    return {"upload_id": uid, "job_id": _submit("decompress", {"path": path, "max_output": settings.max_output,
                                                               "password": _check_password(password),
                                                               "ttl": settings.ttl})}


@app.get("/api/jobs/{jid}")
def job_status(jid: str):
    j = manager.job(jid)
    if not j:
        raise HTTPException(404, "Job inexistent sau expirat")
    return {k: j.get(k) for k in ("id", "kind", "status", "result", "error", "progress")}


@app.get("/api/jobs/{jid}/download")
def job_download(jid: str):
    path = manager.output(jid)
    j = manager.job(jid)
    if not path or not j or not j.get("result"):
        raise HTTPException(404, "Rezultatul a expirat (se păstrează 5 minute); comprimați din nou")
    return FileResponse(path, media_type="application/octet-stream", filename=engine.safe_name(j["result"]["filename"]))


@app.get("/api/bundle")
def bundle(jobs: str):
    """Mai multe rezultate intr-un ZIP cu metoda STORED (fara Deflate/Huffman)."""
    ids = [x for x in jobs.split(",") if x][:200]
    tmp = tempfile.NamedTemporaryFile(delete=False, suffix=".zip", dir=settings.work_dir)
    tmp.close()
    used: set[str] = set()
    n = 0
    with zipfile.ZipFile(tmp.name, "w", zipfile.ZIP_STORED, allowZip64=True) as zf:
        for jid in ids:
            path, j = manager.output(jid), manager.job(jid)
            if not path or not j or not j.get("result"):
                continue
            name = base = engine.safe_name(j["result"]["filename"])
            k = 1
            while name in used:
                stem, ext = os.path.splitext(base)
                name = f"{stem}_{k}{ext}"
                k += 1
            used.add(name)
            zf.write(path, name)
            n += 1
    if not n:
        os.unlink(tmp.name)
        raise HTTPException(404, "Niciun rezultat disponibil")
    return FileResponse(tmp.name, media_type="application/zip", filename="bitshrink.zip",
                        background=BackgroundTask(os.unlink, tmp.name))


@app.delete("/api/uploads/{uid}")
def delete_upload(uid: str):
    return {"deleted": manager.drop_upload(uid)}


if (SITE / "index.html").exists():                 # site-ul de prezentare, acelasi cu cel gazduit separat
    app.mount("/despre", StaticFiles(directory=str(SITE), html=True), name="site")
app.mount("/", StaticFiles(directory=str(STATIC), html=True), name="static")
