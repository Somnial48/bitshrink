"""Arhivatorul din aplicatia de calculator: fisiere de pe disc, ca in 7-Zip.

Exista doar cand serviciul e pornit de desktop.py (BITSHRINK_DESKTOP=1, legat la 127.0.0.1).
Fiecare cerere trebuie sa aiba:
  * antetul X-BitShrink-Token egal cu jetonul aleator generat la pornire (BITSHRINK_LOCAL_TOKEN).
    Jetonul ajunge in pagina prin fragmentul URL (#t=...), pe care alte site-uri nu il vad,
    iar un antet propriu face ca browserul sa blocheze cererile trimise din alte pagini;
  * antetul Host 127.0.0.1 sau localhost, contra atacurilor de tip „DNS rebinding”.
Comprimarea si restaurarea ruleaza in procese separate, prin JobManager (vezi jobs.py).
"""
from __future__ import annotations

import hmac
import json
import os
import platform
import stat
import string
import struct
import subprocess
import tempfile
import time

from fastapi import APIRouter, Depends, HTTPException, Request
from pydantic import BaseModel, Field

from .. import advisor, bittrace, engine, quick

router = APIRouter(prefix="/api/local")
MAX_ITEMS = 5000
MAX_PATHS = 500


def guard(request: Request) -> None:
    token = os.environ.get("BITSHRINK_LOCAL_TOKEN", "")
    if os.environ.get("BITSHRINK_DESKTOP") != "1" or len(token) < 16:
        raise HTTPException(404, "Indisponibil")
    host = (request.headers.get("host") or "").rsplit(":", 1)[0].strip("[]")
    if host not in ("127.0.0.1", "localhost"):
        raise HTTPException(403, "Gazda nepermisa")
    given = request.headers.get("x-bitshrink-token", "")
    if not hmac.compare_digest(given.encode(), token.encode()):
        raise HTTPException(403, "Jeton lipsa sau gresit")


def _abs(path: str) -> str:
    if not path or "\x00" in path:
        raise HTTPException(400, "Cale invalida")
    path = os.path.expanduser(path)
    if not os.path.isabs(path):
        raise HTTPException(400, "Calea trebuie sa fie absoluta")
    return os.path.normpath(path)


def _hidden(full: str, name: str) -> bool:
    if name.startswith("."):
        return True
    if os.name == "nt":
        try:
            return bool(os.stat(full).st_file_attributes & (stat.FILE_ATTRIBUTE_HIDDEN | stat.FILE_ATTRIBUTE_SYSTEM))
        except (OSError, AttributeError):
            return False
    return False


@router.get("/places", dependencies=[Depends(guard)])
def places():
    home = os.path.expanduser("~")
    out = [{"name": "Acasă", "path": home}]
    for label, sub in (("Desktop", "Desktop"), ("Documente", "Documents"), ("Descărcări", "Downloads")):
        p = os.path.join(home, sub)
        if os.path.isdir(p):
            out.append({"name": label, "path": p})
    if os.name == "nt":
        out += [{"name": f"{d}:", "path": f"{d}:\\"} for d in string.ascii_uppercase if os.path.isdir(f"{d}:\\")]
    else:
        out.append({"name": "Disc", "path": "/"})
    return {"home": home, "places": out, "sep": os.sep}


@router.get("/list", dependencies=[Depends(guard)])
def listing(path: str = "", hidden: bool = False):
    path = _abs(path or os.path.expanduser("~"))
    if not os.path.isdir(path):
        raise HTTPException(404, "Folderul nu există")
    items = []
    try:
        with os.scandir(path) as it:
            for e in it:
                if not hidden and _hidden(e.path, e.name):
                    continue
                try:
                    st = e.stat(follow_symlinks=True)
                    is_dir = e.is_dir(follow_symlinks=True)
                except OSError:
                    continue
                items.append({"name": e.name, "path": e.path, "dir": is_dir, "size": None if is_dir else st.st_size,
                              "mtime": int(st.st_mtime), "archive": (not is_dir) and e.name.lower().endswith(".bshk")})
                if len(items) >= MAX_ITEMS:
                    break
    except PermissionError as e:
        raise HTTPException(403, "Acces refuzat la acest folder") from e
    except OSError as e:
        raise HTTPException(400, f"Nu pot citi folderul: {e.strerror or e}") from e
    items.sort(key=lambda x: (not x["dir"], x["name"].casefold()))
    parent = os.path.dirname(path)
    return {"path": path, "parent": parent if parent != path else None, "items": items,
            "truncated": len(items) >= MAX_ITEMS}


def _read_header(path: str) -> dict:
    """Doar antetul: o arhiva mare nu se citeste toata pentru panoul de informatii."""
    with open(path, "rb") as fh:
        pre = fh.read(10)
        if len(pre) < 9 or pre[:4] != engine.MAGIC:
            raise engine.ArchiveError("Nu este o arhivă BitShrink")
        if pre[4] == 3 and len(pre) == 10:
            start, hlen = 10, struct.unpack(">I", pre[6:10])[0]
        elif pre[4] == 2:
            start, hlen = 9, struct.unpack(">I", pre[5:9])[0]
        else:
            raise engine.ArchiveError("Versiune de arhivă necunoscută")
        if hlen > 1 << 20:
            raise engine.ArchiveError("Antet prea mare")
        fh.seek(start)
        raw = fh.read(hlen)
    try:
        h = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, ValueError, RecursionError) as e:
        raise engine.ArchiveError("Antet JSON invalid") from e
    if not isinstance(h, dict) or not isinstance(h.get("algo"), dict):
        raise engine.ArchiveError("Antet invalid")
    return {"version": pre[4], "protected": bool(pre[4] == 3 and pre[5] & engine.FLAG_KEYED),
            "name": engine.safe_name(str(h.get("name", ""))), "raw_len": h.get("raw_len"),
            "algo": str(h["algo"].get("key", "?")), "params": h["algo"].get("params", {}),
            "chain": [str(s.get("key", "?")) for s in h.get("chain", []) if isinstance(s, dict)],
            "kind": h.get("kind"), "fidelity": h.get("fidelity", "octeti"), "sha256": str(h.get("sha256", ""))}


@router.get("/info", dependencies=[Depends(guard)])
def info(path: str):
    path = _abs(path)
    if not os.path.exists(path):
        raise HTTPException(404, "Nu există")
    st = os.stat(path)
    out = {"path": path, "name": os.path.basename(path), "dir": os.path.isdir(path), "size": st.st_size,
           "mtime": int(st.st_mtime), "archive": None}
    if os.path.isfile(path):
        try:
            out["archive"] = _read_header(path)
        except (engine.ArchiveError, OSError):
            pass
    return out


class RunRequest(BaseModel):
    action: str
    paths: list[str] = Field(min_length=1, max_length=MAX_PATHS)
    objective: str = "echilibrat"
    password: str | None = Field(default=None, max_length=256)
    name: str | None = Field(default=None, max_length=255)              # numele arhivei (fereastra „Comprima”)
    dest: str | None = None                                             # extragere: folderul ales
    subfolder: bool = False                                             # extragere: intr-un folder nou
    entries: list[str] | None = Field(default=None, max_length=10000)   # extragere: doar elementele alese
    strip: str | None = None                                            # extragere: folderul curent din arhiva


@router.post("/run", dependencies=[Depends(guard)])
def run(req: RunRequest):
    from . import app as svc
    kinds = {"pack": "pack_local", "pack_one": "packone_local", "unpack": "unpack_local", "test": "test_local"}
    if req.action not in kinds:
        raise HTTPException(400, "Acțiune necunoscută")
    if req.objective not in advisor.OBJECTIVES:
        raise HTTPException(400, "Obiectiv invalid")
    paths = [_abs(p) for p in req.paths]
    for p in paths:
        if req.action.startswith("pack") and not os.path.exists(p):
            raise HTTPException(404, f"Nu există: {p}")
        if not req.action.startswith("pack") and not os.path.isfile(p):
            raise HTTPException(400, f"Nu este un fișier: {p}")
    dest = _abs(req.dest) if req.dest else None
    if dest and not os.path.isdir(dest):
        raise HTTPException(400, "Folderul de destinație nu există")
    return {"job_id": svc._submit(kinds[req.action], {"paths": paths, "objective": req.objective,
                                                      "password": req.password or None, "name": req.name,
                                                      "dest": dest, "subfolder": req.subfolder,
                                                      "entries": req.entries, "strip": req.strip})}


class ArchiveRequest(BaseModel):
    path: str
    password: str | None = Field(default=None, max_length=256)
    entry: str | None = None
    strip: str | None = None


@router.post("/contents", dependencies=[Depends(guard)])
def archive_contents(req: ArchiveRequest):
    """Ce contine o arhiva (ca la deschiderea ei in WinRAR / 7-Zip)."""
    path = _abs(req.path)
    if not os.path.isfile(path) or not quick.is_archive(path):
        raise HTTPException(400, "Nu este o arhivă BitShrink (.bshk)")
    try:
        return quick.contents(path, req.password or None)
    except (engine.ArchiveError, ValueError, OSError) as e:
        raise HTTPException(400, str(e)) from e


def _open_with_system(path: str) -> None:
    system = platform.system()
    if system == "Darwin":
        subprocess.Popen(["open", path])
    elif system == "Windows":
        os.startfile(path)                                              # noqa: S606  programul implicit
    else:
        subprocess.Popen(["xdg-open", path])


@router.post("/open", dependencies=[Depends(guard)])
def archive_open(req: ArchiveRequest):
    """Deschide un fisier din arhiva cu programul lui: extras intr-un folder temporar."""
    path = _abs(req.path)
    if not os.path.isfile(path) or not quick.is_archive(path) or not req.entry:
        raise HTTPException(400, "Cerere invalidă")
    tmp = tempfile.mkdtemp(prefix="BitShrink-deschis-")
    try:
        o = quick.unpack(path, req.password or None, dest=tmp, entries=[req.entry], strip=req.strip or "")
        _open_with_system(o.out)
    except (engine.ArchiveError, ValueError, OSError) as e:
        raise HTTPException(400, str(e)) from e
    return {"ok": True, "out": o.out}


class PathRequest(BaseModel):
    path: str


@router.post("/reveal", dependencies=[Depends(guard)])
def reveal(req: PathRequest):
    """Arata fisierul in Finder / Explorer."""
    path = _abs(req.path)
    if not os.path.exists(path):
        raise HTTPException(404, "Nu există")
    system = platform.system()
    try:
        if system == "Darwin":
            subprocess.Popen(["open", "-R", path])
        elif system == "Windows":
            subprocess.Popen(["explorer", "/select,", path])
        else:
            subprocess.Popen(["xdg-open", os.path.dirname(path) if os.path.isfile(path) else path])
    except OSError as e:
        raise HTTPException(500, f"Nu am putut deschide: {e}") from e
    return {"ok": True}


class DropRequest(BaseModel):
    names: list[str] = Field(min_length=1, max_length=MAX_PATHS)


@router.post("/dropped", dependencies=[Depends(guard)])
def dropped(req: DropRequest):
    """Fisierele trase din Finder/Explorer: pagina stie doar numele, fereastra nativa (pywebview,
    in acelasi proces) a retinut caile complete. Fara eval in pagina, deci CSP-ul ramane strict."""
    try:
        from webview.dom import _dnd_state
    except ImportError:
        return {"paths": []}
    out, wanted = [], list(req.names)
    for _ in range(20):                                   # caile ajung odata cu evenimentul nativ
        for name in list(wanted):
            hit = next((x for x in _dnd_state["paths"] if x[0] == name), None)
            if hit:
                _dnd_state["paths"].remove(hit)
                out.append(os.path.normpath(hit[1].rstrip("/\\")) if len(hit[1]) > 1 else hit[1])
                wanted.remove(name)
        if not wanted:
            break
        time.sleep(0.025)
    return {"paths": [p for p in out if os.path.exists(p)]}


@router.get("/trace", dependencies=[Depends(guard)])
def trace(path: str, order: int = 1, limit: int = bittrace.LIMIT):
    """Animatia bit cu bit pe primii octeti ai unui fisier de pe disc."""
    path = _abs(path)
    if not os.path.isfile(path):
        raise HTTPException(400, "Alegeți un fișier")
    if order not in (0, 1, 2):
        raise HTTPException(400, "Ordin invalid")
    with open(path, "rb") as fh:
        data = fh.read(max(1, min(limit, bittrace.MAX_LIMIT)))
    try:
        return bittrace.build(data, os.path.basename(path), order=order, limit=limit)
    except ValueError as e:
        raise HTTPException(400, str(e)) from e
