"""Frame Differencing: primul cadru intreg, apoi (cadru - cadru_anterior) mod 256."""
import numpy as np

from ..registry import Transform, register_transform


@register_transform
class VideoDelta(Transform):
    key = "video-delta"
    short = "Δ cadre"
    name = "Diferente intre cadre"
    kinds = {"video"}
    description = "Cadrul de baza + diferenta fata de cadrul anterior; pe camera fixa apar multe zerouri."
    params = {}

    def forward(self, data, meta, params):
        f = np.frombuffer(data, dtype=np.uint8).reshape(meta["shape"])
        d = f.copy()
        d[1:] = f[1:] - f[:-1]
        return d.tobytes(), {}

    def inverse(self, data, meta, params, info):
        d = np.frombuffer(data, dtype=np.uint8).reshape(meta["shape"])
        return np.cumsum(d, axis=0, dtype=np.uint8).tobytes()
