"""Registrul de plugin-uri: algoritmi de compresie si transformari.

Arhitectura este DINAMICA: la pornire se importa automat
  * toate modulele din  bitshrink/algorithms/   si  bitshrink/transforms/
  * toate fisierele .py din folderul  plugins/  din radacina proiectului
(fisierele care incep cu "_" sunt ignorate, ex. _template.py).

Un modul se inregistreaza singur cu decoratorii @register_algorithm sau
@register_transform. Interfata grafica si linia de comanda citesc registrul,
deci un algoritm nou apare peste tot fara alte modificari de cod.
"""
from __future__ import annotations

import importlib
import importlib.util
import os
import pkgutil
import sys
import traceback
from dataclasses import dataclass, field
from typing import Any


# ------------------------------------------------------------- parametri
@dataclass
class Param:
    """Descrierea unui parametru reglabil; UI-ul genereaza automat controlul."""
    default: Any
    label: str = ""
    help: str = ""
    min: float | None = None
    max: float | None = None
    step: float | None = None
    choices: list | None = None

    def validate(self, value):
        if self.choices is not None and value not in self.choices:
            raise ValueError(f"Valoare invalida '{value}', alegeti din {self.choices}")
        if isinstance(self.default, bool):
            return bool(value)
        if isinstance(self.default, int):
            value = int(value)
        elif isinstance(self.default, float):
            value = float(value)
        if self.min is not None and value < self.min:
            raise ValueError(f"'{self.label}' trebuie >= {self.min}")
        if self.max is not None and value > self.max:
            raise ValueError(f"'{self.label}' trebuie <= {self.max}")
        return value


def resolve_params(spec: dict[str, Param], given: dict | None) -> dict:
    given = given or {}
    unknown = set(given) - set(spec)
    if unknown:
        raise ValueError(f"Parametri necunoscuti: {sorted(unknown)}")
    return {k: p.validate(given.get(k, p.default)) for k, p in spec.items()}


# ------------------------------------------------------------- rezultate
@dataclass
class Segment:
    """O decizie a algoritmului: ce bucata din intrare acopera si cat costa.
    Folosit pentru vizualizarea "cum gandeste algoritmul"."""
    start: int
    length: int
    kind: str          # ex. "literal", "copiere", "repetitie", "fraza", "octet"
    bits: float


@dataclass
class CompressResult:
    data: bytes
    stats: dict = field(default_factory=dict)
    segments: list[Segment] | None = None


# ------------------------------------------------------------- clase de baza
class Algorithm:
    """Clasa de baza pentru un algoritm de compresie fara pierderi.

    Atribute de clasa:
        key          identificator unic, scris in arhiva (nu-l schimbati!)
        name         numele afisat
        family       ex. "Dictionar", "Statistic", "Repetitii"
        description  o fraza despre idee
        why_not_greedy  de ce nu e greedy (afisat in UI)
        params       dict nume -> Param
    """
    key: str = ""
    name: str = ""
    family: str = "Altele"
    description: str = ""
    why_not_greedy: str = ""
    params: dict[str, Param] = {}
    # valorile parametrilor nou adaugati pentru arhivele scrise INAINTE de ei (antetul nu ii contine)
    legacy_params: dict = {}

    def compress(self, data: bytes, params: dict, trace_limit: int = 0) -> CompressResult:
        raise NotImplementedError

    def max_decoded(self, comp_len: int, params: dict) -> int | None:
        """Cati octeti poate produce, teoretic, un flux de comp_len octeti.
        Protejeaza decodorul de arhive care declara dimensiuni imposibile.
        None = fara limita cunoscuta."""
        return None

    def tuned_for(self, chain_keys: list[str], meta: dict) -> dict:
        """Valori implicite mai bune pentru un lant sau tip de date anume."""
        return {}

    def decompress(self, comp: bytes, out_len: int, params: dict) -> bytes:
        raise NotImplementedError


class Transform:
    """Transformare reversibila aplicata inainte de algoritm (ex. BWT, filtre).

    kinds: tipurile de date pe care are sens ("file", "image", "video").
    forward returneaza (date_noi, info); info se salveaza in arhiva si se
    primeste inapoi la inverse.
    """
    key: str = ""
    name: str = ""
    short: str = ""          # eticheta scurta in grafice (implicit = name)
    kinds: set = {"file", "image", "video"}
    description: str = ""
    params: dict[str, Param] = {}

    def forward(self, data: bytes, meta: dict, params: dict) -> tuple[bytes, dict]:
        raise NotImplementedError

    def inverse(self, data: bytes, meta: dict, params: dict, info: dict) -> bytes:
        raise NotImplementedError


# ------------------------------------------------------------- registru
ALGORITHMS: dict[str, Algorithm] = {}
TRANSFORMS: dict[str, Transform] = {}
LOAD_ERRORS: dict[str, str] = {}      # modul -> eroare (afisata in UI)
_SOURCES: dict[str, str] = {}         # cheie -> modulul care a inregistrat-o


def _check_unique(prefix: str, inst, cls) -> None:
    if not inst.key:
        raise ValueError(f"{cls.__name__}: lipseste atributul 'key'")
    owner = _SOURCES.get(prefix + inst.key)
    if owner is not None and owner != cls.__module__:
        raise ValueError(f"Cheia '{inst.key}' este deja inregistrata de {owner}")


def register_algorithm(cls):
    inst = cls()
    _check_unique("a:", inst, cls)
    ALGORITHMS[inst.key] = inst
    _SOURCES["a:" + inst.key] = cls.__module__
    return cls


def register_transform(cls):
    inst = cls()
    _check_unique("t:", inst, cls)
    TRANSFORMS[inst.key] = inst
    _SOURCES["t:" + inst.key] = cls.__module__
    return cls


def source_of(kind: str, key: str) -> str:
    return _SOURCES.get(f"{kind}:{key}", "?")


PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLUGIN_DIR = os.path.join(PROJECT_ROOT, "plugins")


def discover(reload: bool = False) -> None:
    """Importa (sau reimporta) toate plugin-urile."""
    if reload:
        ALGORITHMS.clear()
        TRANSFORMS.clear()
        LOAD_ERRORS.clear()
        _SOURCES.clear()
    for pkg_name in ("bitshrink.algorithms", "bitshrink.transforms"):
        pkg = importlib.import_module(pkg_name)
        for mod in pkgutil.iter_modules(pkg.__path__):
            if mod.name.startswith("_"):
                continue
            full = f"{pkg_name}.{mod.name}"
            try:
                if reload and full in sys.modules:
                    importlib.reload(sys.modules[full])
                else:
                    importlib.import_module(full)
            except Exception:
                LOAD_ERRORS[full] = traceback.format_exc(limit=3)
    # serviciul public nu incarca plugin-uri externe (cod arbitrar)
    if os.path.isdir(PLUGIN_DIR) and not os.environ.get("BITSHRINK_NO_PLUGINS"):
        for fn in sorted(os.listdir(PLUGIN_DIR)):
            if not fn.endswith(".py") or fn.startswith("_"):
                continue
            name = "bitshrink_plugin_" + fn[:-3]
            try:
                spec = importlib.util.spec_from_file_location(name, os.path.join(PLUGIN_DIR, fn))
                module = importlib.util.module_from_spec(spec)
                sys.modules[name] = module
                spec.loader.exec_module(module)
            except Exception:
                LOAD_ERRORS["plugins/" + fn] = traceback.format_exc(limit=3)


def transforms_for(kind: str) -> dict[str, Transform]:
    return {k: t for k, t in TRANSFORMS.items() if kind in t.kinds}
