#!/usr/bin/env python3
"""BitShrink - linie de comanda (interfata grafica: streamlit run app.py).

    python main.py list
    python main.py compare  fisier.txt [--algo lz77-opt arith] [--lant bwt,mtf] [--esantion 262144]
    python main.py analyze  fisier [--obiectiv maxim|echilibrat|rapid] [--fidelitate octeti|pixeli]
    python main.py compress fisier --auto [--parola SECRET]
    python main.py compress fisier.txt --algo cm-mix [--lant bwt:block_kb=512,mtf] [--param effort=32]
    python main.py decompress fisier.bshk [-o iesire] [--parola SECRET]
    python main.py serve [--host 0.0.0.0] [--port 8000]
"""
import argparse
import os
import sys
import tempfile

from bitshrink import advisor, engine, registry
from bitshrink.engine import Config

try:
    sys.stdout.reconfigure(encoding="utf-8")
except Exception:
    pass


def _parse_params(items):
    out = {}
    for it in items or []:
        k, _, v = it.partition("=")
        try:
            out[k] = int(v)
        except ValueError:
            try:
                out[k] = float(v)
            except ValueError:
                out[k] = v
    return out


def _chain(spec):
    """bwt:block_kb=512,mtf  ->  [("bwt", {"block_kb": 512}), ("mtf", {})]"""
    out = []
    for part in (spec or "").split(","):
        if part.strip():
            key, _, ps = part.strip().partition(":")
            out.append((key, _parse_params(ps.split(";") if ps else [])))
    return out


def _write(path, data, force):
    if os.path.exists(path) and not force:
        raise ValueError(f"Fisierul exista deja: {path} (folositi -f pentru suprascriere)")
    with open(path, "wb") as fh:
        fh.write(data)


def cmd_list(_):
    print("Algoritmi:")
    for k, a in registry.ALGORITHMS.items():
        ps = ", ".join(f"{n}={p.default}" for n, p in a.params.items()) or "-"
        print(f"  {k:<14} {a.name:<22} [{a.family}]  parametri: {ps}")
    print("Transformari:")
    for k, t in registry.TRANSFORMS.items():
        print(f"  {k:<14} {t.name:<26} tipuri: {', '.join(sorted(t.kinds))}")
    for mod, err in registry.LOAD_ERRORS.items():
        print(f"  EROARE la incarcarea {mod}:\n{err}")


def cmd_compare(a):
    src = engine.load_source(a.fisier, kind=a.tip, max_frames=a.cadre, limit=a.esantion)
    algos = a.algo or list(registry.ALGORITHMS)
    chains = [_chain(c) for c in a.lant] if a.lant else list(engine.preset_chains(src.kind).values())
    cfgs = [Config(k, {}, ch) for ch in chains for k in algos]
    print(f"{src.name}: {len(src.raw):,} octeti ({src.kind}), H0 = {engine.entropy0(src.raw):.3f} biti/octet")
    res = engine.compare(src, cfgs, progress=lambda k, n, l: print(f"  [{k}/{n}] {l}", flush=True) if k < n else None)
    print(f"\n{'Configuratie':<44} {'octeti':>10} {'%':>7} {'b/oct':>6} {'comp s':>7} {'dec s':>6}  SHA")
    for r in sorted(res, key=lambda r: (r.error is not None, r.payload_len)):
        if r.error:
            print(f"{r.label:<44} EROARE: {r.error}")
        else:
            print(f"{r.label:<44} {r.payload_len:>10,} {r.percent:>6.1f}% {r.bits_per_byte:>6.3f} "
                  f"{r.t_compress + r.t_transform:>7.2f} {r.t_decompress:>6.2f}  {'OK' if r.verified else 'X'}")


def cmd_analyze(a):
    res = advisor.analyze(a.fisier, objective=a.obiectiv, fidelity=a.fidelitate, budget=a.buget)
    p = res["profile"]
    print(f"{p['name']}: {p['label']}, {p['size']:,} octeti, entropie {p['entropy']} b/oct"
          + (f", pas structural {p['stride']} ({p['stride_source']})" if p["stride"] else ""))
    print(f"\n{'Configuratie':<46} {'estimat':>12} {'%':>8} {'comp MB/s':>10} {'dec MB/s':>9}")
    for r in res["ranking"]:
        if "error" in r:
            print(f"{r['label']:<46} EROARE: {r['error']}")
        else:
            mark = " <--" if r is res["recommended"] or r["config"] == res["recommended"]["config"] else ""
            print(f"{r['label']:<46} {r['est_bytes']:>12,} {r['percent']:>7.2f}% {r['comp_mbs']:>10} {r['dec_mbs']:>9}{mark}")
    print("\n" + res["reason"])
    for n in res["notes"]:
        print("Nota:", n)
    if res["pixel_hint"]:
        print(f"Mod pixeli: {res['pixel_hint']['label']} ~{res['pixel_hint']['percent']}% din fisier "
              "(restaureaza pixelii, nu fisierul identic).")
    return res


def cmd_compress(a):
    if a.auto:
        res = advisor.analyze(a.fisier, objective=a.obiectiv, fidelity=a.fidelitate)
        if not res["recommended"]:
            raise ValueError("Niciun algoritm nu a reusit")
        cfg = Config.from_dict(res["recommended"]["config"])
        print(res["reason"])
        src = advisor.load_for(a.fisier, os.path.basename(a.fisier), res["fidelity"])
    else:
        cfg = Config(a.algo, _parse_params(a.param), _chain(a.lant))
        src = engine.load_source(a.fisier, kind=a.tip, max_frames=None)
    r = engine.run(src, cfg, password=a.parola)
    if r.error:
        sys.exit(f"EROARE: {r.error}")
    if src.meta.get("nota"):
        print("Nota:", src.meta["nota"])
    out = a.out or a.fisier + ".bshk"
    _write(out, r.archive, a.force)
    what = "octeti identici" if src.kind == "file" else "pixeli identici (nu fisierul original)"
    print(f"{out}: {r.archive_len:,} octeti ({100 * r.archive_len / max(r.raw_len, 1):.1f}% din {r.raw_len:,}), "
          f"{r.label}, {what}, verificat: {'OK' if r.verified else 'NU'}")


def cmd_decompress(a):
    with open(a.arhiva, "rb") as fh:
        src, header, dt = engine.decompress(fh.read(), password=a.parola)
    with tempfile.TemporaryDirectory() as tmp:
        data, name = engine.restored_bytes(src, tmp)
    out = a.out or os.path.join(os.path.dirname(os.path.abspath(a.arhiva)), "restaurat_" + engine.safe_name(name))
    _write(out, data, a.force)
    print(f"Restaurat: {out}  ({len(src.raw):,} octeti, {dt:.2f} s, SHA-256 OK)")


def cmd_serve(a):
    import uvicorn
    os.environ.setdefault("BITSHRINK_NO_PLUGINS", "1")
    uvicorn.run("bitshrink.service.app:app", host=a.host, port=a.port, proxy_headers=False)


def main(argv=None):
    ap = argparse.ArgumentParser(prog="bitshrink", description="Compresie fara greedy si fara Huffman")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("list", help="algoritmii si transformarile incarcate")
    c = sub.add_parser("compare", help="compara algoritmii pe un fisier")
    c.add_argument("fisier")
    c.add_argument("--algo", nargs="*", help="chei de algoritmi (implicit: toti)")
    c.add_argument("--lant", nargs="*", help="lanturi de transformari, ex. bwt,mtf (implicit: presetari)")
    c.add_argument("--tip", default="auto", choices=["auto", "file", "image", "video"])
    c.add_argument("--cadre", type=int, default=16)
    c.add_argument("--esantion", type=int, help="doar primii N octeti (fisiere generale)")
    n = sub.add_parser("analyze", help="detecteaza tipul si recomanda algoritmul")
    n.add_argument("fisier")
    n.add_argument("--obiectiv", default="echilibrat", choices=list(advisor.OBJECTIVES))
    n.add_argument("--fidelitate", default="octeti", choices=["octeti", "pixeli"])
    n.add_argument("--buget", type=float, default=20.0, help="secunde pentru masuratori")
    s = sub.add_parser("serve", help="porneste serviciul web")
    s.add_argument("--host", default="127.0.0.1")
    s.add_argument("--port", type=int, default=8000)
    k = sub.add_parser("compress", help="comprima un fisier")
    k.add_argument("fisier")
    k.add_argument("--algo", default="lz77-opt")
    k.add_argument("--lant", default="")
    k.add_argument("--param", nargs="*", help="ex. effort=32 order=2")
    k.add_argument("--tip", default="auto", choices=["auto", "file", "image", "video"])
    k.add_argument("--auto", action="store_true", help="alege singur algoritmul, dupa masuratori")
    k.add_argument("--obiectiv", default="echilibrat", choices=list(advisor.OBJECTIVES))
    k.add_argument("--fidelitate", default="octeti", choices=["octeti", "pixeli"])
    k.add_argument("--parola", help="autentifica arhiva (HMAC), detecteaza orice modificare")
    k.add_argument("-f", "--force", action="store_true")
    k.add_argument("-o", "--out")
    d = sub.add_parser("decompress", help="decomprima o arhiva .bshk")
    d.add_argument("arhiva")
    d.add_argument("--parola")
    d.add_argument("-f", "--force", action="store_true")
    d.add_argument("-o", "--out")
    a = ap.parse_args(argv)
    try:
        {"list": cmd_list, "compare": cmd_compare, "compress": cmd_compress, "decompress": cmd_decompress,
         "analyze": cmd_analyze, "serve": cmd_serve}[a.cmd](a)
    except (ValueError, RuntimeError, OSError) as e:
        sys.exit(f"EROARE: {e}")


if __name__ == "__main__":
    main()
