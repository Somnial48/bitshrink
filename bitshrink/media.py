"""Incarcarea si salvarea datelor: imagini (planar) si video.

Modul "pixeli" restaureaza imaginea/cadrele, nu fisierul original octet cu octet.
Daca imaginea nu poate fi reprezentata exact, se ridica NotRepresentable, iar
apelantul trece pe modul "octeti". La iesire nu se foloseste niciun format care
ar aplica Huffman: PNG-ul e scris cu blocuri stocate (nivel 0, fara compresie).
"""
import io
import os

import numpy as np

IMAGE_EXT = {".png", ".bmp", ".tif", ".tiff", ".jpg", ".jpeg", ".gif", ".webp", ".ppm", ".pgm", ".pnm"}
VIDEO_EXT = {".mp4", ".avi", ".mov", ".mkv", ".webm", ".mpg", ".mpeg", ".m4v", ".wmv", ".y4m"}
MAX_PIXEL_BYTES = 4 * 1024 ** 3


class NotRepresentable(ValueError):
    """Imaginea/video-ul ar pierde informatie in reprezentarea pe 8 biti."""


def detect_kind(name: str) -> str:
    ext = os.path.splitext(name)[1].lower()
    if ext in IMAGE_EXT:
        return "image"
    if ext in VIDEO_EXT:
        return "video"
    return "file"


def load_image(path: str):
    from PIL import Image
    img = Image.open(path)
    if getattr(img, "n_frames", 1) > 1:
        raise NotRepresentable(f"Imagine cu {img.n_frames} cadre: doar primul ar fi pastrat.")
    img.load()
    fmt = img.format or os.path.splitext(path)[1][1:].upper()
    if img.mode not in ("RGB", "RGBA", "L"):
        if img.mode in ("I;16", "I;16B", "I;16L", "I;16N", "I", "F", "CMYK", "LAB", "HSV"):
            raise NotRepresentable(f"Modul de culoare {img.mode} nu incape exact pe 8 biti/canal RGB.")
        if img.mode in ("LA", "PA") or (img.mode == "P" and "transparency" in img.info):
            img = img.convert("RGBA")
        elif img.mode == "1":
            img = img.convert("L")
        else:
            img = img.convert("RGB")
    arr = np.asarray(img, dtype=np.uint8)
    if arr.ndim == 2:
        arr = arr[:, :, None]
    h, w, c = arr.shape
    planar = np.ascontiguousarray(arr.transpose(2, 0, 1))     # canale separate: (c, h, w)
    return planar.tobytes(), {"shape": [c, h, w], "mode": img.mode, "source_format": fmt}


def image_bytes(raw: bytes, meta: dict) -> bytes:
    """Imaginea restaurata ca PNG necomprimat (nivel 0: fara Deflate cu Huffman)."""
    from PIL import Image
    c, h, w = meta["shape"]
    arr = np.frombuffer(raw, dtype=np.uint8).reshape(c, h, w).transpose(1, 2, 0)
    if c not in (1, 3, 4):
        raise ValueError("Numar de canale nesuportat")
    img = Image.fromarray(np.ascontiguousarray(arr[:, :, 0] if c == 1 else arr))
    buf = io.BytesIO()
    img.save(buf, "PNG", compress_level=0)
    return buf.getvalue()


def load_video(path: str, max_frames: int | None = None, max_bytes: int = MAX_PIXEL_BYTES):
    """Cadrele decodate. max_frames=None le ia pe toate; cu limita, sursa e marcata partiala."""
    try:
        import cv2
    except ImportError as e:
        raise RuntimeError("Pentru video instalati opencv-python:  pip install opencv-python") from e
    cap = cv2.VideoCapture(path)
    if not cap.isOpened():
        raise RuntimeError("Nu pot deschide fisierul video")
    fps = cap.get(cv2.CAP_PROP_FPS) or 25.0
    frames, used, more = [], 0, False
    try:
        while True:
            ok, fr = cap.read()
            if not ok:
                break
            if max_frames is not None and len(frames) >= max_frames:
                more = True
                break
            if frames and fr.shape != frames[0].shape[1:] + (3,):
                raise RuntimeError("Cadre cu dimensiuni diferite")
            used += fr.size
            if used > max_bytes:
                raise RuntimeError(f"Cadrele decodate depasesc {max_bytes / 1024 ** 3:.0f} GB; "
                                   "folositi modul octeti sau un video mai scurt.")
            frames.append(np.ascontiguousarray(fr.transpose(2, 0, 1)))   # (3, h, w) BGR
    finally:
        cap.release()
    if not frames:
        raise RuntimeError("Fisierul video nu contine cadre citibile")
    _, h, w = frames[0].shape
    meta = {"shape": [len(frames), 3, h, w], "fps": float(fps)}
    if more:
        meta["cadre_partiale"] = True
    return np.stack(frames).tobytes(), meta


def video_file(raw: bytes, meta: dict, out_path: str) -> str:
    """Scrie video restaurat fara pierderi (FFV1/.mkv) sau un folder de cadre BMP."""
    import cv2
    f, _, h, w = meta["shape"]
    frames = np.frombuffer(raw, dtype=np.uint8).reshape(meta["shape"])
    base = os.path.splitext(out_path)[0] if out_path.endswith(".mkv") else out_path
    mkv = base + ".mkv"
    try:
        wr = cv2.VideoWriter(mkv, cv2.VideoWriter_fourcc(*"FFV1"), meta.get("fps", 25.0), (w, h))
        if wr.isOpened():
            for fr in frames:
                wr.write(np.ascontiguousarray(fr.transpose(1, 2, 0)))
            wr.release()
            if os.path.exists(mkv) and os.path.getsize(mkv) > 0:
                return mkv
    except Exception:                                            # noqa: BLE001
        pass
    folder = base + "_cadre"
    os.makedirs(folder, exist_ok=True)
    for k, fr in enumerate(frames):
        cv2.imwrite(os.path.join(folder, f"cadru_{k:05d}.bmp"), np.ascontiguousarray(fr.transpose(1, 2, 0)))
    return folder


def frame_preview(raw: bytes, meta: dict, index: int = 0) -> np.ndarray:
    """Un cadru video ca imagine RGB (h, w, 3) pentru afisare."""
    fr = np.frombuffer(raw, dtype=np.uint8).reshape(meta["shape"])[index]
    return np.ascontiguousarray(fr.transpose(1, 2, 0)[:, :, ::-1])


def image_preview(raw: bytes, meta: dict) -> np.ndarray:
    c, h, w = meta["shape"]
    arr = np.frombuffer(raw, dtype=np.uint8).reshape(c, h, w).transpose(1, 2, 0)
    return np.ascontiguousarray(arr[:, :, 0] if c == 1 else arr[:, :, :3])
