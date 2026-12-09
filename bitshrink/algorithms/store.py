"""Stocare fara compresie: linia de baza si raspunsul corect pe date incompresibile."""
from ..registry import Algorithm, CompressResult, Segment, register_algorithm


@register_algorithm
class Stocare(Algorithm):
    key = "store"
    name = "Stocare (referinta)"
    family = "Referinta"
    description = "Copiaza datele neschimbate: linia de baza fata de care se compara ceilalti."
    why_not_greedy = "Nu ia nicio decizie."
    params = {}

    def max_decoded(self, comp_len, params):
        return comp_len

    def compress(self, data, params, trace_limit=0):
        segs = [Segment(i, 1, "octet", 8.0) for i in range(min(len(data), trace_limit))] if trace_limit else None
        return CompressResult(bytes(data), {}, segs)

    def decompress(self, comp, out_len, params):
        if len(comp) != out_len:
            raise ValueError("Stocare: lungime gresita")
        return bytes(comp)
