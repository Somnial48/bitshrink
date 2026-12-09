"""BitShrink - aplicatie interactiva de comparare a algoritmilor de compresie.

Pornire:   streamlit run app.py
"""
import html
import itertools
import os
import tempfile

import numpy as np
import pandas as pd
import plotly.express as px
import plotly.graph_objects as go
import streamlit as st

from bitshrink import advisor, demo, engine, media, registry
from bitshrink.engine import Config

st.set_page_config(page_title="BitShrink", page_icon="🗜️", layout="wide")

FAMILY_COLORS = {"Hibrid": "#8b3fd9", "Dictionar": "#2f6feb", "Statistic": "#d97706", "Repetitii": "#16a34a",
                 "Referinta": "#9ca3af", "Altele": "#9333ea"}
KIND_COLORS = {"literal": ("#fbbf24", "#fcd34d"), "copiere": ("#2dd4bf", "#99f6e4"),
               "repetitie": ("#4ade80", "#bbf7d0"), "fraza": ("#60a5fa", "#bfdbfe")}
KIND_LABEL = {"file": "fisier", "image": "imagine", "video": "video"}

st.markdown("""<style>
.block-container {padding-top: 1.6rem;}
div[data-testid="stMetricValue"] {font-size: 1.35rem;}
.seg {font-family: ui-monospace, Menlo, monospace; font-size: 13px; line-height: 1.9;
      white-space: pre-wrap; word-break: break-all;}
.seg span {border-radius: 3px; padding: 1px 0;}
.legend span {display:inline-block; padding:2px 8px; margin-right:6px; border-radius:4px; font-size:12px;}
</style>""", unsafe_allow_html=True)


# =================================================================== utilitare
def human(n: float) -> str:
    for unit in ("B", "KB", "MB", "GB"):
        if abs(n) < 1024 or unit == "GB":
            return f"{n:,.0f} {unit}" if unit == "B" else f"{n:,.2f} {unit}"
        n /= 1024


def family_of(cfg: Config) -> str:
    a = registry.ALGORITHMS.get(cfg.algo)
    return a.family if a else "Altele"


@st.cache_data(show_spinner="Incarc fisierul...", max_entries=8)
def load_uploaded(data: bytes, name: str, kind: str, limit: int | None, frames: int | None):
    suffix = os.path.splitext(name)[1]
    with tempfile.NamedTemporaryFile(delete=False, suffix=suffix) as tmp:
        tmp.write(data)
        path = tmp.name
    try:
        return engine.load_source(path, name=name, kind=kind, max_frames=frames, limit=limit)
    finally:
        os.unlink(path)


@st.cache_data(show_spinner="Generez datele demo...", max_entries=8)
def load_demo(name: str, limit: int):
    src = demo.load_demo(name)
    if src.kind == "file" and limit and len(src.raw) > limit:
        src.raw = src.raw[:limit]
        src.meta["esantion"] = limit
    return src


@st.cache_data(show_spinner="Restaurez arhiva...", max_entries=4)
def cached_decompress(blob: bytes, password: str | None):
    return engine.decompress(blob, password=password)


def chain_widgets(prefix: str, keys: list[str], tf: dict) -> list:
    """Lantul ales, cu parametrii fiecarei transformari."""
    chain = []
    for k in keys:
        p = {}
        if tf[k].params:
            st.caption(tf[k].name)
            p = {n: v[0] for n, v in param_widgets(f"{prefix}:{k}", tf[k].params, multi=False).items()}
        chain.append((k, p))
    return chain


def param_widgets(prefix: str, spec: dict, multi: bool = True) -> dict:
    """Genereaza automat controale din descrierea parametrilor (Param).
    multi=True: parametrii cu 'choices' permit mai multe valori -> variante comparate."""
    values = {}
    for name, p in spec.items():
        key = f"{prefix}:{name}"
        label = p.label or name
        if p.choices is not None:
            if multi:
                values[name] = st.multiselect(label, p.choices, default=[p.default], key=key, help=p.help) \
                    or [p.default]
            else:
                values[name] = [st.selectbox(label, p.choices, index=p.choices.index(p.default), key=key,
                                             help=p.help)]
        elif isinstance(p.default, bool):
            values[name] = [st.checkbox(label, value=p.default, key=key, help=p.help)]
        elif isinstance(p.default, int):
            values[name] = [int(st.number_input(label, int(p.min) if p.min is not None else None,
                                                int(p.max) if p.max is not None else None, int(p.default),
                                                int(p.step or 1), key=key, help=p.help))]
        else:
            values[name] = [float(st.number_input(label, p.min, p.max, float(p.default), p.step, key=key,
                                                  help=p.help))]
    return values


def expand_grid(values: dict) -> list[dict]:
    if not values:
        return [{}]
    keys = list(values)
    return [dict(zip(keys, combo)) for combo in itertools.product(*(values[k] for k in keys))]


def results_frame(results) -> pd.DataFrame:
    rows = []
    for r in results:
        rows.append({
            "Configuratie": r.label, "Familie": family_of(r.config),
            "Algoritm": registry.ALGORITHMS[r.config.algo].name if r.config.algo in registry.ALGORITHMS else r.config.algo,
            "Transformari": " → ".join(k for k, _ in r.config.chain) or "—",
            "Octeti comprimati": r.payload_len if not r.error else None,
            "% din original": round(r.percent, 2) if not r.error else None,
            "Rata (x:1)": round(r.ratio, 2) if not r.error else None,
            "Biti / octet": round(r.bits_per_byte, 3) if not r.error else None,
            "Comprimare (s)": round(r.t_compress + r.t_transform, 3),
            "Decomprimare (s)": round(r.t_decompress, 3),
            "Viteza comp. (MB/s)": round(r.speed_comp, 3),
            "Viteza decomp. (MB/s)": round(r.speed_decomp, 3),
            "SHA-256": "✓ identic" if r.verified else ("✗ " + (r.error or "diferit")),
            "Arhiva .bshk (B)": r.archive_len if not r.error else None,
        })
    return pd.DataFrame(rows)


def source_preview(src):
    if src.kind == "image":
        st.image(media.image_preview(src.raw, src.meta), caption=f"{src.meta['shape'][2]}×{src.meta['shape'][1]} px, "
                 f"{src.meta['shape'][0]} canale", width=360)
    elif src.kind == "video":
        n = src.meta["shape"][0]
        k = st.slider("Cadru", 0, n - 1, 0, key="prev_frame") if n > 1 else 0
        st.image(media.frame_preview(src.raw, src.meta, k), caption=f"cadrul {k} din {n}", width=360)
    else:
        sample = src.raw[:1200]
        txt = sample.decode("utf-8", errors="replace")
        printable = sum(ch.isprintable() or ch in "\n\r\t" for ch in txt) / max(len(txt), 1)
        if printable > 0.9:
            st.code(txt, language=None)
        else:
            st.code(" ".join(f"{b:02x}" for b in sample[:384]), language=None)


# =================================================================== bara laterala
with st.sidebar:
    st.title("🗜️ BitShrink")
    st.caption("Compresie fara pierderi, **fara greedy si fara Huffman**. "
               f"{len(registry.ALGORITHMS)} algoritmi si {len(registry.TRANSFORMS)} transformari incarcate.")
    origin = st.radio("Sursa datelor", ["Date demo", "Incarca fisier"], horizontal=True)
    limit_kb = st.select_slider("Analizeaza primii (fisiere generale)",
                                [16, 32, 64, 128, 256, 512, 1024, 2048, 4096], value=128,
                                format_func=lambda v: f"{v} KB",
                                help="Implementarea e in Python pur: esantioanele mici dau rezultate in cateva secunde.")
    frames = st.slider("Cadre video maxime", 2, 120, 16)
    trace_kb = st.select_slider("Fereastra de vizualizare", [4, 8, 16, 32, 64], value=16,
                                format_func=lambda v: f"{v} KB",
                                help="Pe cati octeti se inregistreaza deciziile fiecarui algoritm.")
    src = up = kind_sel = demo_name = None
    if origin == "Date demo":
        demo_name = st.selectbox("Set demo", list(demo.DEMOS))
        src = load_demo(demo_name, limit_kb * 1024)
    else:
        up = st.file_uploader("Fisier (text, cod, CSV, imagine, video...)")
        kind_sel = st.selectbox("Tip", ["auto", "file", "image", "video"],
                                format_func=lambda k: "detectare automata" if k == "auto" else KIND_LABEL[k])
        if up is not None:
            try:
                src = load_uploaded(up.getvalue(), up.name, kind_sel, limit_kb * 1024, frames)
            except Exception as e:                                   # noqa: BLE001
                st.error(f"Nu pot incarca fisierul: {e}")
    if registry.LOAD_ERRORS:
        st.warning(f"{len(registry.LOAD_ERRORS)} plugin-uri nu s-au incarcat (vezi tab-ul Algoritmi).")

if src is None:
    st.title("BitShrink")
    st.info("Alegeti un set demo sau incarcati un fisier din bara laterala.")
    st.stop()

src_key = (src.name, src.kind, len(src.raw), src.sha256[:16])
if st.session_state.get("src_key") != src_key:
    st.session_state["src_key"] = src_key
    st.session_state.pop("results", None)
    st.session_state.pop("io_result", None)
    st.session_state.pop("advice", None)
st.session_state.setdefault("history", [])


def full_source():
    """Sursa COMPLETA: arhivele nu se fac niciodata din esantionul de analiza."""
    if up is not None:
        return load_uploaded(up.getvalue(), up.name, kind_sel, None, None)
    return load_demo(demo_name, 0)

# =================================================================== antet
st.title(f"{src.name}")
h0 = engine.entropy0(src.raw)
c1, c2, c3, c4 = st.columns(4)
c1.metric("Tip", KIND_LABEL[src.kind])
c2.metric("Fisier sursa", human(src.source_bytes))
c3.metric("Date brute analizate", human(len(src.raw)),
          help="Pentru imagini/video: pixelii decodati. Pentru fisiere: esantionul ales.")
c4.metric("Entropie ordin 0", f"{h0:.3f} biti/octet",
          help="Limita pentru un cod fara context. Algoritmii cu dictionar sau context pot cobori sub ea.")
if src.partial:
    st.info("Analiza ruleaza pe un esantion. Tab-ul Comprimare foloseste intotdeauna fisierul complet.")
if src.meta.get("nota"):
    st.warning(f"{src.meta['nota']} Fisierul este tratat ca octeti.")
with st.expander("Previzualizare date", expanded=False):
    source_preview(src)
if src.kind != "file" and src.source_bytes < len(src.raw) * 0.5:
    st.caption(f"ℹ️ Fisierul sursa ({human(src.source_bytes)}) e deja comprimat; aici se comprima pixelii/cadrele "
               f"decodate ({human(len(src.raw))}). Fara pierderi, rezultatul poate depasi fisierul sursa.")

tab_rec, tab_cmp, tab_viz, tab_bench, tab_io, tab_plug = st.tabs(
    ["🎯 Recomandare", "⚖️ Comparare algoritmi", "🔬 Cum gandeste fiecare algoritm", "📊 Benchmark pe mai multe fisiere",
     "📦 Comprimare / Decomprimare", "🧩 Algoritmi & plugin-uri"])

# =================================================================== 0. recomandare
with tab_rec:
    st.markdown("Detecteaza tipul real al fisierului, **masoara** algoritmii potriviti si recomanda varianta potrivita "
                "obiectivului ales.")
    o1, o2 = st.columns(2)
    objective = o1.selectbox("Obiectiv", list(advisor.OBJECTIVES), index=1, format_func=lambda k: f"{k}: {advisor.OBJECTIVES[k]}")
    fid = o2.selectbox("Restaurare", ["octeti", "pixeli"], format_func=lambda k: "Fisier identic octet cu octet" if k == "octeti"
                       else "Doar pixeli identici (imagini, video)")
    if st.button("🎯 Analizeaza", type="primary"):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, engine.safe_name(src.name))
            with open(path, "wb") as fh:
                fh.write(up.getvalue() if up is not None else src.raw)
            with st.spinner("Masor algoritmii..."):
                st.session_state["advice"] = advisor.analyze(path, src.name, objective, fid if up is not None else "octeti")
    adv = st.session_state.get("advice")
    if adv:
        st.success(adv["reason"])
        for n in adv["notes"]:
            st.warning(n)
        st.caption(f"Tip detectat: {adv['profile']['label']}  ·  entropie {adv['profile']['entropy']} biti/octet"
                   + ("" if adv["exact"] else "  ·  estimare pe esantioane"))
        st.dataframe(pd.DataFrame([{"Metoda": r["label"], "Arhiva (B)": r.get("est_bytes"), "%": r.get("percent"),
                                    "Comprimare (MB/s)": r.get("comp_mbs"), "Decomprimare (MB/s)": r.get("dec_mbs"),
                                    "Eroare": r.get("error", "")} for r in adv["ranking"]]),
                     hide_index=True, width="stretch")

# =================================================================== 1. comparare
with tab_cmp:
    left, right = st.columns([1, 1])
    with left:
        algo_keys = st.multiselect(
            "Algoritmi de comparat", list(registry.ALGORITHMS), default=list(registry.ALGORITHMS),
            format_func=lambda k: f"{registry.ALGORITHMS[k].name}  ·  {registry.ALGORITHMS[k].family}")
    with right:
        presets = engine.preset_chains(src.kind)
        chain_names = st.multiselect("Transformari aplicate inainte (lanturi)", list(presets),
                                     default=list(presets)[:2] if src.kind == "file" else list(presets))
    with st.expander("➕ Lant personalizat de transformari"):
        tf = registry.transforms_for(src.kind)
        custom = st.multiselect("Ordinea transformarilor", list(tf), format_func=lambda k: tf[k].name,
                                key="custom_chain")
        custom_chain = chain_widgets("cmp", custom, tf)
        st.caption("Exemplu: BWT → MTF, sau Delta pe octeti pentru semnale. Se adauga la lanturile de mai sus.")
    with st.expander("⚙️ Parametrii algoritmilor (selectati mai multe valori ca sa comparati variante)"):
        grids = {}
        cols = st.columns(max(len(algo_keys), 1))
        for col, key in zip(cols, algo_keys):
            with col:
                a = registry.ALGORITHMS[key]
                st.markdown(f"**{a.name}**")
                grids[key] = expand_grid(param_widgets(f"cmp:{key}", a.params)) if a.params else [{}]
                if not a.params:
                    st.caption("fara parametri")

    chains = [presets[n] for n in chain_names] + ([custom_chain] if custom else [])
    configs = [Config(k, p, list(ch)) for ch in chains for k in algo_keys for p in grids.get(k, [{}])]
    run_col, info_col = st.columns([1, 3])
    go_btn = run_col.button(f"▶ Ruleaza {len(configs)} configuratii", type="primary", disabled=not configs,
                            width="stretch")
    info_col.caption("Fiecare configuratie este comprimata, apoi decomprimata si verificata cu SHA-256. "
                     "Timpii sunt masurati pe acest calculator.")

    if go_btn:
        bar = st.progress(0.0, text="Pornesc...")

        def prog(k, n, label):
            bar.progress(k / n, text=f"{k}/{n}  ·  {label}")

        results = engine.compare(src, configs, trace_limit=trace_kb * 1024, progress=prog)
        bar.empty()
        st.session_state["results"] = results
        for r in results:
            if not r.error:
                st.session_state["history"].append({
                    "Fisier": src.name, "Tip": KIND_LABEL[src.kind], "Configuratie": r.label,
                    "% din original": round(r.percent, 2), "Comprimare (s)": round(r.t_compress + r.t_transform, 3)})

    results = st.session_state.get("results")
    if results:
        ok = [r for r in results if not r.error]
        bad = [r for r in results if r.error]
        for r in bad:
            st.error(f"{r.label}: {r.error}")
        if ok:
            real = [r for r in ok if family_of(r.config) != "Referinta"] or ok
            best = min(real, key=lambda r: r.payload_len)
            fastest = min(real, key=lambda r: r.t_compress + r.t_transform)
            fastest_d = min(real, key=lambda r: r.t_decompress)
            m1, m2, m3, m4 = st.columns(4)
            m1.metric("Cea mai buna compresie", f"{best.percent:.1f}%", help=best.label)
            m1.caption(best.label)
            m2.metric("Cea mai rapida comprimare", f"{fastest.speed_comp:.2f} MB/s")
            m2.caption(fastest.label)
            m3.metric("Cea mai rapida decomprimare", f"{fastest_d.speed_decomp:.2f} MB/s")
            m3.caption(fastest_d.label)
            m4.metric("Integritate SHA-256", f"{sum(r.verified for r in ok)}/{len(results)} ✓")
            m4.caption("datele restaurate sunt identice bit cu bit")

            df = results_frame(ok).sort_values("% din original")
            g1, g2 = st.columns(2)
            with g1:
                fig = px.bar(df, x="% din original", y="Configuratie", color="Familie", orientation="h",
                             color_discrete_map=FAMILY_COLORS, text="% din original",
                             title="Dimensiunea dupa compresie (mai mic = mai bine)")
                fig.update_traces(texttemplate="%{text:.1f}%", textposition="outside", cliponaxis=False)
                fig.add_vline(x=100, line_dash="dot", line_color="#6b7280",
                              annotation_text="original", annotation_position="top")
                fig.add_vline(x=h0 / 8 * 100, line_dash="dash", line_color="#dc2626",
                              annotation_text="entropie ordin 0", annotation_position="bottom right")
                fig.update_layout(yaxis={"categoryorder": "total descending", "title": None},
                                  height=max(320, 34 * len(df) + 120), legend_title=None,
                                  margin={"l": 10, "r": 40, "t": 60, "b": 10})
                st.plotly_chart(fig, width="stretch")
            with g2:
                front = engine.pareto_front(ok)
                df["Timp total (s)"] = df["Comprimare (s)"].clip(lower=1e-4)
                fig = px.scatter(df, x="Timp total (s)", y="% din original", color="Familie",
                                 color_discrete_map=FAMILY_COLORS, hover_name="Configuratie", log_x=True,
                                 size=[14] * len(df), size_max=14,
                                 title="Compromisul viteza – compresie (frontiera Pareto)")
                fx = [max(r.t_compress + r.t_transform, 1e-4) for r in front]
                fy = [r.percent for r in front]
                fig.add_trace(go.Scatter(x=fx, y=fy, mode="lines", line={"color": "#111827", "dash": "dash"},
                                         name="frontiera Pareto", hoverinfo="skip"))
                fig.update_layout(height=max(320, 34 * len(df) + 120), legend_title=None,
                                  xaxis_title="timp de comprimare (s, scara log)", yaxis_title="% din original",
                                  margin={"l": 10, "r": 10, "t": 60, "b": 10})
                st.plotly_chart(fig, width="stretch")
                st.caption("Pe frontiera Pareto stau configuratiile pentru care nicio alta nu e si mai mica, "
                           "si mai rapida. Restul sunt dominate.")

            sp = df.melt(id_vars=["Configuratie"], value_vars=["Viteza comp. (MB/s)", "Viteza decomp. (MB/s)"],
                         var_name="Operatie", value_name="MB/s")
            fig = px.bar(sp, x="Configuratie", y="MB/s", color="Operatie", barmode="group",
                         color_discrete_sequence=["#2f6feb", "#93c5fd"], title="Viteza (mai mare = mai bine)")
            fig.update_layout(height=360, legend_title=None, xaxis_title=None,
                              margin={"l": 10, "r": 10, "t": 60, "b": 10})
            st.plotly_chart(fig, width="stretch")

            st.subheader("Tabel complet")
            st.dataframe(df.drop(columns=["Timp total (s)"]), hide_index=True, width="stretch",
                         column_config={"% din original": st.column_config.ProgressColumn(
                             "% din original", min_value=0, max_value=max(100.0, float(df["% din original"].max())),
                             format="%.1f%%")})
            d1, d2 = st.columns([1, 3])
            d1.download_button("⬇ Descarca CSV", df.to_csv(index=False).encode("utf-8"),
                               file_name=f"comparatie_{os.path.splitext(src.name)[0]}.csv", mime="text/csv")
            with st.expander("Statistici interne ale fiecarui algoritm"):
                for r in sorted(ok, key=lambda r: r.payload_len):
                    st.markdown(f"**{r.label}** — " + ", ".join(f"{k}: `{v}`" for k, v in r.stats.items()))

    if st.session_state["history"]:
        with st.expander(f"🕘 Istoricul sesiunii ({len(st.session_state['history'])} rulari, toate fisierele)"):
            st.dataframe(pd.DataFrame(st.session_state["history"]), hide_index=True, width="stretch")
            if st.button("Goleste istoricul"):
                st.session_state["history"] = []
                st.rerun()

# =================================================================== 2. vizualizare
with tab_viz:
    results = [r for r in (st.session_state.get("results") or []) if not r.error and r.segments is not None]
    if not results:
        st.info("Rulati mai intai o comparatie in primul tab. Aici vedeti apoi deciziile fiecarui algoritm.")
    else:
        win = min(trace_kb * 1024, len(src.raw))
        st.markdown(f"Deciziile inregistrate pe primii **{human(win)}** ai datelor (dupa transformari).")
        labels = [r.label for r in results]
        plain = [r.label for r in results if not r.config.chain] or labels
        shown = st.multiselect("Configuratii comparate in grafice", labels, default=plain,
                               help="Implicit: doar cele fara transformari, ca pozitiile sa fie comparabile.")
        results = [r for r in results if r.label in shown] or results
        bins = st.slider("Rezolutia graficului (intervale)", 20, 400, 120)

        # --- cost pe pozitie
        rows = []
        for r in results:
            n = len(r.trace_data or b"")
            if not n:
                continue
            width = max(1, n // bins)
            acc = np.zeros(n // width + 1)
            for s in r.segments:
                if s.length <= 0:
                    continue
                a, b = s.start, min(s.start + s.length, n)
                if a >= n:
                    continue
                per = s.bits / s.length
                ia, ib = a // width, (b - 1) // width
                if ia == ib:
                    acc[ia] += per * (b - a)
                else:
                    acc[ia] += per * ((ia + 1) * width - a)
                    acc[ia + 1:ib] += per * width
                    acc[ib] += per * (b - ib * width)
            for k in range(len(acc)):
                lo = k * width
                cnt = min(width, n - lo)
                if cnt > 0:
                    rows.append({"Configuratie": r.label, "Pozitie (octet)": lo, "Biti / octet": acc[k] / cnt})
        if rows:
            cdf = pd.DataFrame(rows)
            fig = px.line(cdf, x="Pozitie (octet)", y="Biti / octet", color="Configuratie",
                          title="Cati biti cheltuieste fiecare algoritm in fiecare zona a fisierului")
            fig.add_hline(y=8, line_dash="dot", line_color="#6b7280", annotation_text="8 biti = necomprimat")
            fig.update_layout(height=420, legend_title=None, margin={"l": 10, "r": 10, "t": 60, "b": 10})
            st.plotly_chart(fig, width="stretch")
        else:
            st.info("Sursa este goala: nu exista decizii de afisat.")
        st.caption("Unde curba coboara, algoritmul a gasit structura (repetitii, context). Comparati zonele in "
                   "care un algoritm castiga fata de altul. Configuratiile cu transformari (BWT, filtre) "
                   "au pozitiile in datele transformate.")

        # --- unde se duc bitii
        rows = []
        for r in results:
            n = len(r.trace_data or b"")
            tot = {}
            for s in r.segments:
                if s.start < n:
                    tot[s.kind] = tot.get(s.kind, 0.0) + s.bits
            for kind, bits in tot.items():
                rows.append({"Configuratie": r.label, "Tip decizie": kind, "Biti / octet": bits / max(n, 1)})
        if rows:
            fig = px.bar(pd.DataFrame(rows), x="Biti / octet", y="Configuratie", color="Tip decizie",
                         orientation="h", title="Pe ce se cheltuiesc bitii (biti pe octet de intrare)",
                         color_discrete_map={k: v[0] for k, v in KIND_COLORS.items()} | {"octet": "#f87171"})
            fig.update_layout(height=max(280, 30 * len(results) + 120), legend_title=None,
                              yaxis_title=None, margin={"l": 10, "r": 10, "t": 60, "b": 10})
            st.plotly_chart(fig, width="stretch")

        # --- segmentarea textului
        st.subheader("Segmentarea datelor, decizie cu decizie")
        default_i = next((i for i, r in enumerate(results) if r.config.algo == "lz77-opt"), 0)
        sel = st.selectbox("Configuratie", range(len(results)), index=default_i,
                           format_func=lambda i: results[i].label)
        r = results[sel]
        a1, a2 = st.columns([3, 1])
        tl = len(r.trace_data)
        show = a1.slider("Octeti afisati", 100, min(4000, tl), min(1200, tl), 100) if tl > 100 else tl
        hexmode = a2.toggle("Hex", value=False)
        data = r.trace_data
        segs = [s for s in r.segments if s.start < show]
        parts = []
        for k, s in enumerate(segs):
            chunk = data[s.start:min(s.start + s.length, show)]
            if hexmode:
                txt = " ".join(f"{b:02x}" for b in chunk) + " "
            else:
                txt = "".join(chr(b) if 32 <= b < 127 else ("↵\n" if b == 10 else "·") for b in chunk)
            if s.kind == "octet":
                t = min(s.bits / 8.0, 1.0)            # 0 biti = alb, >= 8 biti = rosu intens
                color = f"rgba(220,38,38,{0.08 + 0.75 * t:.2f})"
            else:
                pair = KIND_COLORS.get(s.kind, ("#e5e7eb", "#f3f4f6"))
                color = pair[k % 2]
            tip = f"{s.kind}: {s.length} octeti, {s.bits:.1f} biti ({s.bits / max(s.length, 1):.2f} b/octet)"
            parts.append(f'<span style="background:{color}" title="{html.escape(tip)}">{html.escape(txt)}</span>')
        legend = "".join(f'<span style="background:{v[0]}">{k}</span>' for k, v in KIND_COLORS.items()) + \
            '<span style="background:rgba(220,38,38,.6);color:white">octet (cu cat mai rosu, cu atat mai multi biti; 8 = necomprimat)</span>'
        st.markdown(f'<div class="legend">{legend}</div>', unsafe_allow_html=True)
        st.markdown(f'<div class="seg">{"".join(parts)}</div>', unsafe_allow_html=True)
        st.caption("Treceti cu mouse-ul peste un segment ca sa vedeti tipul, lungimea si costul in biti. "
                   "Culorile alternante arata granitele dintre decizii.")

# =================================================================== 3. benchmark
with tab_bench:
    st.markdown("Comparati algoritmii pe **mai multe fisiere deodata**: matrice de rezultate si clasament mediu.")
    b1, b2 = st.columns(2)
    files = b1.file_uploader("Fisiere", accept_multiple_files=True, key="bench_files")
    demos_sel = b2.multiselect("Plus seturi demo", list(demo.DEMOS),
                               default=[d for d in demo.DEMOS if not d.startswith("Video")][:4])
    b_algos = st.multiselect("Algoritmi", list(registry.ALGORITHMS), default=list(registry.ALGORITHMS),
                             format_func=lambda k: registry.ALGORITHMS[k].name, key="bench_algos")
    use_chains = st.checkbox("Incearca si lanturile presetate de transformari (pastreaza cel mai bun rezultat "
                             "al fiecarui algoritm)", value=False)
    if st.button("▶ Ruleaza benchmark", type="primary", disabled=not b_algos or not (files or demos_sel)):
        sources = [load_demo(d, limit_kb * 1024) for d in demos_sel]
        for f in files or []:
            try:
                sources.append(load_uploaded(f.getvalue(), f.name, "auto", limit_kb * 1024, frames))
            except Exception as e:                                       # noqa: BLE001
                st.error(f"{f.name}: {e}")
        bar = st.progress(0.0)
        rows = []
        total = len(sources) * len(b_algos)
        done = 0
        for s in sources:
            chains = list(engine.preset_chains(s.kind).values()) if use_chains else [[]]
            if s.kind == "video" and not use_chains:
                chains = [[("video-delta", {})]] if "video-delta" in registry.TRANSFORMS else [[]]
            for k in b_algos:
                best = None
                for ch in chains:
                    r = engine.run(s, Config(k, {}, list(ch)), verify=True, allow_partial=True)
                    if not r.error and (best is None or r.payload_len < best.payload_len):
                        best = r
                done += 1
                bar.progress(done / total, text=f"{s.name} · {registry.ALGORITHMS[k].name}")
                if best:
                    rows.append({"Fisier": s.name, "Algoritm": registry.ALGORITHMS[k].name,
                                 "% din original": round(best.percent, 2),
                                 "Lant": " → ".join(c for c, _ in best.config.chain) or "—",
                                 "Comprimare (s)": round(best.t_compress + best.t_transform, 3),
                                 "SHA-256": "✓" if best.verified else "✗"})
        bar.empty()
        st.session_state["bench"] = pd.DataFrame(rows)

    bdf = st.session_state.get("bench")
    if bdf is not None and len(bdf):
        mat = bdf.pivot_table(index="Fisier", columns="Algoritm", values="% din original", aggfunc="min")
        fig = px.imshow(mat, text_auto=".1f", aspect="auto", color_continuous_scale="RdYlGn_r",
                        title="% din original (verde = compresie buna)")
        fig.update_layout(height=120 + 50 * len(mat), margin={"l": 10, "r": 10, "t": 60, "b": 10},
                          coloraxis_colorbar_title="%")
        st.plotly_chart(fig, width="stretch")
        ranks = mat.rank(axis=1, method="min").mean().sort_values()
        rk = pd.DataFrame({"Algoritm": ranks.index, "Loc mediu": ranks.values.round(2),
                           "% mediu": mat.mean()[ranks.index].values.round(2)})
        c1, c2 = st.columns([1, 1])
        with c1:
            fig = px.bar(rk, x="Loc mediu", y="Algoritm", orientation="h", text="Loc mediu",
                         title="Clasament mediu (1 = cel mai bun pe fiecare fisier)")
            fig.update_layout(yaxis={"categoryorder": "total descending", "title": None}, height=320,
                              margin={"l": 10, "r": 10, "t": 60, "b": 10})
            st.plotly_chart(fig, width="stretch")
        with c2:
            st.dataframe(bdf, hide_index=True, width="stretch", height=320)
        st.download_button("⬇ Descarca CSV benchmark", bdf.to_csv(index=False).encode("utf-8"),
                           file_name="benchmark_bitshrink.csv", mime="text/csv")

# =================================================================== 4. comprimare / decomprimare
with tab_io:
    cA, cB = st.columns(2)
    with cA:
        st.subheader("Comprimare")
        st.caption(f"Sursa: **{src.name}**, fisierul complet ({human(src.source_bytes)}), nu esantionul de analiza.")
        akey = st.selectbox("Algoritm", list(registry.ALGORITHMS), index=list(registry.ALGORITHMS).index("lz77-opt")
                            if "lz77-opt" in registry.ALGORITHMS else 0,
                            format_func=lambda k: registry.ALGORITHMS[k].name, key="io_algo")
        a = registry.ALGORITHMS[akey]
        p = {k: v[0] for k, v in param_widgets(f"io:{akey}", a.params, multi=False).items()}
        tf = registry.transforms_for(src.kind)
        chain_keys = st.multiselect("Transformari (in ordine)", list(tf), format_func=lambda k: tf[k].name, key="io_chain")
        chain = chain_widgets("io", chain_keys, tf)
        pw = st.text_input("Parola (optional, autentifica arhiva)", type="password", key="io_pw")
        if st.button("🗜️ Comprima", type="primary"):
            with st.spinner("Comprim fisierul complet si verific..."):
                r = engine.run(full_source(), Config(akey, p, chain), password=pw or None)
            if r.error:
                st.error(r.error)
            else:
                st.session_state["io_result"] = r
        r = st.session_state.get("io_result")
        if r is not None and not r.error:
            m1, m2, m3 = st.columns(3)
            m1.metric("Arhiva .bshk", human(r.archive_len))
            m2.metric("% din original", f"{100 * r.archive_len / max(r.raw_len, 1):.1f}%")
            m3.metric("Verificare", "✓ SHA-256" if r.verified else "✗")
            st.download_button("⬇ Descarca arhiva .bshk", r.archive,
                               file_name=os.path.splitext(src.name)[0] + ".bshk", mime="application/octet-stream")
            with st.expander("Antetul arhivei"):
                st.json(engine.read_header(r.archive)[0])
    with cB:
        st.subheader("Decomprimare")
        arc = st.file_uploader("Arhiva .bshk", type=["bshk"], key="io_arc")
        arc_pw = st.text_input("Parola arhivei (daca are)", type="password", key="arc_pw")
        if arc is not None:
            try:
                rsrc, header, dt = cached_decompress(arc.getvalue(), arc_pw or None)
                st.success(f"Integritate SHA-256 verificata ✓  ·  {human(len(rsrc.raw))} restaurati in {dt:.2f} s")
                st.caption(f"Algoritm: **{header['algo']['key']}**  ·  lant: "
                           f"{' → '.join(s['key'] for s in header['chain']) or '—'}")
                if rsrc.kind == "image":
                    st.image(media.image_preview(rsrc.raw, rsrc.meta), width=360)
                elif rsrc.kind == "video":
                    st.image(media.frame_preview(rsrc.raw, rsrc.meta, 0), width=360, caption="primul cadru")
                with tempfile.TemporaryDirectory() as tmp:
                    data, fname = engine.restored_bytes(rsrc, tmp)
                if rsrc.kind != "file":
                    st.caption("Se restaureaza pixelii identici, nu fisierul original octet cu octet.")
                st.download_button("⬇ Descarca fisierul restaurat", data, file_name=fname)
                with st.expander("Antetul arhivei"):
                    st.json(header)
            except Exception as e:                                       # noqa: BLE001
                st.error(f"Arhiva respinsa: {e}")

# =================================================================== 5. plugin-uri
with tab_plug:
    top1, top2 = st.columns([3, 1])
    top1.markdown("Algoritmii si transformarile sunt **plugin-uri descoperite automat** din "
                  "`bitshrink/algorithms/`, `bitshrink/transforms/` si `plugins/`. "
                  "Adaugati un fisier `.py` si apasati butonul.")
    if top2.button("🔄 Reincarca plugin-urile", width="stretch"):
        registry.discover(reload=True)
        st.cache_data.clear()
        st.session_state.pop("results", None)
        st.rerun()
    st.subheader(f"Algoritmi ({len(registry.ALGORITHMS)})")
    for key, a in registry.ALGORITHMS.items():
        with st.expander(f"{a.name}  ·  {a.family}  ·  `{key}`"):
            st.markdown(f"{a.description}\n\n**De ce nu e greedy:** {a.why_not_greedy}")
            st.caption(f"Modul: `{registry.source_of('a', key)}`")
            if a.params:
                st.dataframe(pd.DataFrame([{"parametru": n, "eticheta": p.label, "implicit": str(p.default),
                                            "interval / valori": str(p.choices) if p.choices else f"{p.min} – {p.max}",
                                            "descriere": p.help} for n, p in a.params.items()]),
                             hide_index=True, width="stretch")
    st.subheader(f"Transformari ({len(registry.TRANSFORMS)})")
    st.dataframe(pd.DataFrame([{"cheie": k, "nume": t.name, "tipuri de date": ", ".join(sorted(t.kinds)),
                                "descriere": t.description, "modul": registry.source_of("t", k)}
                               for k, t in registry.TRANSFORMS.items()]), hide_index=True, width="stretch")
    if registry.LOAD_ERRORS:
        st.subheader("Erori de incarcare")
        for mod, err in registry.LOAD_ERRORS.items():
            st.error(f"{mod}")
            st.code(err)
    st.subheader("Cum adaug un algoritm nou")
    st.markdown("1. Copiati `plugins/_template_algoritm.py` in `plugins/algoritmul_meu.py`.\n"
                "2. Decomentati `@register_algorithm`, schimbati `key`/`name` si scrieti `compress`/`decompress`.\n"
                "3. Apasati **Reincarca plugin-urile**: algoritmul apare in toate tab-urile si in linia de comanda.")
    tpl = os.path.join(registry.PLUGIN_DIR, "_template_algoritm.py")
    if os.path.exists(tpl):
        with open(tpl, encoding="utf-8") as fh:
            st.code(fh.read(), language="python")
