"""LZW cu FLEXIBLE PARSING (Matias & Sahinalp, 1999).

La fiecare pas se alege lungimea l care maximizeaza  l + L(i+l), unde L(j) e
cea mai lunga fraza din dictionar la pozitia j (lookahead de o fraza).

Atentie: aici dictionarul evolueaza odata cu parsarea, iar alegerile de acum
schimba frazele disponibile mai tarziu. Metoda ramane o euristica: nu garanteaza
minimul global de fraze (ex. b"bbbbabba": 6 fraze, minimul exact este 5) si
rezultatul depinde de date. Decodorul este LZW standard.
"""
from .. import native
from ..bitstream import BitReader, BitWriter
from ..registry import Algorithm, CompressResult, Param, Segment, register_algorithm


@register_algorithm
class LZWFlexible(Algorithm):
    key = "lzw-fp"
    name = "LZW-FP"
    family = "Dictionar"
    description = "Dictionar de fraze construit din date; flexible parsing (lookahead de o fraza)."
    why_not_greedy = ("LZW greedy ia mereu cea mai lunga fraza. Flexible parsing alege fraza dupa care "
                      "URMATOAREA ajunge cel mai departe (lookahead de o fraza, nu un optim garantat).")
    params = {
        "max_bits": Param(16, "Biti maximi pe cod", "Dimensiunea maxima a dictionarului = 2^max_bits.",
                          min=10, max=20, step=1),
    }

    def max_decoded(self, comp_len, params):
        # k coduri produc cel mult 1 + 2 + ... + k octeti; o fraza nu depaseste dictionarul
        k = comp_len + 1
        return min(k * (k + 1) // 2, k << params["max_bits"]) + 1024

    def compress(self, data, params, trace_limit=0):
        if native.available():
            out, st, segs = native.compress("lzw", data, (params["max_bits"],), trace_limit, 2)
            return CompressResult(out, {"fraze": st[0], "intrari_dictionar": st[1],
                                        "lungime_medie_fraza": round(len(data) / st[0], 2) if st[0] else 0}, segs)
        n = len(data)
        max_size = 1 << params["max_bits"]
        child: dict = {}
        depth = [1] * 256
        size, max_len = 256, 1
        bw = BitWriter()
        segs = [] if trace_limit else None

        def longest(i):
            if i >= n:
                return 0
            node, l, get = data[i], 1, child.get
            while i + l < n:
                nxt = get((node << 8) | data[i + l])
                if nxt is None:
                    break
                node, l = nxt, l + 1
            return l

        def code_of(i, l):
            node = data[i]
            for k in range(1, l):
                node = child[(node << 8) | data[i + k]]
            return node

        i, prev_code, phrases = 0, -1, 0
        while i < n:
            if prev_code >= 0 and size < max_size:
                key = (prev_code << 8) | data[i]
                if key not in child:
                    child[key] = size
                    ln = depth[prev_code] + 1
                    depth.append(ln)
                    max_len = max(max_len, ln)
                else:
                    depth.append(0)
                size += 1
            L = longest(i)
            best_l, best = L, L + longest(i + L)
            for l in range(L - 1, 0, -1):
                if l + max_len <= best:
                    break
                v = l + longest(i + l)
                if v > best:
                    best, best_l = v, l
            code = code_of(i, best_l)
            width = max(8, (size - 1).bit_length())
            bw.write(code, width)
            if segs is not None and i < trace_limit:
                segs.append(Segment(i, best_l, "fraza", width))
            prev_code = code
            i += best_l
            phrases += 1
        return CompressResult(bw.getvalue(), {
            "fraze": phrases, "intrari_dictionar": size,
            "lungime_medie_fraza": round(n / phrases, 2) if phrases else 0}, segs)

    def decompress(self, comp, out_len, params):
        if native.available():
            return native.decompress("lzw", comp, out_len, (params["max_bits"],))
        max_size = 1 << params["max_bits"]
        dec = [bytes([c]) for c in range(256)]
        br = BitReader(comp)
        out = bytearray()
        prev = None
        while len(out) < out_len:
            exp = len(dec) + (1 if prev is not None and len(dec) < max_size else 0)
            code = br.read(max(8, (exp - 1).bit_length()))
            if code < len(dec):
                cur = dec[code]
            elif code == len(dec) and prev is not None:
                cur = prev + prev[:1]
            else:
                raise ValueError("LZW: cod invalid (date corupte)")
            if prev is not None and len(dec) < max_size:
                dec.append(prev + cur[:1])
            out += cur
            prev = cur
        if len(out) != out_len:
            raise ValueError("LZW: lungime gresita")
        return bytes(out)
