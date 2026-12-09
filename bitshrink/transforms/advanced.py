"""Transformari suplimentare: predictor MED, decorelare de culoare, delta cu pas,
compensare de miscare prin cautare exhaustiva."""
import numpy as np

from .. import native
from ..registry import Param, Transform, register_transform


@register_transform
class DeltaStride(Transform):
    key = "delta-stride"
    short = "Δ pas"
    name = "Delta cu pas"
    kinds = {"file", "image", "video"}
    description = "x[i] - x[i-pas] (mod 256): audio, tabele binare, inregistrari de lungime fixa."
    params = {"stride": Param(1, "Pas (octeti)", "Distanta dintre valorile comparate.", min=1, max=1 << 24, step=1)}

    def forward(self, data, meta, params):
        s = params["stride"]
        a = np.frombuffer(data, dtype=np.uint8)
        d = a.copy()
        if len(a) > s:
            d[s:] = a[s:] - a[:-s]
        return d.tobytes(), {}

    def inverse(self, data, meta, params, info):
        s = params["stride"]
        a = np.frombuffer(data, dtype=np.uint8)
        out = bytearray(len(a))
        if s >= 4096:                           # putine coloane lungi
            prev = bytes(a[:s])
            out[:s] = prev
            arr = np.frombuffer(out, dtype=np.uint8)
            for i in range(s, len(a), s):
                arr[i:i + s] = a[i:i + s] + arr[i - s:i - s + len(a[i:i + s])]
            return bytes(out)
        arr = np.frombuffer(out, dtype=np.uint8)
        for k in range(s):
            arr[k::s] = np.cumsum(a[k::s], dtype=np.uint8)
        return bytes(out)


@register_transform
class ColorSub(Transform):
    key = "color-sub"
    short = "culoare"
    name = "Decorelare de culoare"
    kinds = {"image", "video"}
    description = "Scade canalul verde din celelalte: canalele RGB sunt puternic corelate."
    params = {}

    @staticmethod
    def _axis(meta):
        return len(meta["shape"]) - 3

    def _split(self, data, meta):
        a = np.frombuffer(data, dtype=np.uint8).reshape(meta["shape"]).copy()
        ax = self._axis(meta)
        if a.shape[ax] < 3:
            raise ValueError("Decorelarea cere cel putin 3 canale")
        return a, ax

    def forward(self, data, meta, params):
        a, ax = self._split(data, meta)
        r, g, b = (np.take(a, k, axis=ax).copy() for k in range(3))
        idx = [slice(None)] * a.ndim
        idx[ax] = 0
        a[tuple(idx)] = r - g
        idx[ax] = 2
        a[tuple(idx)] = b - g
        return a.tobytes(), {}

    def inverse(self, data, meta, params, info):
        a, ax = self._split(data, meta)
        g = np.take(a, 1, axis=ax).copy()
        idx = [slice(None)] * a.ndim
        for k in (0, 2):
            idx[ax] = k
            a[tuple(idx)] = a[tuple(idx)] + g
        return a.tobytes()


if native.available():
    @register_transform
    class PredMED(Transform):
        key = "pred-med"
        short = "pred. MED"
        name = "Predictie MED (LOCO-I)"
        kinds = {"image", "video"}
        description = "Alege intre stanga, sus si gradient in functie de muchiile locale."
        params = {}

        def forward(self, data, meta, params):
            h, w = meta["shape"][-2:]
            return native.med(data, h, w, False), {}

        def inverse(self, data, meta, params, info):
            h, w = meta["shape"][-2:]
            return native.med(data, h, w, True)

    @register_transform
    class VideoMC(Transform):
        key = "video-mc"
        short = "miscare"
        name = "Compensare de miscare"
        kinds = {"video"}
        description = "Pentru fiecare bloc, cauta exhaustiv deplasarea cu eroare minima fata de cadrul anterior."
        params = {
            "block": Param(16, "Bloc (pixeli)", "Latura blocului.", min=4, max=64, step=4),
            "range": Param(8, "Raza de cautare", "Deplasarea maxima pe fiecare axa.", min=0, max=64, step=1),
        }

        def forward(self, data, meta, params):
            f, c, h, w = meta["shape"]
            mv, res = native.mc_forward(data, f, c, h, w, params["block"], params["range"])
            return mv + res, {"mv_len": len(mv)}

        def inverse(self, data, meta, params, info):
            f, c, h, w = meta["shape"]
            mv_len = info["mv_len"]
            if not isinstance(mv_len, int) or not 0 <= mv_len <= len(data) or len(data) - mv_len != f * c * h * w:
                raise ValueError("Compensare de miscare: dimensiuni invalide")
            return native.mc_inverse(data[mv_len:], f, c, h, w, params["block"], data[:mv_len])
