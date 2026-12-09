"""Asistentul: un „mini AI” care invata din fisiere deja masurate ce metoda castiga pe ce fel de date.

Ce face: pentru un fisier nou calculeaza cateva trasaturi ieftine (pe cel mult 64 KiB din el) si cauta
fisierele cele mai asemanatoare din setul de antrenare (k vecini cei mai apropiati). Metodele care au iesit
cele mai bune la vecini sunt singurele masurate apoi pe fisier (in loc de toate), iar actiunea rapida (clic
dreapta) alege direct, fara nicio masurare, intre stocare si SCA.

Setul de antrenare (bitshrink/asistent_date.py) e GENERAT de scripts/antreneaza_asistent.py: contine doar
trasaturile si costurile relative ale metodelor, nu si continutul fisierelor. Totul e aritmetica pe intregi,
identica in native/lib/bs_advisor.c (bs_asistent_*), deci Python si C aleg la fel.
"""
from __future__ import annotations

try:
    from .asistent_date import CANDIDATI, DATE, PONDERI
except ImportError:                                       # setul nu a fost generat inca
    CANDIDATI, DATE, PONDERI = [], [], []

PROBA = 32 * 1024                                         # inceputul si mijlocul fisierului, cate 32 KiB
MIC = 256 * 1024                                          # sub atat analiza masoara tot (ieftin si exact)
K = 7                                                     # vecini
NUME = ["octeti distincti", "top 16", "zerouri", "text", "variatie mica", "repetitii", "predictibil", "pas", "marime"]


def proba(path: str, size: int) -> bytes:
    with open(path, "rb") as fh:
        if size <= 2 * PROBA:
            return fh.read()
        a = fh.read(PROBA)
        fh.seek(size // 2)
        return a + fh.read(PROBA)


def trasaturi(d: bytes, size: int, stride: int) -> list[int]:
    """9 numere intregi (la mie, in afara de primul si ultimul): aceleasi in bs_asistent_trasaturi (C)."""
    n = len(d)
    if n == 0:
        return [0, 0, 0, 0, 0, 0, 0, 1000 if stride > 1 else 0, size.bit_length() * 100]
    f = [0] * 256
    for b in d:
        f[b] += 1
    distinct = sum(1 for c in f if c)
    top16 = sum(sorted(f, reverse=True)[:16])
    text = sum(f[c] for c in range(32, 127)) + f[9] + f[10] + f[13]
    seen = bytearray(1 << 17)                             # 2^20 biti: putine coliziuni pe 64 KiB
    smooth = rep = hit = 0
    pred = [-1] * 256
    prev, h = 0, 0
    for i, b in enumerate(d):
        if i:
            if abs(b - prev) < 8:
                smooth += 1
            if pred[prev] == b:
                hit += 1
            pred[prev] = b
        h = ((h << 8) | b) & 0xFFFFFFFF
        if i >= 3:
            k = ((h * 2654435761) & 0xFFFFFFFF) >> 12
            if seen[k >> 3] >> (k & 7) & 1:
                rep += 1
            seen[k >> 3] |= 1 << (k & 7)
        prev = b
    q = lambda v: v * 1000 // n                           # noqa: E731
    return [distinct, q(top16), q(f[0]), q(text), q(smooth), q(rep), q(hit), 1000 if stride > 1 else 0,
            size.bit_length() * 100]


def vecini(t: list[int], k: int = K) -> list[int]:
    """Indicii celor mai apropiati k vecini (distanta L1 ponderata, egalitate: indicele mai mic)."""
    dist = [(sum(w * abs(a - b) for w, a, b in zip(PONDERI, t, row[0])), i) for i, row in enumerate(DATE)]
    dist.sort()
    return [i for _, i in dist[:k]]


def clasament(t: list[int]) -> list[tuple[int, int]]:
    """(scor, indice candidat), crescator: scorul = suma costurilor relative (la mie) la vecini."""
    if not DATE:
        return []
    vs = vecini(t)
    return sorted((sum(DATE[v][1][c] for v in vs), c) for c in range(len(CANDIDATI)))


def lista_scurta(t: list[int], n: int) -> list[str]:
    """Etichetele (cheile CANDIDATI) celor mai promitatoare n metode."""
    return [CANDIDATI[c] for _, c in clasament(t)[:n]]


def stocheaza(t: list[int]) -> bool:
    """Actiunea rapida: la vecini stocarea iese la cel mult 0,5% de cea mai buna metoda (continut deja comprimat)?
    Atunci nu se mai ruleaza SCA: stocarea e de zeci de ori mai rapida, cu aceeasi marime."""
    cl = clasament(t)
    if not cl or "store" not in CANDIDATI:
        return False
    store = next(s for s, c in cl if CANDIDATI[c] == "store")
    return store * 1000 <= cl[0][0] * 1005
