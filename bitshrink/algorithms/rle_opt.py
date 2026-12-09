"""RLE cu segmentare OPTIMA prin programare dinamica (format tip PackBits).

    antet h < 128  -> urmeaza h+1 octeti literali (1..128)
    antet h >= 128 -> un octet repetat (h-128)+2 ori (2..129)

cost[i] = min( 1 + min_{k=1..128}(k + cost[i+k]),  2 + min_{k=2..run[i]} cost[i+k] )
Ambele minime prin ferestre glisante (deque monoton) => O(n), optim exact.
"""
from collections import deque

from .. import native
from ..registry import Algorithm, CompressResult, Segment, register_algorithm

MAX_LIT, MAX_RUN = 128, 129


@register_algorithm
class RLEOptim(Algorithm):
    key = "rle-opt"
    name = "RLE-optim"
    family = "Repetitii"
    description = "Blocuri de repetitie (2 octeti) si blocuri literale; segmentarea cu cost total minim."
    why_not_greedy = ("RLE greedy codeaza orice repetitie imediat si poate dubla fisierul. Aici programarea "
                      "dinamica alege, pe tot fisierul, unde merita repetitie si unde bloc literal.")
    params = {}

    def max_decoded(self, comp_len, params):
        return comp_len * 65 + 129

    def compress(self, data, params, trace_limit=0):
        if native.available():
            out, st, segs = native.compress("rle", data, (), trace_limit, 2)
            return CompressResult(out, {"blocuri_repetitie": st[0], "blocuri_literale": st[1]}, segs)
        n = len(data)
        if n == 0:
            return CompressResult(b"", {"blocuri_repetitie": 0, "blocuri_literale": 0}, [])
        cost = [0] * (n + 1)
        ch_len = [0] * n
        ch_run = [False] * n
        run = [1] * n
        for i in range(n - 2, -1, -1):
            if data[i] == data[i + 1]:
                run[i] = run[i + 1] + 1
        lit_dq, run_dq = deque(), deque()
        for i in range(n - 1, -1, -1):
            j = i + 1
            aj = j + cost[j]
            while lit_dq and lit_dq[-1][0] >= aj:
                lit_dq.pop()
            lit_dq.append((aj, j))
            while lit_dq[0][1] > i + MAX_LIT:
                lit_dq.popleft()
            a, bj = lit_dq[0]
            best_cost, best_len, best_run = 1 + a - i, bj - i, False
            if i + 1 < n and data[i] != data[i + 1]:
                run_dq.clear()
            if run[i] >= 2:
                j = i + 2
                cj = cost[j]
                while run_dq and run_dq[-1][0] >= cj:
                    run_dq.pop()
                run_dq.append((cj, j))
                while run_dq[0][1] > i + MAX_RUN:
                    run_dq.popleft()
                rc, rj = run_dq[0]
                if 2 + rc <= best_cost:
                    best_cost, best_len, best_run = 2 + rc, rj - i, True
            else:
                run_dq.clear()
            cost[i], ch_len[i], ch_run[i] = best_cost, best_len, best_run

        out = bytearray()
        segs = [] if trace_limit else None
        i = runs = lits = 0
        while i < n:
            k = ch_len[i]
            if ch_run[i]:
                out.append(128 + k - 2)
                out.append(data[i])
                runs += 1
                if segs is not None and i < trace_limit:
                    segs.append(Segment(i, k, "repetitie", 16))
            else:
                out.append(k - 1)
                out += data[i:i + k]
                lits += 1
                if segs is not None and i < trace_limit:
                    segs.append(Segment(i, k, "literal", 8 * (k + 1)))
            i += k
        return CompressResult(bytes(out), {"blocuri_repetitie": runs, "blocuri_literale": lits}, segs)

    def decompress(self, comp, out_len, params):
        if native.available():
            return native.decompress("rle", comp, out_len, ())
        out = bytearray()
        i, m = 0, len(comp)
        while i < m:
            h = comp[i]
            i += 1
            if h < 128:
                k = h + 1
                if i + k > m:
                    raise ValueError("RLE: bloc literal trunchiat")
                out += comp[i:i + k]
                i += k
            else:
                if i >= m:
                    raise ValueError("RLE: bloc de repetitie trunchiat")
                out += bytes([comp[i]]) * (h - 128 + 2)
                i += 1
            if len(out) > out_len:
                raise ValueError("RLE: iesire mai mare decat cea declarata")
        return bytes(out)
