"""Filtre predictive pentru imagini si video (pe ultimele doua axe: inaltime x latime).

Fiecare pixel este inlocuit cu diferenta (mod 256) fata de o predictie din
vecinii deja cunoscuti. Zonele netede devin zerouri, deci se comprima mai bine.
"""
import numpy as np

from ..registry import Transform, register_transform


def _arr(data, meta):
    return np.frombuffer(data, dtype=np.uint8).reshape(meta["shape"])


class _Predictor(Transform):
    kinds = {"image", "video"}
    params = {}

    def residual(self, p16, left, up, ul):
        raise NotImplementedError

    def forward(self, data, meta, params):
        p = _arr(data, meta).astype(np.int16)
        left = np.zeros_like(p)
        left[..., :, 1:] = p[..., :, :-1]
        up = np.zeros_like(p)
        up[..., 1:, :] = p[..., :-1, :]
        ul = np.zeros_like(p)
        ul[..., 1:, 1:] = p[..., :-1, :-1]
        return (self.residual(p, left, up, ul) & 0xFF).astype(np.uint8).tobytes(), {}


@register_transform
class PredSub(_Predictor):
    key = "pred-sub"
    short = "pred. stanga"
    name = "Predictie stanga (sub)"
    description = "x - pixelul din stanga."

    def residual(self, p, left, up, ul):
        return p - left

    def inverse(self, data, meta, params, info):
        return np.cumsum(_arr(data, meta), axis=-1, dtype=np.uint8).tobytes()


@register_transform
class PredUp(_Predictor):
    key = "pred-up"
    short = "pred. sus"
    name = "Predictie sus (up)"
    description = "x - pixelul de deasupra."

    def residual(self, p, left, up, ul):
        return p - up

    def inverse(self, data, meta, params, info):
        return np.cumsum(_arr(data, meta), axis=-2, dtype=np.uint8).tobytes()


@register_transform
class PredGrad(_Predictor):
    key = "pred-grad"
    short = "pred. gradient"
    name = "Predictie gradient"
    description = "x - (stanga + sus - stanga_sus); bun pe degradeuri."

    def residual(self, p, left, up, ul):
        return p - left - up + ul

    def inverse(self, data, meta, params, info):
        a = np.cumsum(_arr(data, meta), axis=-1, dtype=np.uint8)
        return np.cumsum(a, axis=-2, dtype=np.uint8).tobytes()
