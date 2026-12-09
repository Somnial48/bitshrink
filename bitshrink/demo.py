"""Seturi de date demonstrative, generate local (fara descarcari)."""
import glob
import os
import random

import numpy as np

from .engine import Source
from .registry import PROJECT_ROOT


def _project_text() -> bytes:
    parts = []
    for pat in ("*.md", "*.py", "bitshrink/*.py", "bitshrink/*/*.py"):
        for f in sorted(glob.glob(os.path.join(PROJECT_ROOT, pat))):
            with open(f, "rb") as fh:
                parts.append(fh.read())
    return b"\n".join(parts)


def _server_log(n_lines=4000) -> bytes:
    rnd = random.Random(42)
    paths = ["/index.html", "/api/v1/users", "/api/v1/orders", "/static/app.js", "/login", "/static/style.css"]
    agents = ["Mozilla/5.0 (Macintosh)", "Mozilla/5.0 (Windows NT 10.0)", "curl/8.4.0"]
    lines = []
    for i in range(n_lines):
        ip = f"192.168.{rnd.randint(0, 3)}.{rnd.randint(1, 254)}"
        lines.append(f'{ip} - - [09/Nov/2026:20:{(i // 60) % 60:02d}:{i % 60:02d} +0200] "GET {rnd.choice(paths)} '
                     f'HTTP/1.1" {rnd.choice([200, 200, 200, 304, 404])} {rnd.randint(200, 9000)} '
                     f'"{rnd.choice(agents)}"')
    return "\n".join(lines).encode()


def _sensor_csv(n=6000) -> bytes:
    t = np.arange(n)
    temp = 21 + 2 * np.sin(t / 300) + np.random.default_rng(1).normal(0, 0.05, n)
    rows = ["timp,temperatura"] + [f"{i},{v:.2f}" for i, v in zip(t, temp)]
    return "\n".join(rows).encode()


def _screen_image():
    h, w = 360, 640
    img = np.full((h, w, 3), 245, np.uint8)
    img[:40] = (40, 60, 120)
    for k in range(9):
        y = 60 + k * 32
        img[y:y + 22, 20:620] = (220 - k * 10, 230, 255 - k * 12)
        img[y + 6:y + 16, 30:30 + 40 + k * 50] = (30, 30, 30)
    img[300:340, 480:620] = (46, 160, 67)
    return img


def _photo_image():
    h, w = 300, 400
    y, x = np.mgrid[0:h, 0:w]
    a = np.stack([(x * 0.6) % 256, (y * 0.8) % 256, ((x + y) * 0.3) % 256], -1)
    a = a + np.random.default_rng(0).normal(0, 3, (h, w, 3))
    return np.clip(a, 0, 255).astype(np.uint8)


def _image_source(img: np.ndarray, name: str) -> Source:
    planar = np.ascontiguousarray(img.transpose(2, 0, 1))
    c, h, w = planar.shape
    raw = planar.tobytes()
    return Source(raw, "image", {"shape": [c, h, w], "mode": "RGB", "source_format": "generat"}, name, len(raw))


def _video_source(frames=24, h=120, w=160) -> Source:
    rng = np.random.default_rng(3)
    bg = (rng.integers(0, 40, (h, w, 3)) + 90).astype(np.uint8)
    out = []
    for f in range(frames):
        fr = bg.copy()
        cx, cy = 20 + f * 5, 60 + int(30 * np.sin(f / 4))
        yy, xx = np.ogrid[:h, :w]
        fr[(yy - cy) ** 2 + (xx - cx) ** 2 < 144] = (30, 80, 230)
        out.append(fr.transpose(2, 0, 1))
    raw = np.stack(out).tobytes()
    return Source(raw, "video", {"shape": [frames, 3, h, w], "fps": 12.0}, "minge.video", len(raw))


def _pan_source(frames=20, h=120, w=160) -> Source:
    """Camera care se misca: un caz pentru compararea transformarilor video."""
    rng = np.random.default_rng(5)
    world = rng.integers(0, 255, (h + 32, w + 64, 3)).astype(np.uint8)
    out = [world[8:8 + h, 2 * f:2 * f + w].transpose(2, 0, 1) for f in range(frames)]
    raw = np.stack(out).tobytes()
    return Source(raw, "video", {"shape": [frames, 3, h, w], "fps": 12.0}, "panoramare.video", len(raw))


DEMOS = {
    "Cod sursa + documentatie (text real)": lambda: Source(_project_text(), "file", {}, "bitshrink_sursa.txt", 0),
    "Log de server web (text repetitiv)": lambda: Source(_server_log(), "file", {}, "access.log", 0),
    "CSV senzor temperatura (numeric)": lambda: Source(_sensor_csv(), "file", {}, "senzor.csv", 0),
    "Date aleatoare (incompresibile)": lambda: Source(random.Random(7).randbytes(65536), "file", {}, "aleator.bin", 0),
    "Imagine: captura de ecran": lambda: _image_source(_screen_image(), "ecran.png"),
    "Imagine: degradeu cu zgomot (tip foto)": lambda: _image_source(_photo_image(), "degradeu.png"),
    "Video: minge in miscare (24 cadre)": lambda: _video_source(),
    "Video: camera care se misca (20 cadre)": lambda: _pan_source(),
}


def load_demo(name: str) -> Source:
    src = DEMOS[name]()
    if not src.source_bytes:
        src.source_bytes = len(src.raw)
    return src
