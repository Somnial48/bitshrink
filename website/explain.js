"use strict";
/* „Cum lucreaza”: fiecare algoritm, animat pas cu pas, ca un ARBORE: arborele de decizii al parsarii optime
 * (variante, restul optim deja calculat, ramura aleasa), dictionarul LZW ca arbore de prefixe, arborele de
 * probabilitati al codarii aritmetice, arborele de biti al unui octet si arborele de amestec al modelelor.
 * Scenele RULEAZA algoritmul (aceleasi reguli si costuri ca nucleul C) pe cel mult 40 de octeti, alesi de
 * utilizator sau luati din tipurile de fisiere masurate (tipuri.js, generat de scripts/analiza_fisiere.py).
 * Modul de sine statator: BitExplain.open(cheie, gazda, meta, {bytes, type}), BitExplain.types(gazda, gazdaAnimatie, meta). */
(() => {
  /* ------------------------------------------------------------ utilitare */
  function el(tag, props, ...kids) {
    const n = document.createElement(tag);
    for (const [k, v] of Object.entries(props || {})) {
      if (k === "class") n.className = v;
      else if (k === "style") n.style.cssText = v;
      else if (k.startsWith("on")) n.addEventListener(k.slice(2), v);
      else if (v !== undefined && v !== null && v !== false) n.setAttribute(k, v === true ? "" : v);
    }
    for (const c of kids.flat()) if (c !== null && c !== undefined && c !== false) n.append(c);
    return n;
  }
  const NS = "http://www.w3.org/2000/svg";
  function sv(tag, attrs, ...kids) {
    const n = document.createElementNS(NS, tag);
    for (const [k, v] of Object.entries(attrs || {})) n.setAttribute(k, v);
    for (const c of kids.flat()) if (c) n.append(c);
    return n;
  }
  const txt = (s) => document.createTextNode(s);
  const num = (v, d = 1) => Number(v).toLocaleString("ro-RO", { minimumFractionDigits: d, maximumFractionDigits: d });
  const show = (c) => (c === 32 ? "␣" : c === 10 ? "↵" : c > 32 && c < 127 ? String.fromCharCode(c) : c === undefined ? "" : c.toString(16).padStart(2, "0"));
  const str = (arr) => arr.map(show).join("");
  const plural = (n, one, many) => (n === 1 ? "o singură " + one : n + " " + (n % 100 >= 20 || n % 100 === 0 ? "de " : "") + many);
  const lim = (s, n = 14) => (s.length > n ? s.slice(0, n - 1) + "…" : s);
  const bitlen = (v) => (v <= 0 ? 0 : 32 - Math.clz32(v));
  const log2 = Math.log2;
  let CW = 30;                                           /* latimea unei celule de pe banda (px); 24 pe texte lungi */
  const isText = (b) => b.every((x) => (x >= 32 && x < 127) || x === 10);

  /* ------------------------------------------------------------ banda de octeti si arcele */
  function tape(d, o = {}) {
    const row = el("div", { class: "ex-tape", style: `--cw:${CW}px` });
    d.forEach((c, i) => {
      row.append(el("div", { class: "ex-cell " + (o.cls ? o.cls(i) || "" : ""), title: "poziția " + i + ": 0x" + c.toString(16).padStart(2, "0") },
        o.top ? el("span", { class: "ex-top" }, o.top(i) ?? "") : null,
        el("b", { class: (c >= 32 && c < 127) || c === 10 ? "" : "hex" }, show(c)),
        el("span", { class: "ex-sub" }, o.sub ? o.sub(i) ?? "" : String(i))));
    });
    if (o.end !== undefined) row.append(el("div", { class: "ex-cell ex-end" }, el("span", { class: "ex-top" }, o.endTop ?? ""), el("b", {}, "⏹"), el("span", { class: "ex-sub" }, o.end)));
    return row;
  }
  function arcs(n, list, h = 90) {
    const w = (n + 1) * CW + 10;
    const s = sv("svg", { class: "ex-arcs", width: w, height: h, viewBox: `0 0 ${w} ${h}` });
    s.append(sv("defs", {}, sv("marker", { id: "exm", viewBox: "0 0 10 10", refX: "8", refY: "5", markerWidth: "5", markerHeight: "5", orient: "auto-start-reverse" }, sv("path", { d: "M0,0L10,5L0,10z", class: "ex-arrow" }))));
    for (const e of list) {
      const x1 = e.a * CW + 4, x2 = e.b * CW + 4, span = Math.abs(x2 - x1);
      const top = Math.max(8, h - 8 - Math.min(h - 22, 14 + span * 0.32));
      s.append(sv("path", { d: `M${x1},${h - 4} C${x1},${top} ${x2},${top} ${x2},${h - 4}`, class: "ex-arc " + (e.cls || ""), "marker-end": "url(#exm)" }));
      if (e.label) s.append(sv("text", { x: (x1 + x2) / 2, y: top + 2, class: "ex-arclbl " + (e.cls || ""), "text-anchor": "middle" }, txt(e.label)));
    }
    return s;
  }
  const chip = (t, cls = "") => el("span", { class: "ex-chip " + cls }, t);
  const kv = (pairs) => el("div", { class: "ex-kv" }, pairs.map(([k, v, c]) => el("div", { class: c || "" }, el("span", {}, k), el("b", {}, v))));
  function bars(items, max) {
    return el("div", { class: "ex-bars" }, items.map((it) => el("div", { class: "ex-bar " + (it.cls || "") },
      el("span", { class: "ex-bl" }, it.label),
      el("div", { class: "ex-bt" }, el("i", { style: `width:${Math.max(1.5, Math.min(100, 100 * it.value / max))}%` })),
      el("span", { class: "ex-bv" }, it.note ?? num(it.value)))));
  }
  const cols = (...k) => el("div", { class: "ex-cols" }, k);
  const box = (title, ...k) => el("div", { class: "ex-box" }, el("h4", {}, title), k);

  /* ------------------------------------------------------------ ARBORELE
   * nod: {t: eticheta, s: sub-eticheta, c: clase (t-cur, t-best, t-alt, t-memo, t-new, t-cand, t-bad, t-root, t-far),
   *       k: [copii], e: eticheta muchiei spre parinte, ec: clasa muchiei, h: explicatie la hover} */
  function tree(root, o = {}) {
    const dy = o.dy || 78, H = 40, gap = o.gap || 12;
    const wOf = (n) => Math.ceil(Math.max(32, 7.6 * [...n.t].length + 18, 6.1 * [...(n.s || "")].length + 16));
    let cur = 0, maxd = 0;
    const all = [];
    (function walk(n, dep) {
      n.w = wOf(n); n.dep = dep; maxd = Math.max(maxd, dep); all.push(n);
      if (n.k && n.k.length) {
        for (const c of n.k) walk(c, dep + 1);
        n.x = (n.k[0].x + n.k[n.k.length - 1].x) / 2;
      } else { n.x = cur + n.w / 2; cur += n.w + gap; }
    })(root, 0);
    let minX = Infinity, maxX = -Infinity;
    for (const n of all) { minX = Math.min(minX, n.x - n.w / 2); maxX = Math.max(maxX, n.x + n.w / 2); }
    const off = 8 - minX, W = Math.ceil(maxX - minX + 16), HT = maxd * dy + H + 14;
    const s = sv("svg", { class: "ex-tree", width: W, height: HT, viewBox: `0 0 ${W} ${HT}`, role: "img", "aria-label": o.label || "arbore" });
    const ge = sv("g", {}), gl = sv("g", {}), gn = sv("g", {});
    s.append(ge, gl, gn);
    for (const n of all) {
      const x = n.x + off, y = n.dep * dy + 6;
      for (const c of n.k || []) {
        const cx = c.x + off, cy = c.dep * dy + 6, my = (y + H + cy) / 2;
        const draw = /t-best|t-cand/.test(c.ec || "");
        ge.append(sv("path", Object.assign({ d: `M${x},${y + H} C${x},${my} ${cx},${my} ${cx},${cy}`, class: "ex-te " + (c.ec || "") }, draw ? { pathLength: "1" } : {})));
        if (c.e) {
          const tw = 6.3 * [...c.e].length + 14, lx = x + (cx - x) * 0.78, ly = cy - 14;       /* chiar deasupra copilului */
          gl.append(sv("g", { class: "ex-tlg " + (c.ec || "") }, sv("rect", { x: lx - tw / 2, y: ly - 9, width: tw, height: 18, rx: 9 }),
            sv("text", { x: lx, y: ly + 4, "text-anchor": "middle" }, txt(c.e))));
        }
      }
      const inner = sv("g", { class: "ex-tn " + (n.c || "") },
        sv("rect", { x: 0, y: 0, width: n.w, height: H, rx: 10 }),
        sv("text", { x: n.w / 2, y: n.s ? 17 : 25, "text-anchor": "middle", class: "ex-tt" }, txt(n.t)),
        n.s ? sv("text", { x: n.w / 2, y: 32, "text-anchor": "middle", class: "ex-ts" }, txt(n.s)) : null,
        n.h ? sv("title", {}, txt(n.h)) : null);
      inner.style.animationDelay = (n.dep * 0.08).toFixed(2) + "s";
      gn.append(sv("g", { transform: `translate(${(x - n.w / 2).toFixed(1)},${y})` }, inner));
    }
    return el("div", { class: "ex-treewrap" }, s);
  }

  /* ------------------------------------------------------------ parsare optima: drum minim + arborele de decizii */
  function pickShown(os, best, m = 4) {
    const s = os.slice().sort((a, b) => a.tot - b.tot).slice(0, m);
    if (!s.includes(best)) s.unshift(best);
    for (const k of new Set(os.map((o) => o.kind))) if (!s.some((o) => o.kind === k)) s.push(os.filter((o) => o.kind === k).sort((a, b) => a.tot - b.tot)[0]);
    return s.sort((a, b) => a.tot - b.tot);
  }
  /* programare dinamica de la coada: rest[i] = costul optim de la i la final */
  function backward(n, optionsAt) {
    const rest = new Array(n + 1).fill(0), best = new Array(n), shown = new Array(n), count = new Array(n);
    for (let i = n - 1; i >= 0; i--) {
      const os = optionsAt(i).map((o) => Object.assign(o, { rest: rest[o.to], tot: o.ecost + rest[o.to] }));
      let b = os[0];
      for (const o of os) if (o.tot < b.tot - 1e-9 || (Math.abs(o.tot - b.tot) < 1e-9 && o.to > b.to)) b = o;
      rest[i] = b.tot; best[i] = b; shown[i] = pickShown(os, b); count[i] = os.length;
    }
    const path = [];
    for (let i = 0; i < n; i = best[i].to) path.push(Object.assign({ i }, best[i]));
    return { rest, best, shown, count, path };
  }
  function walkSteps(W, n, fmt, what) {
    return W.path.map((t, j) => ({
      walk: true, p: t.i, j, best: W.best[t.i], options: W.shown[t.i], next: t.to < n ? W.shown[t.to].slice(0, 3) : null,
      prev: j ? { p: W.path[j - 1].i, label: W.path[j - 1].label } : null, path: W.path, rest: W.rest,
      title: `Drumul ales, pasul ${j + 1} din ${W.path.length}: poziția ${t.i}`,
      text: `Din poziția ${t.i} există ${plural(W.count[t.i], "variantă", "variante")}${W.count[t.i] > 1 ? "; arborele arată cele mai ieftine" : ""}. Fiecare ramură costă cât ${what} ei plus restul optim de după ea, ` +
            `deja calculat (chenar punctat). Câștigă ${t.label}: ${fmt(t.ecost)} + ${fmt(t.rest)} = ${fmt(t.tot)}. Sub ea, cu gri, variantele de la pasul următor.`,
    }));
  }
  function decisionTree(st, fmt) {
    const cur = { t: "poziția " + st.p, s: "optim de aici: " + fmt(st.best.tot), c: "t-cur", k: [] };
    for (const o of st.options) {
      const b = o === st.best;
      const nd = { t: lim(o.label, 16), s: fmt(o.ecost) + " + " + fmt(o.rest) + " = " + fmt(o.tot), c: (b ? "t-best" : "t-alt t-memo") + " t-" + o.kind + " t-new", ec: b ? "t-best" : "t-alt", h: o.label };
      if (b && st.next) nd.k = st.next.map((x) => ({ t: lim(x.label, 16), s: "= " + fmt(x.tot), c: "t-alt t-far t-" + x.kind + " t-new", ec: "t-alt", h: x.label }));
      cur.k.push(nd);
    }
    if (!st.prev) return cur;
    cur.e = lim(st.prev.label, 18); cur.ec = "t-best";
    return { t: "poziția " + st.prev.p, s: "pasul anterior", c: "t-best t-root", k: [cur] };
  }
  function pathTape(d, st, extra = {}) {
    const tok = (i) => st.path.findIndex((t) => i >= t.i && i < t.to);
    return tape(d, Object.assign({
      cls: (i) => { const k = tok(i); if (k < 0) return ""; const t = st.path[k]; if (st.j !== undefined && k > st.j) return ""; if (st.j === k) return "x-cur"; return t.kind + (t.i === i ? " start" : ""); },
    }, extra));
  }

  /* ============================================================ scenele */
  const S = {};

  /* ------------------------------------------------------------ Stocare */
  S.store = {
    example: "Orice fisier, neschimbat.",
    build(d) {
      const steps = [{ title: "Datele de intrare", text: "Stocarea nu ia nicio decizie: fiecare octet trece neschimbat, 8 biți. E linia de bază față de care se măsoară ceilalți algoritmi; arhivatorul o alege singur pentru fișierele deja comprimate (JPEG, MP4, ZIP), unde nimic nu mai câștigă.", k: 0 }];
      for (let k = 4; k < d.length + 4; k += 4) steps.push({ title: "Copiere", text: `Octeții ${Math.min(k, d.length)} din ${d.length} au fost copiați.`, k: Math.min(k, d.length) });
      steps.push({ title: "Rezultat", text: `${d.length} octeți intră, ${d.length} ies: ${d.length * 8} biți, plus antetul arhivei.`, k: d.length, done: true });
      return steps;
    },
    render(st, d) {
      return [tape(d, { cls: (i) => (i < st.k ? "x-ok" : "dim"), sub: (i) => (i < st.k ? "8 b" : "") }),
        kv([["biți scriși", String(st.k * 8)], ["biți la intrare", String(d.length * 8)], ["raport", st.done ? "100%" : "…"]])];
    },
  };

  /* ------------------------------------------------------------ RLE-optim */
  S["rle-opt"] = {
    example: "xyzzyxwwvuttsrqqqqqqqqqqq",
    build(d) {
      const n = d.length, run = new Array(n).fill(1);
      for (let i = n - 2; i >= 0; i--) run[i] = d[i] === d[i + 1] ? run[i + 1] + 1 : 1;
      const W = backward(n, (i) => {
        const os = [];
        for (let k = 1; k <= Math.min(128, n - i); k++) os.push({ to: i + k, kind: "lit", ecost: 1 + k, label: "literal «" + str(d.slice(i, i + k)) + "»" });
        for (let k = 2; k <= Math.min(129, run[i]); k++) os.push({ to: i + k, kind: "run", ecost: 2, label: "«" + show(d[i]) + "» ×" + k });
        return os;
      });
      const fmt = (v) => v + " o", st_run = (i) => run[i] >= 2;
      const steps = [{ title: "1. Repetițiile", phase: 0, run, text: "Deasupra fiecărei poziții: câte caractere identice încep acolo. O repetiție costă 2 octeți (lungime + valoare), oricât de lungă (până la 129); un bloc literal costă 1 + lungimea lui." }];
      for (let i = n - 1; i >= 0; i--)
        steps.push({ title: `2. Arborele de la poziția ${i}`, phase: 1, i, run, W, st: { p: i, best: W.best[i], options: W.shown[i] },
          text: `Calculul merge de la coadă spre început, așa că tot ce e la dreapta e deja rezolvat. Din poziția ${i}: ${plural(W.count[i], "ramură", "ramuri")} (${n - i === 1 ? "literalul ultimului caracter" : "literal de 1…" + Math.min(128, n - i) + (st_run(i) ? " sau repetiție" : "")}). ` +
                `Fiecare = costul blocului + restul optim (deja știut). Cea mai ieftină: ${W.best[i].label}, ${W.best[i].tot} octeți până la final.` });
      steps.push(...walkSteps(W, n, fmt, "blocul").map((s) => Object.assign(s, { phase: 2, run })));
      steps.push({ title: "3. Rezultat", phase: 3, run, W, path: W.path,
        text: `Arhiva RLE are ${W.rest[0]} octeți din ${n}: ${W.path.length} blocuri. Repetițiile scurte rămân în blocuri literale, unde nu costă nimic în plus.` });
      return steps;
    },
    render(st, d) {
      const fmt = (v) => v + " o";
      if (st.phase === 0) return [tape(d, { cls: (i) => (st.run[i] >= 2 ? "run-soft" : ""), top: (i) => (st.run[i] >= 2 ? "×" + st.run[i] : "") })];
      if (st.phase === 1) return [
        tape(d, { cls: (i) => (i === st.i ? "x-cur" : i > st.i ? "x-done" : ""), sub: (i) => (i >= st.i ? st.W.rest[i] + "o" : ""), end: "0o" }),
        tree(decisionTree(st.st, fmt), { label: "arborele de decizii" })];
      if (st.phase === 2) return [pathTape(d, st), tree(decisionTree(st, fmt), { label: "drumul ales" })];
      return [pathTape(d, st),
        el("div", { class: "ex-toks" }, st.path.map((t) => chip(t.label + " · " + t.ecost + " o", t.kind))),
        bars([{ label: "original", value: d.length, note: d.length + " octeți" }, { label: "RLE-optim", value: st.W.rest[0], cls: "good", note: st.W.rest[0] + " octeți" }], Math.max(d.length, st.W.rest[0]))];
    },
  };

  /* ------------------------------------------------------------ LZW-FP: dictionarul ca arbore de prefixe */
  function trie(d, entries, i, bestL, L, addCode) {
    const key = (a) => a.join(",");
    const nodes = new Map();
    const firsts = [...new Set(d)].sort((a, b) => a - b);
    for (const b of firsts) nodes.set(key([b]), { t: show(b), s: "#" + b, k: [], c: "", ec: "" });
    for (const e of entries) {
      const n = { t: show(e.s[e.s.length - 1]), s: "#" + e.code, k: [], c: "", ec: "", h: "«" + str(e.s) + "»" };
      nodes.set(key(e.s), n);
      const par = nodes.get(key(e.s.slice(0, -1)));
      if (par) par.k.push(n);
    }
    if (i !== undefined && i < d.length)
      for (let l = 1; l <= L; l++) {
        const n = nodes.get(key(d.slice(i, i + l)));
        if (!n) break;
        if (l <= bestL) { n.c += " t-best"; n.ec = "t-best"; if (l === bestL) n.c += " t-cur"; } else { n.c += " t-cand"; n.ec = "t-cand"; }
      }
    if (addCode !== undefined && addCode !== null) for (const n of nodes.values()) if (n.s === "#" + addCode) n.c += " t-new t-add";
    const used = firsts.filter((b) => { const n = nodes.get(key([b])); return n.k.length || n.c; });
    const root = { t: "dicționar", s: `${256 + entries.length} fraze`, c: "t-root", k: used.map((b) => nodes.get(key([b]))) };
    if (firsts.length > used.length) root.k.push({ t: "…", s: `+${firsts.length - used.length} octeți`, c: "t-alt t-memo", ec: "t-alt", h: "octeți din text fără fraze mai lungi încă" });
    return root;
  }
  S["lzw-fp"] = {
    example: "abababcabababcababcabab",
    build(d) {
      const n = d.length, dict = new Map(), names = [];
      for (let c = 0; c < 256; c++) { dict.set(String.fromCharCode(c), c); names[c] = [c]; }
      let size = 256, maxLen = 1, prev = -1, i = 0, bits = 0;
      const key = (a) => String.fromCharCode(...a);
      const longest = (p) => { if (p >= n) return 0; let l = 1; while (p + l < n && dict.has(key(d.slice(p, p + l + 1)))) l++; return l; };
      const steps = [{ title: "Arborele de prefixe", entries: [], emitted: [], i: 0,
        text: "Dicționarul LZW este un arbore: fiecare drum de la rădăcină este o frază, iar fiecare nod are un cod. La început are doar cele 256 de octeți (aici apar doar cei din text). Fiecare cod scris adaugă un nod nou: fraza anterioară + primul caracter al celei curente." }];
      const emitted = [], entries = [];
      while (i < n) {
        let add = null;
        if (prev >= 0) {
          const s = names[prev].concat(d[i]), k = key(s);
          if (!dict.has(k)) { dict.set(k, size); names[size] = s; maxLen = Math.max(maxLen, s.length); add = size; entries.push({ code: size, s }); } else names[size] = null;
          size++;
        }
        const L = longest(i);
        let bestL = L, best = L + longest(i + L);
        for (let l = L - 1; l > 0; l--) {
          if (l + maxLen <= best) break;
          const v = l + longest(i + l);
          if (v > best) { best = v; bestL = l; }
        }
        const phrase = d.slice(i, i + bestL), code = dict.get(key(phrase)), w = Math.max(8, bitlen(size - 1));
        bits += w;
        emitted.push({ i, l: bestL, code, w, short: bestL < L });
        steps.push({ title: `Poziția ${i}: fraza «${str(phrase)}» → codul ${code}`, i, L, bestL, add, entries: entries.slice(), emitted: emitted.slice(), bits, w,
          text: `Se coboară în arbore cât timp textul se potrivește: cea mai lungă frază de aici are ${L} ${L === 1 ? "caracter" : "caractere"}. ` +
                (bestL < L ? `Algoritmul se uită și unde ajunge fraza următoare și alege doar ${bestL} (verde), nu ${L} (punctat): împreună acoperă ${best} caractere. `
                           : `Fraza aleasă e drumul verde. `) +
                (add !== null ? `Nodul nou #${add} (marcat) e fraza anterioară + «${show(d[i])}». ` : "") + `Codul ${code} se scrie pe ${w} biți.` });
        prev = code; i += bestL;
      }
      steps.push({ title: "Rezultat", done: true, emitted, bits, i: n, entries,
        text: `${emitted.length} coduri, ${bits} biți din ${n * 8}. Arborele a crescut cu ${entries.length} noduri; decodorul îl reconstruiește identic, fără să fie scris în arhivă.` });
      return steps;
    },
    render(st, d) {
      const n = d.length, out = [];
      const tok = (i) => st.emitted.find((t) => i >= t.i && i < t.i + t.l);
      out.push(tape(d, {
        cls: (i) => { if (st.done) return (tok(i)?.i === i ? "start " : "") + "lit"; if (i >= st.i && i < st.i + (st.bestL || 0)) return "x-cur"; if (i >= st.i && i < st.i + (st.L || 0)) return "cand"; return i < st.i ? "x-done" : ""; },
        sub: (i) => { const t = tok(i); return t && t.i === i ? "#" + t.code : ""; },
      }));
      out.push(tree(trie(d, st.entries, st.done ? undefined : st.i, st.bestL, st.L, st.add), { dy: 64, gap: 8, label: "arborele de prefixe" }));
      out.push(el("div", { class: "ex-toks" }, st.emitted.map((t) => chip("#" + t.code + " · " + t.w + " b", t.short ? "best" : "lit"))));
      if (st.done) out.push(bars([{ label: "original", value: n * 8, note: n * 8 + " biți" }, { label: "LZW-FP", value: st.bits, cls: "good", note: st.bits + " biți" }], Math.max(n * 8, st.bits)));
      return out;
    },
  };

  /* ------------------------------------------------------------ LZ77-optim */
  const LZ_MIN = 3, CLS = [3, 5, 9, 17, 33, 65, 129, 257];
  const lenCost = (L) => 2 * bitlen(L - LZ_MIN + 1) - 1, distCost = (dd) => 5 + bitlen(dd) - 1;
  function lzEdges(d) {                                   /* ca in nucleu: candidatii din cel mai recent spre cel mai vechi */
    const n = d.length, edges = [];
    for (let i = 0; i < n; i++) {
      const list = [], maxl = n - i;
      let best = LZ_MIN - 1, tries = 16;
      if (maxl >= LZ_MIN) for (let p = i - 1; p >= 0 && tries > 0; p--) {
        if (d[p] !== d[i] || d[p + 1] !== d[i + 1] || d[p + 2] !== d[i + 2]) continue;
        tries--;
        let l = 0; while (l < maxl && d[p + l] === d[i + l]) l++;
        if (l > best) {
          for (const c of CLS) if (best < c && c < l) list.push({ L: c, dist: i - p });
          list.push({ L: l, dist: i - p }); best = l;
          if (l === maxl) break;
        }
      }
      edges.push(list);
    }
    return edges;
  }
  function shortest(n, edges, litCost, copyCost) {
    const cost = new Array(n + 1).fill(Infinity);
    cost[0] = 0;
    for (let i = 0; i < n; i++) {
      cost[i + 1] = Math.min(cost[i + 1], cost[i] + litCost(i));
      for (const e of edges[i]) cost[i + e.L] = Math.min(cost[i + e.L], cost[i] + copyCost(e, i));
    }
    return cost;
  }
  const copyLabel = (e) => `copiază ${e.L} de la −${e.dist}`;
  S["lz77-opt"] = {
    example: "abcdef-bcdefgh-abcdefgh",
    build(d) {
      const n = d.length, edges = lzEdges(d), cost = new Array(n + 1).fill(Infinity);
      cost[0] = 0;
      const steps = [{ title: "1. Graful pozițiilor", phase: 0, cost: cost.slice(),
        text: "Fiecare graniță dintre caractere e un nod. Un literal (9 biți) duce la nodul următor; o copiere (lungime, distanță) sare peste mai multe caractere, cu un cost exact în biți. Arhiva este drumul cel mai ieftin de la început la final." }];
      for (let i = 0; i < n; i++) {
        const list = [{ a: i, b: i + 1, c: cost[i] + 9, lit: true }];
        for (const e of edges[i]) list.push({ a: i, b: i + e.L, c: cost[i] + 1 + lenCost(e.L) + distCost(e.dist), e });
        for (const x of list) { x.better = x.c < cost[x.b]; if (x.better) cost[x.b] = x.c; }
        steps.push({ title: `2. Relaxare din nodul ${i}`, phase: 1, i, list, cost: cost.slice(),
          text: edges[i].length ? `Din nodul ${i} pleacă un literal și ${edges[i].length} copieri (toate lungimile utile ale potrivirilor anterioare). Fiecare ramură propune un cost pentru nodul unde ajunge; verde = a găsit un drum mai ieftin.`
            : `Din nodul ${i} nu există potriviri de minim 3 caractere: doar literalul.` });
      }
      const W = backward(n, (i) => [{ to: i + 1, kind: "lit", ecost: 9, label: "literal «" + show(d[i]) + "»" }]
        .concat(edges[i].map((e) => ({ to: i + e.L, kind: "copy", ecost: 1 + lenCost(e.L) + distCost(e.dist), label: copyLabel(e), e }))));
      steps.push(...walkSteps(W, n, (v) => v + " b", "jetonul").map((s) => Object.assign(s, { phase: 2 })));
      steps.push({ title: "3. Rezultat", phase: 3, W, path: W.path,
        text: `Drumul minim: ${W.rest[0]} biți din ${n * 8}, cu ${W.path.filter((t) => t.kind === "copy").length} copieri și ${W.path.filter((t) => t.kind === "lit").length} literali.` });
      return steps;
    },
    render(st, d) {
      const n = d.length, fmt = (v) => v + " b";
      if (st.phase <= 1) {
        const out = [];
        if (st.phase === 1) out.push(arcs(n, st.list.map((x) => ({ a: x.a, b: x.b, cls: (x.lit ? "lit" : "copy") + (x.better ? " best" : ""), label: x.lit ? "9" : String(x.c - st.cost[x.a]) })), 100));
        out.push(tape(d, {
          cls: (i) => (st.phase === 1 ? (i === st.i ? "x-cur" : i < st.i ? "x-done" : "") : ""),
          top: (i) => (Number.isFinite(st.cost[i]) ? String(st.cost[i]) : ""), end: String(n), endTop: Number.isFinite(st.cost[n]) ? String(st.cost[n]) : "∞",
        }));
        if (st.phase === 1) out.push(tree({ t: "nodul " + st.i, s: "drum până aici: " + st.cost[st.i] + " b", c: "t-cur", k: st.list.map((x) => ({
          t: x.lit ? "literal «" + show(d[st.i]) + "»" : lim(copyLabel(x.e), 18), s: "→ nodul " + x.b + ": " + x.c + " b", c: (x.better ? "t-best t-new" : "t-alt t-memo t-new") + (x.lit ? " t-lit" : " t-copy"),
          ec: x.better ? "t-best" : "t-alt", e: x.better ? "mai ieftin" : "nu ajută" })) }, { label: "relaxare" }));
        return out;
      }
      if (st.phase === 2) return [pathTape(d, st, { top: (i) => String(st.rest[i]) }), tree(decisionTree(st, fmt), { label: "drumul ales" })];
      return [arcs(n, st.path.filter((t) => t.kind === "copy").map((t) => ({ a: t.i, b: t.to, cls: "best copy", label: "←" + t.e.dist + "·" + t.e.L })), 100),
        pathTape(d, st),
        el("div", { class: "ex-toks" }, st.path.map((t) => chip(t.label + " · " + t.ecost + " b", t.kind))),
        bars([{ label: "original", value: n * 8, note: n * 8 + " biți" }, { label: "LZ77-optim", value: st.W.rest[0], cls: "good", note: st.W.rest[0] + " biți" }], n * 8)];
    },
  };

  /* ------------------------------------------------------------ Aritmetic: arborele de probabilitati */
  function probTree(levels, coded) {
    const root = { t: coded > levels.length ? "…" : "[0, 1)", s: coded > levels.length ? "simbolurile de dinainte" : "tot intervalul", c: "t-root", k: [] };
    let par = root;
    levels.forEach((L, li) => {
      const last = li === levels.length - 1;
      const top = L.opts.filter((o) => o.sym >= 0).sort((a, b) => b.p - a.p);
      const vis = top.slice(0, 5);
      if (!vis.some((o) => o.sym === L.c)) vis.push(top.find((o) => o.sym === L.c));
      const restP = 1 - vis.reduce((a, o) => a + o.p, 0);
      const chosen = vis.find((o) => o.sym === L.c), others = vis.filter((o) => o !== chosen), half = Math.ceil(others.length / 2);
      let next = null;
      for (const o of [...others.slice(0, half), chosen, ...others.slice(half)]) {
        const ch = o.sym === L.c;
        const nd = { t: "«" + show(o.sym) + "»", s: ch ? `p ${num(o.p, 2)} · ${num(-log2(o.p), 1)} b` : "p " + num(o.p, 2),
          c: (ch ? (last ? "t-cur t-best" : "t-best") : "t-alt") + (last ? " t-new" : ""), ec: ch ? "t-best" : "t-alt" };
        par.k.push(nd);
        if (ch) next = nd;
      }
      if (restP > 0.0005) par.k.push({ t: "alte", s: "p " + num(restP, 2), c: "t-alt t-memo" + (last ? " t-new" : ""), ec: "t-alt", h: "celelalte simboluri posibile" });
      next.k = [];
      par = next;
    });
    return root;
  }
  S.arith = {
    example: "abracadabra",
    build(d) {
      const syms = [...[...new Set(d)].sort((a, b) => a - b), -1], cnt = new Map(syms.map((s) => [s, 1]));   /* -1 = ceilalti octeti */
      let lo = 0, hi = 1, bits = "", total = 0;
      const hist = [];
      const steps = [{ title: "Arborele de probabilități", lo, hi, cnt: new Map(cnt), k: -1, bits, total, levels: [],
        text: `Fiecare simbol este o ramificare: fiecare ramură are probabilitatea ei, iar mesajul este un drum prin arbore. Costul unui drum este suma costurilor ramurilor, −log₂ p fiecare. Modelul pornește cu contoare egale pentru cele ${syms.length - 1} simboluri din text (plus „alte”) și învață pe parcurs.` }];
      d.forEach((c, k) => {
        const sum = [...cnt.values()].reduce((a, b) => a + b, 0);
        let acc = 0; for (const s of syms) { if (s === c) break; acc += cnt.get(s); }
        const p = cnt.get(c) / sum, w = hi - lo, plo = lo, phi = hi;
        hist.push({ opts: syms.map((s) => ({ sym: s, p: cnt.get(s) / sum })), c });
        lo = plo + w * acc / sum; hi = lo + w * p; total += -log2(p);
        let out = "";
        for (;;) {
          if (hi <= 0.5) { out += "0"; lo *= 2; hi *= 2; } else if (lo >= 0.5) { out += "1"; lo = lo * 2 - 1; hi = hi * 2 - 1; } else break;
        }
        bits += out;
        steps.push({ title: `Simbolul «${show(c)}» (${k + 1} din ${d.length})`, k, c, p, plo, phi, lo, hi, cnt: new Map(cnt), bits, out, total, levels: hist.slice(-3),
          text: `Ramura «${show(c)}» are P = ${cnt.get(c)}/${sum} = ${num(p, 3)}, deci costă ${num(-log2(p), 2)} biți. Intervalul se restrânge la felia ei.` +
                (out ? ` Începutul intervalului nu se mai poate schimba: ies biții „${out}”, iar intervalul se mărește din nou.` : " Încă nu iese niciun bit.") +
                ` Apoi contorul lui «${show(c)}» crește, deci ramura lui va fi mai groasă data viitoare.` });
        cnt.set(c, cnt.get(c) + 1);
      });
      steps.push({ title: "Rezultat", done: true, lo, hi, cnt, bits, total, k: d.length, levels: [],
        text: `${d.length} simboluri, ${num(total, 1)} biți în total (${num(total / d.length, 2)} pe simbol), fără rotunjire la biți întregi: ramurile probabile costă sub 1 bit. În aplicație se codează biții octetului unul câte unul (vezi „Bit cu bit”), dar ideea e aceeași.` });
      return steps;
    },
    render(st, d) {
      const out = [tape(d, { cls: (i) => (i === st.k ? "x-cur" : i < st.k ? "x-done" : "") })];
      if (st.levels.length) out.push(tree(probTree(st.levels, st.k + 1), { dy: 70, label: "arborele de probabilități" }));
      if (st.plo !== undefined) {
        const syms = [...st.cnt.keys()], sum = [...st.cnt.values()].reduce((a, b) => a + b, 0);
        const bar = el("div", { class: "ex-ival" });
        for (const s of syms) {
          const c = st.cnt.get(s);
          bar.append(el("div", { class: "ex-slice" + (s === st.c ? " x-hit" : ""), style: `width:${100 * c / sum}%` }, el("b", {}, s < 0 ? "alte" : show(s)), el("span", {}, num(c / sum, 2))));
        }
        out.push(el("div", { class: "ex-ivwrap" }, el("div", { class: "ex-ivlbl" }, el("span", {}, num(st.plo, 4)), el("span", {}, "intervalul curent, împărțit în felii"), el("span", {}, num(st.phi, 4))), bar));
      }
      out.push(kv([["biți ieșiți", st.bits || "—", "mono"], ["cost exact", num(st.total, 2) + " b"], ["la intrare", d.length * 8 + " b"]]));
      if (st.done) out.push(bars([{ label: "original", value: d.length * 8, note: d.length * 8 + " biți" }, { label: "aritmetic", value: st.total, cls: "good", note: num(st.total, 1) + " biți" }], d.length * 8));
      return out;
    },
  };

  /* ------------------------------------------------------------ Context mixing: arborele de biti + arborele de amestec */
  function byteTree(bits, pos, d) {
    const root = { t: "octetul " + (pos + 1), s: "«" + show(d[pos]) + "» = " + d[pos].toString(2).padStart(8, "0"), c: "t-root", k: [] };
    let par = root;
    bits.forEach((b, j) => {
      const last = j === bits.length - 1;
      const mk = (v) => {
        const p = v ? b.p1 : 1 - b.p1, ch = v === b.y;
        return { t: String(v), s: ch ? `p ${num(p, 2)} · ${num(-log2(p), 2)} b` : "p " + num(p, 2), c: (ch ? (last ? "t-cur t-best" : "t-best") : "t-alt") + (last ? " t-new" : ""), ec: ch ? "t-best" : "t-alt" };
      };
      const n0 = mk(0), n1 = mk(1);
      par.k = [n0, n1];
      par = b.y ? n1 : n0;
    });
    return root;
  }
  S["cm-mix"] = {
    example: "the theme then the thesis",
    build(d) {
      const sig = (x) => 1 / (1 + Math.exp(-x)), st_ = (p) => Math.log(p / (1 - p)), clip = (p) => Math.min(0.999, Math.max(0.001, p));
      const names = ["ordin 0", "ordin 1", "ordin 2", "potrivire"], tabs = [new Map(), new Map(), new Map()];
      const w = [0.3, 0.3, 0.3, 0.3], solo = [0, 0, 0, 0];
      let total = 0;
      const steps = [{ title: "Doi arbori: biții octetului și amestecul", bit: -1, w: w.slice(), names,
        text: "Fiecare octet este un drum de 8 pași într-un arbore binar: la fiecare nod, bitul următor e 0 sau 1. Probabilitatea fiecărei ramuri vine din al doilea arbore: patru modele (după biții deja văzuți, după octetul anterior, după ultimii doi și după ce a urmat data trecută în același context) se unesc într-un singur nod de amestec, cu ponderi învățate." }];
      const maxBits = d.length * 8, shownBits = Math.min(maxBits, 80);
      for (let pos = 0, b = 0; pos < d.length; pos++) {
        const c = d[pos], bitsArr = [];
        let match = -1;
        for (let q = pos - 1; q >= 2; q--) if (d[q - 1] === d[pos - 1] && d[q - 2] === d[pos - 2]) { match = q; break; }
        let node = 1;
        for (let k = 7; k >= 0; k--, b++) {
          const y = (c >> k) & 1;
          const keys = ["" + node, (d[pos - 1] ?? 0) + ":" + node, (d[pos - 2] ?? 0) + "," + (d[pos - 1] ?? 0) + ":" + node];
          const ps = keys.map((key, m) => { const e = tabs[m].get(key) || [0, 0]; return (e[1] + 0.4) / (e[0] + e[1] + 0.8); });
          let pm = 0.5;
          if (match >= 0) { const exp = (d[match] >> k) & 1, pre = d[match] >> (k + 1), cur = c >> (k + 1); pm = pre === cur ? (exp ? 0.92 : 0.08) : 0.5; }
          ps.push(pm);
          const inp = ps.map((p) => st_(clip(p)));
          const mix = sig(inp.reduce((a, x, i) => a + x * w[i], 0)), pmix = clip(mix);
          const cost = -log2(y ? pmix : 1 - pmix);
          total += cost;
          ps.forEach((p, i) => { solo[i] += -log2(y ? clip(p) : 1 - clip(p)); });
          const err = y - mix, wOld = w.slice();
          for (let i = 0; i < 4; i++) w[i] += 0.12 * err * inp[i];
          keys.forEach((key, m) => { const e = tabs[m].get(key) || [0, 0]; e[y]++; tabs[m].set(key, e); });
          bitsArr.push({ y, p1: pmix });
          if (b < shownBits) steps.push({ title: `Octetul «${show(c)}», bitul ${8 - k} din 8`, pos, k, y, ps, wOld, w: w.slice(), mix: pmix, cost, total, solo: solo.slice(), bits: bitsArr.slice(), names,
            text: `În arborele de amestec, fiecare model dă P(bit = 1), iar nodul de amestec le combină după ponderi. Ramura ${y} a octetului avea probabilitatea ${num(y ? pmix : 1 - pmix, 2)}: costă ${num(cost, 2)} biți. ` +
                  `Eroarea (${num(err, 2)}) mută ponderile spre modelele care au avut dreptate (verde) și le scade pe ale celor care au greșit (roșu).` });
          node = (node << 1) | y;
        }
      }
      steps.push({ title: "Rezultat", done: true, total, solo, names, w: w.slice(), bit: maxBits,
        text: `Pe tot textul (${maxBits} biți; pașii de mai sus arată primii ${shownBits / 8} octeți), amestecul a costat ${num(total, 1)} biți. Fiecare model singur: ${solo.map((s, i) => names[i] + " " + num(s, 1)).join(", ")}. În aplicație arborele de amestec are 14 modele și două niveluri de rețele.` });
      return steps;
    },
    render(st, d) {
      const out = [tape(d.slice(0, 10), { cls: (i) => (st.pos === i ? "x-cur" : st.done || (st.pos !== undefined && i < st.pos) ? "x-done" : "") })];
      if (st.ps) {
        const mixT = { t: "amestec", s: "P(1) = " + num(st.mix, 2), c: "t-cur", k: st.ps.map((p, i) => {
          const neutral = Math.abs(p - 0.5) < 0.03, good = (p > 0.5) === (st.y === 1);
          return { t: st.names[i], s: "P(1) = " + num(p, 2), c: (neutral ? "t-alt" : good ? "t-best" : "t-bad") + " t-new", e: "w " + num(st.wOld[i], 2) + "→" + num(st.w[i], 2), ec: neutral ? "t-alt" : good ? "t-best" : "t-bad" };
        }) };
        out.push(cols(box("Arborele octetului", tree(byteTree(st.bits, st.pos, d), { dy: 52, gap: 8, label: "arborele de biți" })),
          box("Arborele de amestec", tree(mixT, { dy: 96, gap: 34, label: "arborele de amestec" }),
            kv([["bitul real", String(st.y)], ["cost", num(st.cost, 2) + " b", st.cost < 1 ? "good" : "x-bad"], ["total", num(st.total, 1) + " b"]]))));
      }
      if (st.done) out.push(bars([...st.solo.map((s, i) => ({ label: st.names[i] + " singur", value: s, cls: "x-bad", note: num(s, 1) + " b" })), { label: "amestec", value: st.total, cls: "good", note: num(st.total, 1) + " b" }], Math.max(...st.solo, st.total)));
      return out;
    },
  };

  /* ------------------------------------------------------------ LZ-aritmetic: preturi reinvatate, apoi drumul final */
  S["lz-arith"] = {
    example: "abcdeabcdeXabcdeabcdeYabcde",
    build(d) {
      const n = d.length, edges = lzEdges(d), steps = [];
      let price = { lit: () => 9, copy: (e) => 1 + lenCost(e.L) + distCost(e.dist), name: "prețuri de pornire (ca la LZ77)" };
      let prevKey = "", W = null, first = 0;
      steps.push({ title: "Aceleași potriviri, prețuri care se învață", pass: 0,
        text: "Ca la LZ77, arhiva este un drum în arborele de decizii al pozițiilor. Diferența: prețul fiecărei ramuri vine din statisticile drumului de la trecerea anterioară (cât de des apar literalii, ce lungimi și distanțe), iar totul se codează aritmetic, deci prețurile sunt fracționare." });
      for (let pass = 1; pass <= 3; pass++) {
        const P = price;
        W = backward(n, (i) => [{ to: i + 1, kind: "lit", ecost: P.lit(i), label: "literal «" + show(d[i]) + "»" }]
          .concat(edges[i].map((e) => ({ to: i + e.L, kind: "copy", ecost: P.copy(e), label: copyLabel(e), e }))));
        if (pass === 1) first = W.rest[0];
        const key = W.path.map((t) => t.i + ":" + t.to).join(" ");
        const nl = W.path.filter((t) => t.kind === "lit").length, nc = W.path.length - nl;
        steps.push({ title: `Trecerea ${pass}: ${P.name}`, pass, W, path: W.path, nl, nc,
          text: `Cu ${P.name}, drumul minim are ${nl} literali și ${nc} copieri, ~${num(W.rest[0], 1)} biți estimați.` + (prevKey ? (prevKey === key ? " Drumul nu s-a mai schimbat: iterația se oprește." : " Drumul s-a schimbat față de trecerea anterioară.") : "") +
                " Arborele arată prima decizie de copiere, cu prețurile acestei treceri." });
        prevKey = key;
        const fl = (nl + 0.5) / (nl + nc + 1), lens = new Map(), dists = new Map(), lits = new Map();
        for (const t of W.path) {
          if (t.kind === "lit") lits.set(d[t.i], (lits.get(d[t.i]) || 0) + 1);
          else { const lc = bitlen(t.e.L - 2), dc = bitlen(t.e.dist); lens.set(lc, (lens.get(lc) || 0) + 1); dists.set(dc, (dists.get(dc) || 0) + 1); }
        }
        const p = (m, k, tot, a) => -log2(((m.get(k) || 0) + 0.5) / (tot + 0.5 * a));
        price = {
          lit: (i) => -log2(fl) + p(lits, d[i], nl, 64),
          copy: (e) => -log2(1 - fl) + p(lens, bitlen(e.L - 2), nc, 9) + Math.max(0, bitlen(e.L - 2) - 1) + p(dists, bitlen(e.dist), nc, 12) + Math.max(0, bitlen(e.dist) - 1),
          name: "prețuri învățate din trecerea " + pass,
        };
      }
      const fmt = (v) => num(v, 1) + " b";
      steps.push(...walkSteps(W, n, fmt, "prețul învățat al jetonului").map((s) => Object.assign(s, { walkPhase: true })));
      steps.push({ title: "Rezultat", done: true, path: W.path, W, first,
        text: `Prima trecere estima ~${num(first, 1)} biți; după reînvățarea prețurilor, ~${num(W.rest[0], 1)} biți. Codorul aritmetic scrie apoi exact aceste alegeri, cu probabilități adaptive.` });
      return steps;
    },
    render(st, d) {
      const n = d.length, fmt = (v) => num(v, 1) + " b";
      if (!st.path) return [tape(d)];
      if (st.walkPhase) return [pathTape(d, st), tree(decisionTree(st, fmt), { label: "drumul final" })];
      const out = [arcs(n, st.path.filter((t) => t.kind === "copy").map((t) => ({ a: t.i, b: t.to, cls: "best copy", label: t.e.L + "←" + t.e.dist })), 100), pathTape(d, st)];
      if (!st.done) {
        const i0 = st.path.find((t) => t.kind === "copy")?.i ?? 0;
        out.push(tree(decisionTree({ p: i0, best: st.W.best[i0], options: st.W.shown[i0], next: null, prev: null }, fmt), { label: "prima decizie" }));
        out.push(kv([["literali", String(st.nl)], ["copieri", String(st.nc)], ["biți estimați", num(st.W.rest[0], 1)]]));
      } else out.push(bars([{ label: "trecerea 1", value: st.first, cls: "x-bad", note: num(st.first, 1) + " b" }, { label: "după reînvățare", value: st.W.rest[0], cls: "good", note: num(st.W.rest[0], 1) + " b" }], st.first));
      return out;
    },
  };

  /* ------------------------------------------------------------ SCA */
  S.sca = {
    example: "compresie fara pierderi; compresie fara erori",
    build(d) {
      const n = d.length, lit = [], tab = new Map();      /* S: model adaptiv de ordin 1 pe octet (simplificat) */
      for (let i = 0; i < n; i++) {
        const ctx = d[i - 1] ?? -1, m = tab.get(ctx) || new Map(), tot = [...m.values()].reduce((a, b) => a + b, 0);
        lit.push(-log2(((m.get(d[i]) || 0) + 0.25) / (tot + 0.25 * 64)));
        m.set(d[i], (m.get(d[i]) || 0) + 1); tab.set(ctx, m);
      }
      const edges = lzEdges(d), steps = [], flag = 0.6;
      const copyCost = (e) => 1.2 + lenCost(e.L) * 0.8 + distCost(e.dist) * 0.9;
      steps.push({ title: "SCA = Statistic + Copiere + Arbitraj", phase: 0, lit,
        text: "Doi „concurenți” pentru aceiași octeți: un model statistic care prezice fiecare octet și un dicționar de copieri. Nu câștigă unul dintre ei pe tot fișierul: în arborele de decizii, fiecare poziție are o ramură „prezice” și ramuri „copiază”, iar drumul minim decide." });
      const chunk = Math.max(1, Math.ceil(n / 6));
      for (let k = 0; k < n; k += chunk)
        steps.push({ title: "S: costul fiecărui octet sub modelul statistic", phase: 1, lit, upto: Math.min(n - 1, k + chunk - 1),
          text: "Modelul învață din ce a văzut: un octet previzibil costă puțini biți (verde), unul surprinzător costă mulți (roșu). Costul e exact: −log₂ p." });
      steps.push({ title: "C: toți candidații de copiere", phase: 2, lit, edges,
        text: `Pentru fiecare poziție, toate locurile anterioare de unde s-ar putea copia, cu toate lungimile utile (${edges.reduce((a, e) => a + e.length, 0)} candidați aici). Nu se alege încă nimic.` });
      const W = backward(n, (i) => [{ to: i + 1, kind: "pred", ecost: lit[i] + flag, label: "prezice «" + show(d[i]) + "»" }]
        .concat(edges[i].map((e) => ({ to: i + e.L, kind: "copy", ecost: copyCost(e), label: copyLabel(e), e }))));
      steps.push(...walkSteps(W, n, (v) => num(v, 1) + " b", "ramura (predicție S sau copiere C)").map((s) => Object.assign(s, { phase: 3, lit, title: "A: " + s.title })));
      const sOnly = lit.reduce((a, b) => a + b, 0) + flag * n;
      const lzOnly = shortest(n, edges, () => 9, (e) => 1 + lenCost(e.L) + distCost(e.dist))[n];
      steps.push({ title: "Rezultat", phase: 4, lit, path: W.path, W, sOnly, lzOnly, done: true,
        text: `Drumul ales: ~${num(W.rest[0], 1)} biți. Doar modelul statistic: ~${num(sOnly, 1)} biți; doar copieri (LZ77-optim): ${lzOnly} biți. În aplicație modelul S este un context mixing complet, iar drumul se recalculează cu prețuri învățate.` });
      return steps;
    },
    render(st, d) {
      const n = d.length, out = [], maxc = Math.max(8, ...st.lit);
      const heat = (b) => `hsl(${Math.round(150 - 145 * Math.min(1, b / 8))},65%,48%)`;
      if (st.phase >= 1) out.push(el("div", { class: "ex-hist", style: `--cw:${CW}px` }, st.lit.map((b, i) => el("i", { style: `height:${st.phase === 1 && i > st.upto ? 0 : Math.max(3, 60 * b / maxc)}px;background:${heat(b)}`, title: num(b, 2) + " biți" }))));
      if (st.phase === 2) out.push(arcs(n, st.edges.flatMap((l, i) => l.slice(-2).map((e) => ({ a: i, b: i + e.L, cls: "copy" }))), 90));
      if (st.phase === 4) out.push(arcs(n, st.path.filter((t) => t.kind === "copy").map((t) => ({ a: t.i, b: t.to, cls: "best copy", label: t.e.L + "←" + t.e.dist })), 90));
      if (st.phase >= 3) out.push(pathTape(d, st, { sub: (i) => num(st.lit[i], 1) }));
      else out.push(tape(d, { cls: (i) => (st.phase === 1 && i <= st.upto ? "x-done" : ""), sub: (i) => (st.phase >= 1 && (st.phase !== 1 || i <= st.upto) ? num(st.lit[i], 1) : "") }));
      out.push(el("div", { class: "ex-legend" }, el("span", {}, el("i", { class: "pred" }), "octet prezis de S"), el("span", {}, el("i", { class: "copy" }), "copiere (C)"), el("span", {}, el("i", { class: "heat" }), "cost: verde = ieftin, roșu = scump")));
      if (st.phase === 3) out.push(tree(decisionTree(st, (v) => num(v, 1) + " b"), { label: "arbitrajul" }));
      if (st.done) out.push(bars([{ label: "doar S", value: st.sOnly, cls: "x-bad", note: num(st.sOnly, 1) + " b" }, { label: "doar C (LZ77)", value: st.lzOnly, cls: "x-bad", note: st.lzOnly + " b" }, { label: "SCA (arbitraj)", value: st.W.rest[0], cls: "good", note: num(st.W.rest[0], 1) + " b" }], Math.max(st.sOnly, st.lzOnly)));
      return out;
    },
  };

  /* ============================================================ intrarea: text sau hex */
  const toInput = (b) => (isText(b) ? new TextDecoder().decode(new Uint8Array(b)).replace(/\n/g, "↵") : "hex: " + b.map((x) => x.toString(16).padStart(2, "0")).join(" "));
  function fromInput(v) {
    if (/^\s*hex:/i.test(v)) {
      const h = v.replace(/^\s*hex:/i, "").replace(/[^0-9a-f]/gi, ""), out = [];
      for (let i = 0; i + 1 < h.length; i += 2) out.push(parseInt(h.slice(i, i + 2), 16));
      return out.slice(0, 40);
    }
    return Array.from(new TextEncoder().encode(v.replace(/↵/g, "\n"))).slice(0, 40);
  }

  /* ============================================================ playerul */
  const SPEEDS = [["2600", "lent"], ["1400", "normal"], ["600", "rapid"]];
  let active = null;
  function open(key, host, meta, init) {
    if (active) active.stop();
    const sc = S[key];
    if (!sc || !host) return null;
    const T = window.BITSHRINK_TIPURI;
    const input = el("input", { class: "ex-input", value: init && init.bytes ? toInput(init.bytes) : sc.example, maxlength: 140, spellcheck: "false", "aria-label": "Datele de intrare" });
    const stage = el("div", { class: "ex-stage", "aria-live": "polite" });
    const title = el("h3", { class: "ex-title" }), text = el("p", { class: "ex-text" }), pos = el("span", { class: "ex-pos" });
    const play = el("button", { class: "ex-btn ex-pri", type: "button" }, "▶ Pornește");
    const speed = el("select", { "aria-label": "Viteza" }, SPEEDS.map(([v, l]) => el("option", { value: v, selected: l === "normal" }, l)));
    const scrub = el("input", { type: "range", min: 0, value: 0, step: 1, "aria-label": "Pasul" });
    let steps = [], k = 0, timer = 0, data = [];
    const tchips = T ? T.types.map((t) => el("button", { class: "ex-tchip", type: "button", title: t.what, "data-k": t.key,
      onclick: () => { input.value = toInput(t.sample); mark(t.key); pause(); build(); } }, t.title)) : [];
    function mark(k2) { for (const c of tchips) c.classList.toggle("on", c.dataset.k === k2); }
    const btn = (t, ttl, fn) => el("button", { class: "ex-btn", type: "button", title: ttl, "aria-label": ttl, onclick: () => { pause(); fn(); } }, t);
    function build() {
      data = fromInput(input.value);
      if (!data.length) data = fromInput(sc.example);
      CW = data.length > 28 ? 24 : 30;
      steps = sc.build(data);
      scrub.max = steps.length - 1;
      k = 0;
      draw();
    }
    function draw() {
      const st = steps[k];
      title.textContent = st.title;
      text.textContent = st.text;
      stage.replaceChildren(...sc.render(st, data));
      stage.classList.remove("enter"); void stage.offsetWidth; stage.classList.add("enter");
      pos.textContent = "pasul " + (k + 1) + " din " + steps.length;
      scrub.value = k;
    }
    function go(i) { k = Math.max(0, Math.min(steps.length - 1, i)); draw(); if (k === steps.length - 1) pause(); }
    function pause() { clearTimeout(timer); timer = 0; play.textContent = k >= steps.length - 1 ? "↺ Reia" : "▶ Continuă"; }
    function tick() { if (k >= steps.length - 1) return pause(); go(k + 1); timer = setTimeout(tick, +speed.value); }
    play.addEventListener("click", () => { if (timer) return pause(); if (k >= steps.length - 1) go(0); play.textContent = "❚❚ Pauză"; timer = setTimeout(tick, 350); });
    scrub.addEventListener("input", () => { pause(); go(+scrub.value); });
    input.addEventListener("keydown", (e) => { if (e.key === "Enter") { mark(""); pause(); build(); } });
    const panel = el("section", { class: "ex" },
      el("div", { class: "ex-head" },
        el("div", {}, el("h2", {}, (meta && meta.name) || key, meta && meta.family ? el("span", { class: "ex-pill" }, meta.family) : null),
          el("p", { class: "ex-sub2" }, (meta && meta.description) || "")),
        el("button", { class: "ex-btn", type: "button", "aria-label": "Închide", onclick: () => { stop(); panel.remove(); } }, "✕")),
      tchips.length ? el("div", { class: "ex-trow" }, el("span", {}, "Exemple din fișiere obișnuite:"), tchips) : null,
      el("div", { class: "ex-inrow" }, el("label", {}, "Datele pe care lucrează algoritmul: text (↵ = rând nou) sau „hex: ff 00 …”, cel mult 40 de octeți", input),
        el("button", { class: "ex-btn", type: "button", onclick: () => { mark(""); pause(); build(); } }, "Aplică"),
        el("button", { class: "ex-btn", type: "button", onclick: () => { input.value = sc.example; mark(""); pause(); build(); } }, "Exemplul")),
      el("div", { class: "ex-ctl" }, btn("⏮", "La început", () => go(0)), btn("◀", "Pasul anterior (←)", () => go(k - 1)), play,
        btn("▶|", "Pasul următor (→)", () => go(k + 1)), speed, scrub, pos),
      el("div", { class: "ex-narr" }, title, text),
      el("div", { class: "ex-scroll" }, stage));
    function onKey(e) {
      if (!panel.isConnected || panel.closest("[hidden]") || /INPUT|SELECT|TEXTAREA/.test(e.target.tagName || "")) return;
      if (e.key === "ArrowRight") { e.preventDefault(); pause(); go(k + 1); }
      else if (e.key === "ArrowLeft") { e.preventDefault(); pause(); go(k - 1); }
      else if (e.key === " ") { e.preventDefault(); play.click(); }
    }
    document.addEventListener("keydown", onKey);
    function stop() { pause(); document.removeEventListener("keydown", onKey); if (active && active.panel === panel) active = null; }
    host.replaceChildren(panel);
    if (init && init.type) mark(init.type);
    build();
    panel.scrollIntoView({ behavior: matchMedia("(prefers-reduced-motion: reduce)").matches ? "auto" : "smooth", block: "start" });
    active = { stop, panel };
    return active;
  }

  /* ============================================================ „Pentru ce fișiere”: analiza masurata */
  function types(host, xhost, metaOf) {
    const T = window.BITSHRINK_TIPURI;
    if (!T || !host) return;
    const nm = (k) => T.algos[k] || k;
    host.replaceChildren(el("section", { class: "ex-typesec" },
      el("h2", {}, "Pentru ce fișiere"),
      el("p", { class: "ex-sub2" }, `Tipurile de fișiere comprimate cel mai des, măsurate pe eșantioane de până la 256 KiB (${T.generated}); fiecare rezultat e verificat SHA-256. ` +
        "Bara arată mărimea arhivei față de original: mai scurtă e mai bine. „▶ Animație” deschide algoritmul câștigător pe un fragment de 40 de octeți din acel tip."),
      el("div", { class: "ex-types" }, T.types.map((t) => {
        const rs = Object.entries(t.results).filter(([a]) => a !== "store").sort((a, b) => a[1].pct - b[1].pct);
        const b = t.results[t.best];
        return el("article", { class: "ex-type" },
          el("h3", {}, t.title), el("p", {}, t.what),
          el("div", { class: "ex-best" }, el("b", {}, nm(t.best)), " · " + num(b.pct, 1) + "% din original" + (b.pct < 95 ? ` (de ${num(100 / b.pct, 1)} ori mai mic)` : " (nu se mai poate micșora)")),
          el("div", { class: "ex-mini" }, rs.slice(0, 5).map(([a, v]) => el("div", { class: a === t.best ? "x-top" : "" },
            el("span", {}, nm(a)), el("i", {}, el("b", { style: `width:${Math.min(100, v.pct)}%` })), el("em", {}, num(v.pct, 1) + "%")))),
          el("button", { class: "ex-btn ex-pri", type: "button", onclick: () => open(t.best, xhost, metaOf ? metaOf(t.best) : { name: nm(t.best) }, { bytes: t.sample, type: t.key }) }, "▶ Animație pe acest tip"));
      }))));
  }

  window.BitExplain = { open, types, has: (k) => !!S[k], stop: () => active && active.stop() };
})();
