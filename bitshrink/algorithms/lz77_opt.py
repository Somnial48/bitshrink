"""LZ77 cu parsing BIT-OPTIMAL: drumul minim intr-un graf aciclic.

Fiecare pozitie i e un nod; un literal e muchia i->i+1, o copiere (L, D) e
muchia i->i+L; ponderea = numarul exact de biti. Arhiva = drumul minim 0->n
(Schuegraf & Heaps 1974; Ferragina, Nitto & Venturini 2013). Pastram doar
"muchiile maximale": pentru fiecare clasa de cost a lungimii, lungimea maxima,
realizata cu cea mai mica distanta.

Drumul este optim in graful CANDIDATILOR gasiti; `effort` si `nice_len` limiteaza
acest graf, deci optimul e exact doar relativ la el.

Codificare fixa (fara Huffman):
    literal : 0 + 8 biti
    copiere : 1 + gamma(L-2) + 5 biti clasa distantei s + (s-1) biti
"""
from .. import native
from ..bitstream import BitReader, BitWriter, gamma_len
from ..registry import Algorithm, CompressResult, Param, Segment, register_algorithm

MIN_MATCH, MAX_MATCH = 3, 258


def _class_max():
    out, k = [MIN_MATCH], 1
    while True:
        v = (1 << (k + 1)) - 1 + MIN_MATCH - 1
        if v >= MAX_MATCH:
            return out
        out.append(v)
        k += 1


CLASS_MAX = _class_max()


def _len_cost(L):
    return gamma_len(L - MIN_MATCH + 1)


def _dist_cost(d):
    return 5 + d.bit_length() - 1


def _match_len(data, p, i, maxl):
    if data[p:p + MIN_MATCH] != data[i:i + MIN_MATCH]:
        return 0
    lo, step = MIN_MATCH, MIN_MATCH
    while True:
        hi = min(lo + step, maxl)
        if data[p:p + hi] == data[i:i + hi]:
            lo = hi
            if hi == maxl:
                return maxl
            step *= 2
        else:
            break
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if data[p:p + mid] == data[i:i + mid]:
            lo = mid
        else:
            hi = mid
    return lo


@register_algorithm
class LZ77Optimal(Algorithm):
    key = "lz77-opt"
    name = "LZ77-optim"
    family = "Dictionar"
    description = "Copieri (lungime, distanta) din fereastra glisanta; parsing bit-optimal (drum minim in DAG)."
    why_not_greedy = ("Greedy ia mereu cea mai lunga potrivire. Aici fiecare literal/copiere are costul ei in "
                      "biti si se alege drumul cu cei mai putini biti pe tot fisierul.")
    params = {
        "window_bits": Param(16, "Fereastra (biti)", "Distanta maxima = 2^window_bits octeti.", min=10, max=20, step=1),
        "effort": Param(16, "Efort de cautare", "Cati candidati se verifica pe pozitie (mai mult = mai lent, "
                        "graf mai bogat).", min=1, max=256, step=1),
        "nice_len": Param(96, "Lungime 'suficienta'", "Peste ea nu se mai cauta in interiorul copierii (viteza).",
                          min=16, max=258, step=1),
    }

    def max_decoded(self, comp_len, params):
        return comp_len * 90 + 258

    def compress(self, data, params, trace_limit=0):
        if native.available():
            out, s, segs = native.compress("lz77", data, (params["window_bits"], params["effort"], params["nice_len"]),
                                           trace_limit, 5)
            return CompressResult(out, {"literali": s[0], "copieri": s[1],
                                        "lungime_medie_copiere": round(s[2] / s[1], 2) if s[1] else 0,
                                        "distanta_medie": round(s[3] / s[1]) if s[1] else 0,
                                        "biti_drum_minim": s[4]}, segs)
        n = len(data)
        window = 1 << params["window_bits"]
        effort, nice = params["effort"], params["nice_len"]
        INF = 1 << 62
        cost = [INF] * (n + 1)
        cost[0] = 0
        back_len = [0] * (n + 1)
        back_dist = [0] * (n + 1)
        head, prev = {}, [-1] * n
        skip_until = carry_len = carry_dist = 0
        for i in range(n):
            ci = cost[i]
            if ci + 9 < cost[i + 1]:
                cost[i + 1], back_len[i + 1], back_dist[i + 1] = ci + 9, 1, 0
            maxl = min(MAX_MATCH, n - i)
            if maxl < MIN_MATCH:
                continue
            key = data[i:i + MIN_MATCH]
            edges = []
            if i < skip_until:
                carry_len -= 1
                if carry_len >= MIN_MATCH:
                    edges.append((min(carry_len, maxl), carry_dist))
            else:
                best = MIN_MATCH - 1
                p, tries = head.get(key, -1), effort
                while p >= 0 and tries > 0 and i - p <= window:
                    l = _match_len(data, p, i, maxl)
                    if l > best:
                        dist = i - p
                        for L in CLASS_MAX:
                            if best < L < l:
                                edges.append((L, dist))
                        edges.append((l, dist))
                        best = l
                        if l == maxl:
                            break
                    p = prev[p]
                    tries -= 1
                if best >= nice:
                    skip_until, carry_len, carry_dist = i + best, best, edges[-1][1]
            for L, dist in edges:
                c = ci + 1 + _len_cost(L) + _dist_cost(dist)
                j = i + L
                if c < cost[j]:
                    cost[j], back_len[j], back_dist[j] = c, L, dist
            prev[i] = head.get(key, -1)
            head[key] = i

        tokens, j = [], n
        while j > 0:
            L = back_len[j]
            tokens.append((j - L, L, back_dist[j]))
            j -= L
        tokens.reverse()
        bw = BitWriter()
        segs = [] if trace_limit else None
        n_lit = n_match = sum_len = sum_dist = 0
        for pos, L, dist in tokens:
            if dist == 0:
                bw.write(0, 1)
                bw.write(data[pos], 8)
                n_lit += 1
                bits = 9
                kind = "literal"
            else:
                bw.write(1, 1)
                bw.write_gamma(L - MIN_MATCH + 1)
                s = dist.bit_length()
                bw.write(s, 5)
                bw.write(dist, s - 1)
                n_match += 1
                sum_len += L
                sum_dist += dist
                bits = 1 + _len_cost(L) + _dist_cost(dist)
                kind = "copiere"
            if segs is not None and pos < trace_limit:
                segs.append(Segment(pos, L, kind, bits))
        return CompressResult(bw.getvalue(), {
            "literali": n_lit, "copieri": n_match,
            "lungime_medie_copiere": round(sum_len / n_match, 2) if n_match else 0,
            "distanta_medie": round(sum_dist / n_match) if n_match else 0,
            "biti_drum_minim": cost[n]}, segs)

    def decompress(self, comp, out_len, params):
        if native.available():
            return native.decompress("lz77", comp, out_len, (params["window_bits"],))
        window = 1 << params["window_bits"]
        br = BitReader(comp)
        out = bytearray()
        while len(out) < out_len:
            if br.read(1) == 0:
                out.append(br.read(8))
                continue
            L = br.read_gamma() + MIN_MATCH - 1
            s = br.read(5)
            if s == 0 or s > 31:
                raise ValueError("LZ77: clasa de distanta invalida")
            dist = (1 << (s - 1)) | br.read(s - 1)
            if dist > len(out) or dist > window or L > MAX_MATCH or len(out) + L > out_len:
                raise ValueError("LZ77: referinta invalida (date corupte)")
            start = len(out) - dist
            if dist >= L:
                out += out[start:start + L]
            else:
                chunk = bytes(out[start:])
                out += (chunk * (L // dist + 1))[:L]
        return bytes(out)
