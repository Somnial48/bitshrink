"""Context mixing: mai multe modele de context prezic fiecare bit, iar o retea
logistica online le combina; urmeaza codare aritmetica binara.

Nu exista parsare si nici arbori de cod: fiecare bit costa -log2(p). Modelul de
potrivire nu copiaza nimic, doar propune bitul urmator ca intrare in amestec.
"""
from .. import native
from ..registry import Algorithm, CompressResult, Param, register_algorithm


if native.available():
    @register_algorithm
    class ContextMixing(Algorithm):
        key = "cm-mix"
        name = "Context mixing"
        family = "Statistic"
        description = "Modele de ordin 0-6, cuvinte, vecini 2D si potriviri, amestecate logistic; cel mai bun raport."
        why_not_greedy = ("Nu ia decizii de parsare: fiecare bit e prezis de toate modelele simultan, iar costul "
                          "este -log2(p). Nu construieste niciun cod de tip Huffman.")
        params = {
            "mem_bits": Param(22, "Memorie (biti)", "Intrari per tabel = 2^mem_bits (4 octeti fiecare).",
                              min=16, max=26, step=1),
            "stride": Param(0, "Distanta 2D", "Latimea randului (imagini, tabele binare); 0 = date liniare.",
                            min=0, max=1 << 24, step=1),
        }

        def max_decoded(self, comp_len, params):
            return (comp_len + 8) * 3200 + 1024

        def tuned_for(self, chain_keys, meta):
            shape = meta.get("shape") if meta else None
            return {"stride": int(shape[-1])} if shape and "video-mc" not in chain_keys else {}

        def compress(self, data, params, trace_limit=0):
            out, _, segs = native.compress("cm", data, (params["mem_bits"], params["stride"]), trace_limit, 0)
            return CompressResult(out, {"memorie_biti": params["mem_bits"], "distanta_2d": params["stride"]}, segs)

        def decompress(self, comp, out_len, params):
            return native.decompress("cm", comp, out_len, (params["mem_bits"], params["stride"]))
