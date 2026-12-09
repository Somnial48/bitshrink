"""Scriere / citire la nivel de bit + coduri universale pentru intregi.

Codurile folosite (Elias gamma, coduri pe "clase" de biti) sunt coduri FIXE,
cunoscute dinainte de codor si decodor. Nu se construieste niciun arbore
Huffman si nicio tabela dependenta de date.
"""


class BitWriter:
    """Scrie biti MSB-first intr-un bytearray."""

    __slots__ = ("out", "acc", "nbits")

    def __init__(self):
        self.out = bytearray()
        self.acc = 0
        self.nbits = 0

    def write(self, value: int, n: int) -> None:
        if n == 0:
            return
        self.acc = (self.acc << n) | (value & ((1 << n) - 1))
        self.nbits += n
        while self.nbits >= 8:
            self.nbits -= 8
            self.out.append((self.acc >> self.nbits) & 0xFF)
        self.acc &= (1 << self.nbits) - 1

    def write_gamma(self, v: int) -> None:
        """Elias gamma pentru v >= 1: (n-1) zerouri, apoi v pe n biti."""
        n = v.bit_length()
        self.write(0, n - 1)
        self.write(v, n)

    def getvalue(self) -> bytes:
        if self.nbits:
            return bytes(self.out) + bytes([(self.acc << (8 - self.nbits)) & 0xFF])
        return bytes(self.out)


class BitReader:
    """Citeste biti MSB-first dintr-un obiect bytes."""

    __slots__ = ("data", "pos", "acc", "nbits")

    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0
        self.acc = 0
        self.nbits = 0

    def read(self, n: int) -> int:
        while self.nbits < n:
            if self.pos >= len(self.data):
                raise ValueError("Flux de biti trunchiat (date corupte)")
            self.acc = (self.acc << 8) | self.data[self.pos]
            self.pos += 1
            self.nbits += 8
        self.nbits -= n
        v = (self.acc >> self.nbits) & ((1 << n) - 1)
        self.acc &= (1 << self.nbits) - 1
        return v

    def read_gamma(self) -> int:
        zeros = 0
        while self.read(1) == 0:
            zeros += 1
            if zeros > 40:
                raise ValueError("Cod gamma invalid (date corupte)")
        return (1 << zeros) | self.read(zeros)


def gamma_len(v: int) -> int:
    """Numarul de biti ai codului Elias gamma pentru v >= 1."""
    return 2 * v.bit_length() - 1
