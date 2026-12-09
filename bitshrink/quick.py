"""Actiuni rapide, ca intr-un arhivator obisnuit: un fisier intra, rezultatul apare langa el.

    pack(cale)    fisier sau folder  ->  <nume>.bshk, cu metoda recomandata dupa masuratori
    unpack(cale)  arhiva .bshk       ->  fisierul (sau folderul) original, langa arhiva
    handle(cale)  alege singur intre cele doua, dupa semnatura fisierului
    pack_many(cai)  mai multe fisiere/foldere -> O SINGURA arhiva „Arhivă.tar.bshk” (ca un .zip)
    pack_fast(cai)  ca la clic dreapta: fara masurarea algoritmilor, SCA direct (foldere: + antete tar separate)

Nimic nu este suprascris: daca numele exista deja, rezultatul primeste un sufix " (2)", " (3)"...
"""
import io
import os
import tarfile
import tempfile
from dataclasses import dataclass

from . import advisor, engine, registry
from .engine import Config

FOLDER_MARK = "BitShrink folder"          # comentariu pax: doar arhivele tar facute de noi se despacheteaza singure
MAX_FOLDER = 2 * 1024 ** 3


@dataclass
class Outcome:
    action: str            # "comprimat" | "restaurat"
    source: str
    out: str
    in_bytes: int
    out_bytes: int
    label: str = ""
    reason: str = ""

    @property
    def percent(self) -> float:
        return 100.0 * self.out_bytes / max(self.in_bytes, 1)

    def line(self) -> str:
        name = os.path.basename(self.out)
        if self.action == "comprimat":
            share = f" ({self.percent:.1f}%)" if self.in_bytes else ""
            return f"{name}: {_size(self.out_bytes)} din {_size(self.in_bytes)}{share}, {self.label}, verificat"
        return f"{name}: {_size(self.out_bytes)} restaurați și verificați"


def _size(n: float) -> str:
    for unit in ("B", "KB", "MB"):
        if n < 1024:
            return f"{n:.0f} {unit}" if unit == "B" else f"{n:.1f} {unit}"
        n /= 1024
    return f"{n:.2f} GB"


def is_archive(path: str) -> bool:
    try:
        with open(path, "rb") as fh:
            return fh.read(4) == engine.MAGIC
    except OSError:
        return False


def free_path(path: str) -> str:
    """Prima cale libera: nume.ext, nume (2).ext, nume (3).ext ..."""
    if not os.path.lexists(path):
        return path
    stem, ext = os.path.splitext(path)
    if stem.endswith(".tar") and ext == ".bshk":
        stem, ext = stem[:-4], ".tar.bshk"
    k = 2
    while os.path.lexists(f"{stem} ({k}){ext}"):
        k += 1
    return f"{stem} ({k}){ext}"


def _whole_seconds(ti: tarfile.TarInfo) -> tarfile.TarInfo:
    """Secunde intregi, ca in bs_quick.c: altfel tarfile scrie cate un antet PAX in plus (1 KB) pentru fiecare fisier."""
    ti.mtime = int(ti.mtime)
    return ti


def _tar_folder(folder: str, dest: str) -> int:
    """Folderul devine un singur fisier tar NECOMPRIMAT; comprimarea o face apoi algoritmul ales.
    Intoarce marimea reala a folderului (suma fisierelor)."""
    total = 0
    with tarfile.open(dest, "w", format=tarfile.PAX_FORMAT, pax_headers={"comment": FOLDER_MARK}) as tf:
        base = os.path.basename(folder)
        for root, dirs, files in os.walk(folder):
            dirs.sort()
            for fn in sorted(dirs) + sorted(files):
                full = os.path.join(root, fn)
                if os.path.islink(full) or not (os.path.isdir(full) or os.path.isfile(full)):
                    continue                              # legaturi si fisiere speciale: sarite
                if os.path.isfile(full):
                    total += os.path.getsize(full)
                    if total > MAX_FOLDER:
                        raise ValueError("Folderul depășește 2 GB; comprimați-l pe bucăți.")
                tf.add(full, arcname=os.path.join(base, os.path.relpath(full, folder)), recursive=False, filter=_whole_seconds)
    return total


MANY_NAME = "Arhivă.tar"                   # numele arhivei cu mai multe elemente (ca „Archive.zip”)


def _tar_items(paths: list[str], dest: str) -> int:
    """Mai multe elemente in acelasi tar marcat, fiecare in varf cu numele lui (ca tar_items din bs_quick.c).
    La restaurare intra toate intr-un folder nou cu numele arhivei. Intoarce suma fisierelor."""
    names = [os.path.basename(p) for p in paths]
    dup = next((n for i, n in enumerate(names) if n in names[:i]), None)
    if dup:
        raise ValueError(f"Două elemente au același nume: {dup}")
    total = 0
    with tarfile.open(dest, "w", format=tarfile.PAX_FORMAT, pax_headers={"comment": FOLDER_MARK}) as tf:
        for p, base in zip(paths, names):
            if os.path.isdir(p):
                tf.add(p, arcname=base, recursive=False, filter=_whole_seconds)
                for root, dirs, files in os.walk(p):
                    dirs.sort()
                    for fn in sorted(dirs) + sorted(files):
                        full = os.path.join(root, fn)
                        if os.path.islink(full) or not (os.path.isdir(full) or os.path.isfile(full)):
                            continue
                        if os.path.isfile(full):
                            total += os.path.getsize(full)
                        tf.add(full, arcname=os.path.join(base, os.path.relpath(full, p)), recursive=False,
                               filter=_whole_seconds)
            else:
                total += os.path.getsize(p)
                tf.add(p, arcname=base, recursive=False, filter=_whole_seconds)
            if total > MAX_FOLDER:
                raise ValueError("Fișierele depășesc 2 GB; comprimați-le pe bucăți.")
    return total


def fast_config(folder: bool) -> Config | None:
    """Metoda actiunii rapide (clic dreapta), fara masurare: aceeasi ca bs_pack_fast din bs_quick.c."""
    if "sca" not in registry.ALGORITHMS:
        return None
    if folder and "tar-split" in registry.TRANSFORMS:
        return Config("sca", {}, [("tar-split", {})])
    return Config("sca")


def pack(path: str, objective: str = "echilibrat", password: str | None = None, budget: float = 8.0,
         say=lambda text: None) -> Outcome:
    return pack_many([path], objective, password, budget, say)


def pack_fast(paths: list[str], password: str | None = None, say=lambda text: None) -> Outcome:
    return pack_many(paths, password=password, say=say, fast=True)


def pack_many(paths: list[str], objective: str = "echilibrat", password: str | None = None, budget: float = 8.0,
              say=lambda text: None, fast: bool = False, name_out: str | None = None) -> Outcome:
    paths = list(dict.fromkeys(os.path.abspath(p).rstrip("/\\") or os.path.abspath(p) for p in paths))   # fara dubluri
    if not paths:
        raise ValueError("Nimic de comprimat")
    for p in paths:
        if not os.path.exists(p):
            raise ValueError(f"Nu există: {p}")
    path = paths[0]
    with tempfile.TemporaryDirectory() as tmp:
        work, name = path, os.path.basename(path)
        folder = len(paths) > 1 or os.path.isdir(path)
        if len(paths) > 1:
            name = MANY_NAME
            work = os.path.join(tmp, name)
            say("Adun fișierele într-o singură arhivă...")
            original = _tar_items(paths, work)
        elif folder:
            name = os.path.basename(path) + ".tar"
            work = os.path.join(tmp, name)
            say("Adun fișierele din folder...")
            original = _tar_folder(path, work)
        else:
            original = os.path.getsize(work)
        cfg = fast_config(folder) if fast else None
        if cfg is not None and not folder and original:      # asistentul decide, fara masurare (ca bs_quick.c)
            from . import asistent, detect
            pf = detect.inspect_file(work, name)
            t = asistent.trasaturi(asistent.proba(work, original), original, pf.stride)
            if pf.compressed or asistent.stocheaza(t):
                cfg = Config("store")
            elif 1 < pf.stride <= 1 << 24:
                cfg = Config("sca", {"stride": pf.stride})
        if os.path.getsize(work) == 0:
            cfg, reason = Config("store"), "Fișier gol."
        elif cfg is not None:
            reason = "Acțiune rapidă: SCA direct, fără măsurarea celorlalți algoritmi."
        else:
            say("Măsor algoritmii pe conținut...")
            res = advisor.analyze(work, name=name, objective=objective, budget=budget)
            if not res["recommended"]:
                raise ValueError("Niciun algoritm nu a reușit pe acest fișier.")
            cfg, reason = Config.from_dict(res["recommended"]["config"]), res["reason"]
        say(f"Comprim cu {cfg.label} și verific...")
        src = engine.load_source(work, name=name, kind="file")
        r = engine.run(src, cfg, password=password)
        if r.error or not r.verified:
            raise ValueError(r.error or "Verificarea după comprimare a eșuat; nu am scris nimic.")
        r, reason = _keep_original_size(src, r, folder, original, password, reason, say)
    fn = name + ".bshk"
    if name_out and engine.safe_name(name_out):                  # numele ales in fereastra „Comprima”
        fn = engine.safe_name(name_out)
        fn = fn if fn.lower().endswith(".bshk") else fn + ".bshk"
    out = free_path(os.path.join(os.path.dirname(path), fn))
    _write_new(out, r.archive)
    return Outcome("comprimat", os.path.dirname(path) if len(paths) > 1 else path, out, original, r.archive_len,
                   r.label, reason)


def folder_files_total(data: bytes) -> int:
    """Marimea reala a unui folder impachetat de BitShrink (suma fisierelor din tar); -1 daca datele nu sunt unul."""
    if not _folder_tar(data):
        return -1
    try:
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as tf:
            return sum(m.size for m in tf.getmembers() if m.isfile())
    except (tarfile.TarError, EOFError, OSError):
        return -1


def keep_size_candidates(folder: bool) -> list[Config]:
    """Variantele care pastreaza marimea originala (ca keep_original_size din bs_quick.c)."""
    out = []
    if folder and "sca" in registry.ALGORITHMS and "tar-split" in registry.TRANSFORMS:
        out.append(Config("sca", {}, [("tar-split", {})]))   # antetele tar comprimate, continutul stocat
    out.append(Config("store"))
    return out


def _keep_original_size(src, r, folder: bool, original: int, password, reason: str, say):
    """Daca arhiva ar iesi mai mare decat originalul, ramane cea mai mica varianta care pastreaza marimea."""
    if r.archive_len <= original or not src.raw:
        return r, reason
    say("Arhiva ar ieși mai mare decât originalul; încerc să păstrez dimensiunea...")
    for cfg in keep_size_candidates(folder):
        if cfg.label == r.label:                          # aceeasi metoda ca prima incercare: nu se repeta
            continue
        r2 = engine.run(src, cfg, password=password)
        if not r2.error and r2.verified and r2.archive_len < r.archive_len:
            r = r2
    extra = r.archive_len - original
    note = (f"Conținutul nu se mai poate micșora (e deja comprimat); arhiva păstrează dimensiunea originală "
            f"(+{extra} octeți: numele, eticheta SHA-256{' și structura folderului' if folder else ''}).") if extra > 0 else reason
    return r, note


def _write_new(path: str, data: bytes) -> None:
    part = path + ".partial"
    with open(part, "wb") as fh:
        fh.write(data)
    os.replace(part, path)


def _folder_tar(data: bytes) -> bool:
    try:
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as tf:
            tf.next()
            return tf.pax_headers.get("comment") == FOLDER_MARK
    except (tarfile.TarError, EOFError, OSError):
        return False


def _stem(path: str) -> str:
    """Numele arhivei fara „.bshk” si „.tar” (folderul nou primeste numele fisierului arhiva, ca la .zip)."""
    stem = os.path.basename(path)
    for ext in (".bshk", ".tar"):
        stem = stem[:-len(ext)] if stem.lower().endswith(ext) and len(stem) > len(ext) else stem
    return engine.safe_name(stem) or "Arhivă"


def _restored(path: str, password):
    with open(path, "rb") as fh:
        blob = fh.read()
    src, header, _ = engine.decompress(blob, password=password)
    with tempfile.TemporaryDirectory() as tmp:
        data, name = engine.restored_bytes(src, tmp)
    name = engine.safe_name(name) or "fisier"
    folder = src.kind == "file" and name.endswith(".tar") and hasattr(tarfile, "data_filter") and _folder_tar(data)
    return blob, data, name, folder, header


def _sel_ok(rel: str, entries) -> bool:
    return not entries or any(not e or rel == e or rel.startswith(e.rstrip("/") + "/") for e in entries)


def unpack(path: str, password: str | None = None, say=lambda text: None, dest: str | None = None,
           subfolder: bool = False, entries: list[str] | None = None, strip: str = "") -> Outcome:
    """Restaurarea, ca in WinRAR (aceleasi reguli ca restore_ex din bs_quick.c): dest = folderul ales (implicit
    langa arhiva), subfolder = totul intr-un folder nou cu numele arhivei, entries = doar elementele alese (cai cu
    „/”), strip = folderul din arhiva in care se afla utilizatorul. Nimic nu se suprascrie."""
    path = os.path.abspath(path)
    base = os.path.abspath(dest) if dest else os.path.dirname(path)
    if not os.path.isdir(base):
        raise ValueError(f"Folderul de destinație nu există: {base}")
    say("Restaurez și verific...")
    blob, data, name, folder, _ = _restored(path, password)
    entries = [e.strip("/") for e in (entries or []) if e is not None]
    strip = (strip or "").strip("/")
    if subfolder:
        base = free_path(os.path.join(base, _stem(path)))
        os.mkdir(base)
    if folder:
        with tempfile.TemporaryDirectory(dir=base) as stage:          # extragere sigura, apoi mutare
            with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as tf:
                members = []
                for m in tf.getmembers():
                    rel = m.name.strip("/")
                    if not (m.isfile() or m.isdir()) or not _sel_ok(rel, entries):
                        continue
                    if strip:
                        if not rel.startswith(strip + "/"):
                            continue
                        m.name = rel[len(strip) + 1:]
                    members.append(m)
                tf.extractall(stage, members=members, filter="data")   # fara cai absolute, "..", legaturi in afara
            items = sorted(os.listdir(stage))
            if not items:
                raise ValueError("Nimic de extras din selecție")
            if len(items) == 1 or subfolder or entries:
                outs = []
                for it in items:
                    dst = free_path(os.path.join(base, it))
                    os.replace(os.path.join(stage, it), dst)
                    outs.append(dst)
                out = outs[0] if len(outs) == 1 else base
            else:                                                     # toata arhiva, mai multe elemente in varf
                out = free_path(os.path.join(base, _stem(path)))
                os.mkdir(out)
                for it in items:
                    os.replace(os.path.join(stage, it), os.path.join(out, it))
        return Outcome("restaurat", path, base if subfolder else out, len(blob), len(data))
    out = free_path(os.path.join(base, name))
    _write_new(out, data)
    return Outcome("restaurat", path, base if subfolder else out, len(blob), len(data))


def contents(path: str, password: str | None = None) -> dict:
    """Ce contine o arhiva (ca bs_archive_contents din bs_quick.c)."""
    path = os.path.abspath(path)
    blob, data, name, folder, header = _restored(path, password)
    entries = []
    if folder:
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as tf:
            for m in tf.getmembers():
                if m.isfile() or m.isdir():
                    entries.append({"path": m.name.strip("/"), "size": m.size if m.isfile() else 0,
                                    "dir": m.isdir(), "mtime": int(m.mtime)})
    else:
        entries.append({"path": name, "size": len(data), "dir": False, "mtime": 0})
    return {"path": path, "name": os.path.basename(path), "kind": "folder" if folder else "file",
            "archive_bytes": len(blob), "total": sum(e["size"] for e in entries), "algo": header["algo"]["key"],
            "protected": "auth" in header, "entries": entries}


def handle(path: str, password: str | None = None, objective: str = "echilibrat", say=lambda text: None) -> Outcome:
    if os.path.isfile(path) and is_archive(path):
        return unpack(path, password, say)
    return pack(path, objective, password, say=say)
