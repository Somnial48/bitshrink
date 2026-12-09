"""LZ + codare aritmetica adaptiva cu parsing prin DRUM MINIM.

Fiecare pozitie din bloc e un nod. Muchiile (literal, copiere, repetarea uneia
dintre ultimele 3 distante) au preturi luate din statisticile trecerii anterioare;
drumul minim se recalculeaza la fiecare trecere. Bitii se scriu cu un range coder
adaptiv, deci nu exista coduri cu numar intreg de biti.
"""
from .. import native
from ..registry import Algorithm, CompressResult, Param, register_algorithm


if native.available():
    @register_algorithm
    class LZArith(Algorithm):
        key = "lz-arith"
        name = "LZ-aritmetic"
        family = "Dictionar"
        description = "Copieri si repetari de distante, parsing prin drum minim iterat, codare aritmetica adaptiva."
        why_not_greedy = ("Nu ia cea mai lunga potrivire: toate alegerile sunt muchii intr-un graf, iar drumul de cost "
                          "minim, recalculat cu preturi actualizate, decide parsarea.")
        params = {
            "window_bits": Param(24, "Fereastra (biti)", "Distanta maxima = 2^window_bits octeti.", min=12, max=30, step=1),
            "effort": Param(48, "Efort de cautare", "Candidati verificati pe pozitie.", min=1, max=1024, step=1),
            "nice_len": Param(128, "Lungime 'suficienta'", "Peste ea se pastreaza un singur candidat lung (viteza).",
                              min=8, max=273, step=1),
            "passes": Param(2, "Treceri", "De cate ori se recalculeaza drumul cu preturi noi.", min=1, max=6, step=1),
        }

        def max_decoded(self, comp_len, params):
            return (comp_len + 8) * 20000 + 1024

        def compress(self, data, params, trace_limit=0):
            args = (params["window_bits"], params["effort"], params["nice_len"], params["passes"])
            out, s, segs = native.compress("la", data, args, trace_limit, 3)
            return CompressResult(out, {"literali": s[0], "copieri": s[1], "repetari_distanta": s[2]}, segs)

        def decompress(self, comp, out_len, params):
            return native.decompress("la", comp, out_len, (params["window_bits"],))
