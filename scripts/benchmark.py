#!/usr/bin/env python3
"""Benchmark reproductibil: date generate determinist, rezultate in Markdown.

    python scripts/benchmark.py
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from bitshrink import demo, engine  # noqa: E402
from bitshrink.engine import Config  # noqa: E402

SETS = [k for k in demo.DEMOS if not k.startswith("Cod sursa")]    # acesta se schimba odata cu proiectul


def main():
    print("| Date | Marime | Configuratie | % din original | Comprimare | Decomprimare | Verificat |")
    print("| --- | ---: | --- | ---: | ---: | ---: | :---: |")
    for name in SETS:
        src = demo.load_demo(name)
        cfgs = engine.default_configs(src.kind)
        res = [r for r in (engine.run(src, c) for c in cfgs if c.algo != "store") if not r.error]
        for r in sorted(res, key=lambda x: x.archive_len)[:3]:
            print(f"| {name} | {len(src.raw):,} | {r.label} | {r.percent:.2f}% | {r.t_compress + r.t_transform:.3f} s | "
                  f"{r.t_decompress:.3f} s | {'da' if r.verified else 'NU'} |")


if __name__ == "__main__":
    main()
