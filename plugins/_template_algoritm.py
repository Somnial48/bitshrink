"""SABLON pentru un algoritm nou.

1. Copiati acest fisier in  plugins/  cu un nume FARA "_" la inceput,
   ex.  plugins/algoritmul_meu.py
2. Schimbati key / name / description si implementati compress + decompress.
3. Reporniti aplicatia sau apasati "Reincarca plugin-urile" in pagina
   "Algoritmi & plugin-uri". Algoritmul apare automat in toate comparatiile,
   in comprimare/decomprimare si in linia de comanda.

Reguli:
  * decompress(compress(x)) trebuie sa dea EXACT x (testul de integritate
    SHA-256 din aplicatie verifica asta la fiecare rulare);
  * tot ce trebuie decodorului se transmite prin `params` (salvati in arhiva)
    sau prin datele comprimate;
  * `segments` este optional: lista de Segment(start, lungime, tip, biti)
    pentru primii `trace_limit` octeti -> apare in tab-ul "Cum gandeste".
"""
from bitshrink.registry import Algorithm, CompressResult, Param, Segment, register_algorithm


# @register_algorithm            # <- decomentati in copia voastra
class AlgoritmulMeu(Algorithm):
    key = "algoritmul-meu"       # unic, apare in arhiva: nu-l mai schimbati dupa
    name = "Algoritmul meu"
    family = "Altele"            # "Dictionar", "Statistic", "Repetitii", ...
    description = "O fraza despre idee."
    why_not_greedy = "De ce decizia nu este luata greedy."
    params = {
        "nivel": Param(5, "Nivel", "Explicatie afisata in UI.", min=1, max=9, step=1),
    }

    def compress(self, data: bytes, params: dict, trace_limit: int = 0) -> CompressResult:
        out = bytes(data)                                   # TODO: compresia reala
        segs = [Segment(i, 1, "octet", 8) for i in range(min(len(data), trace_limit))] if trace_limit else None
        return CompressResult(out, {"nivel_folosit": params["nivel"]}, segs)

    def decompress(self, comp: bytes, out_len: int, params: dict) -> bytes:
        return bytes(comp[:out_len])                         # TODO: inversul
