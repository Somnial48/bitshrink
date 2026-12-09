"""Delta pe octeti: semnalele care variaza lent devin valori mici."""
import numpy as np

from ..registry import Transform, register_transform


@register_transform
class DeltaOcteti(Transform):
    key = "delta-octeti"
    name = "Delta pe octeti"
    short = "Δ octeti"
    kinds = {"file", "image", "video"}
    description = "x[i] - x[i-1] (mod 256): semnalele care variaza lent devin valori mici."
    params = {}

    def forward(self, data, meta, params):
        a = np.frombuffer(data, dtype=np.uint8)
        d = a.copy()
        d[1:] = a[1:] - a[:-1]
        return d.tobytes(), {}

    def inverse(self, data, meta, params, info):
        return np.cumsum(np.frombuffer(data, dtype=np.uint8), dtype=np.uint8).tobytes()
