"""Codare aritmetica adaptiva (range coder binar, ca in LZMA) cu model de context.

Nu exista parsing: fiecare octet este descompus in 8 decizii binare pe un
arbore, fiecare cu probabilitate adaptata online. Costul unui simbol poate fi
o FRACTIUNE de bit (Huffman foloseste mereu numar intreg de biti).

Ordinul modelului:
    0 - fara context
    1 - contextul = octetul anterior
    2 - contextul = ultimii 2 octeti (dispersat in 2^ctx_bits contexte)
"""
import math

from .. import native
from ..registry import Algorithm, CompressResult, Param, Segment, register_algorithm

_TOP = 1 << 24


def _ctx_fn(order, ctx_bits):
    mask = (1 << ctx_bits) - 1
    if order == 0:
        return 1, lambda p1, p2: 0
    if order == 1:
        return 256, lambda p1, p2: p1
    return 1 << ctx_bits, lambda p1, p2: (((p2 << 8) | p1) * 2654435761 >> 13) & mask


@register_algorithm
class ArithmeticCoder(Algorithm):
    key = "arith"
    name = "Aritmetic"
    family = "Statistic"
    description = "Codare aritmetica adaptiva cu model de context de ordin 0/1/2; fara parsing."
    why_not_greedy = ("Nu ia decizii de segmentare deloc: fiecare octet primeste exact costul dat de "
                      "probabilitatea lui, deci nu exista nici greedy, nici Huffman.")
    params = {
        "order": Param(1, "Ordinul modelului", "Cati octeti anteriori formeaza contextul.", choices=[0, 1, 2]),
        "shift": Param(5, "Viteza de adaptare", "Mai mic = invata mai repede, mai zgomotos.", min=2, max=8, step=1),
        "ctx_bits": Param(12, "Biti context (ordin 2)", "Numarul de contexte pentru ordinul 2 = 2^ctx_bits.",
                          min=8, max=16, step=1),
        "prec_bits": Param(15, "Precizie (biti)", "Rezolutia probabilitatilor: limiteaza costul minim pe date foarte "
                           "redundante.", min=11, max=15, step=1),
    }

    def max_decoded(self, comp_len, params):
        one = 1 << params["prec_bits"]
        floor_bits = 8 * -math.log2(1 - ((1 << params["shift"]) - 1) / one)   # costul minim al unui octet
        return int((comp_len + 8) * 8 / floor_bits) + 1024

    def tuned_for(self, chain_keys, meta):
        return {"order": 0} if chain_keys and chain_keys[-1] == "mtf" else {}

    def compress(self, data, params, trace_limit=0):
        args = (params["order"], params["shift"], params["ctx_bits"], params["prec_bits"])
        nctx, ctxf = _ctx_fn(params["order"], params["ctx_bits"])
        if native.available():
            out, _, segs = native.compress("arith", data, args, trace_limit, 0)
            return CompressResult(out, {"contexte": nctx, "ordin": params["order"]}, segs)
        _BITS = params["prec_bits"]
        _ONE = 1 << _BITS
        shift = params["shift"]
        probs = [_ONE >> 1] * (nctx * 256)
        out = bytearray()
        low, rng, cache, cache_size = 0, 0xFFFFFFFF, 0, 1
        p1 = p2 = 0
        segs = [] if trace_limit else None
        for pos, byte in enumerate(data):
            base = ctxf(p1, p2) << 8
            node = 1
            tracing = segs is not None and pos < trace_limit
            bits_used = 0.0
            for k in range(7, -1, -1):
                bit = (byte >> k) & 1
                idx = base | node
                p = probs[idx]
                bound = (rng >> _BITS) * p
                if bit == 0:
                    if tracing:
                        bits_used -= math.log2(p / _ONE)
                    rng = bound
                    probs[idx] = p + ((_ONE - p) >> shift)
                else:
                    if tracing:
                        bits_used -= math.log2((_ONE - p) / _ONE)
                    low += bound
                    rng -= bound
                    probs[idx] = p - (p >> shift)
                node = (node << 1) | bit
                while rng < _TOP:
                    rng = (rng << 8) & 0xFFFFFFFF
                    if low < 0xFF000000 or low > 0xFFFFFFFF:
                        carry, temp = low >> 32, cache
                        while True:
                            out.append((temp + carry) & 0xFF)
                            temp = 0xFF
                            cache_size -= 1
                            if cache_size == 0:
                                break
                        cache = (low >> 24) & 0xFF
                    cache_size += 1
                    low = (low & 0x00FFFFFF) << 8
            if tracing:
                segs.append(Segment(pos, 1, "octet", bits_used))
            p2, p1 = p1, byte
        for _ in range(5):
            if low < 0xFF000000 or low > 0xFFFFFFFF:
                carry, temp = low >> 32, cache
                while True:
                    out.append((temp + carry) & 0xFF)
                    temp = 0xFF
                    cache_size -= 1
                    if cache_size == 0:
                        break
                cache = (low >> 24) & 0xFF
            cache_size += 1
            low = (low & 0x00FFFFFF) << 8
        return CompressResult(bytes(out), {"contexte": nctx, "ordin": params["order"]}, segs)

    def decompress(self, comp, out_len, params):
        if out_len == 0:
            return b""
        if len(comp) < 5:
            raise ValueError("Aritmetic: flux prea scurt")
        if native.available():
            return native.decompress("arith", comp, out_len, (params["order"], params["shift"], params["ctx_bits"],
                                                              params["prec_bits"]))
        nctx, ctxf = _ctx_fn(params["order"], params["ctx_bits"])
        _BITS = params["prec_bits"]
        _ONE = 1 << _BITS
        shift = params["shift"]
        probs = [_ONE >> 1] * (nctx * 256)
        code, rng, pos, m = int.from_bytes(comp[1:5], "big"), 0xFFFFFFFF, 5, len(comp)
        out = bytearray()
        p1 = p2 = 0
        for _ in range(out_len):
            base = ctxf(p1, p2) << 8
            node = 1
            for _k in range(8):
                idx = base | node
                p = probs[idx]
                bound = (rng >> _BITS) * p
                if code < bound:
                    rng = bound
                    probs[idx] = p + ((_ONE - p) >> shift)
                    node <<= 1
                else:
                    code -= bound
                    rng -= bound
                    probs[idx] = p - (p >> shift)
                    node = (node << 1) | 1
                while rng < _TOP:
                    rng = (rng << 8) & 0xFFFFFFFF
                    code = ((code << 8) | (comp[pos] if pos < m else 0)) & 0xFFFFFFFF
                    pos += 1
            byte = node & 0xFF
            out.append(byte)
            p2, p1 = p1, byte
        return bytes(out)
