"use strict";
/* Vizualizarile laboratorului de comparare: cursa animata, duelul, graficul
 * viteza-compresie, redarea deciziilor si tabelul. Fisier de sine statator:
 * il folosesc si aplicatia (lab.js), si site-ul de prezentare (website/).
 *   BitShrinkLab.render(rezultat, element, {only: ["race", ...]})  */
(() => {
  function el(tag, props, ...kids) {
    const n = document.createElement(tag);
    for (const [k, v] of Object.entries(props || {})) {
      if (k === "class") n.className = v;
      else if (k === "style") n.style.cssText = v;
      else if (v !== undefined && v !== null && v !== false) n.setAttribute(k, v === true ? "" : v);
    }
    for (const c of kids.flat()) if (c !== null && c !== undefined && c !== false) n.append(c);
    return n;
  }
  function size(n) {
    const u = ["B", "KB", "MB", "GB"];
    let i = 0;
    while (n >= 1024 && i < 3) { n /= 1024; i++; }
    return (i ? n.toFixed(n < 10 ? 2 : 1) : Math.round(n)) + " " + u[i];
  }
  const FAM = { Dictionar: "f-dict", Statistic: "f-stat", Repetitii: "f-rle", Hibrid: "f-hib", Referinta: "f-ref" };
  const SVGNS = "http://www.w3.org/2000/svg";
  const still = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  const num = (v, d) => v.toFixed(d === undefined ? 1 : d).replace(".", ",");
  const pct = (v, d) => num(v, d) + "%";
  const mbs = (v) => (v >= 100 ? Math.round(v) : v >= 1 ? num(v, 1) : num(v, 2)) + " MB/s";
  const tsec = (s) => (s < 0.001 ? "sub 1 ms" : s < 1 ? Math.round(s * 1000) + " ms" : num(s, 2) + " s");
  function svg(tag, attrs, ...kids) {
    const n = document.createElementNS(SVGNS, tag);
    for (const [k, v] of Object.entries(attrs || {})) if (v !== null && v !== undefined) n.setAttribute(k, v);
    for (const c of kids.flat()) if (c !== null && c !== undefined) n.append(c);
    return n;
  }
  const fam = (r) => FAM[r.family] || "f-ref";
  let data = null, only = null, noDownload = false, timers = [];
  function stopAll() { timers.forEach((id) => cancelAnimationFrame(id)); timers = []; }

  /* ---------------------------------------------------------------- afisare */
  function render(d, out, opts) {
    stopAll();
    data = d; only = (opts && opts.only) || null; noDownload = !!(opts && opts.noDownload);
    const rows = data.rows.filter((r) => !r.error);
    const bad = data.rows.filter((r) => r.error).map((r) => el("div", { class: "note" }, r.label + ": " + r.error));
    const parts = { podium, race, duel, scatter, replay, table };
    out.replaceChildren(...bad, ...(only || Object.keys(parts)).map((k) => parts[k](rows)));
  }

  function countUp(node, to, fmt) {
    if (still) { node.textContent = fmt(to); return; }
    const t0 = performance.now();
    const step = (t) => {
      const k = Math.min(1, (t - t0) / 800), e = 1 - Math.pow(1 - k, 3);
      node.textContent = fmt(to * e);
      if (k < 1) timers.push(requestAnimationFrame(step));
    };
    timers.push(requestAnimationFrame(step));
  }

  function podium(rows) {
    const real = rows.filter((r) => r.family !== "Referinta");
    const pool = real.length ? real : rows;
    const best = pool.reduce((a, b) => (b.bytes < a.bytes ? b : a));
    const useful = pool.filter((r) => r.percent < 95);          // viteza conteaza doar daca si comprima
    const sp = useful.length ? useful : pool;
    const fc = sp.reduce((a, b) => (b.comp_mbs > a.comp_mbs ? b : a));
    const fd = sp.reduce((a, b) => (b.dec_mbs > a.dec_mbs ? b : a));
    const okN = rows.filter((r) => r.verified).length;
    const card = (title, value, fmt, r, extra) => {
      const b = el("b", {}, "0");
      countUp(b, value, fmt);
      return el("div", { class: "card " + (r ? fam(r) : "") }, el("span", {}, title), b, r ? el("em", {}, r.label) : null, extra ? el("span", {}, " " + extra) : null);
    };
    const head = el("div", { class: "meta" }, data.name + " · eșantion de " + size(data.sample_bytes) +
      (data.partial ? " din " + size(data.total_bytes) : "") + " · entropie de ordin 0: " + num(data.entropy0, 2) + " biți/octet");
    return el("div", {}, head, el("div", { class: "podium" },
      card("Cea mai mică arhivă", best.percent, (v) => pct(v, 2), best, "· " + size(best.bytes)),
      card("Cea mai rapidă comprimare utilă", fc.comp_mbs, mbs, fc, "· " + pct(fc.percent)),
      card("Cea mai rapidă decomprimare utilă", fd.dec_mbs, mbs, fd, "· " + pct(fd.percent)),
      card("Verificate bit cu bit", okN, (v) => Math.round(v) + " din " + rows.length, null, "restaurare identică")));
  }

  /* ---------------------------------------------------------------- cursa */
  function race(rows) {
    const N = data.points, sample = data.sample_bytes;
    const st = { mode: "size", t: 0, playing: false, speed: 1, last: 0 };
    const lanes = rows.map((r) => {
      const fill = el("i", {}), val = el("span", { class: "lv" });
      const node = el("div", { class: "lane " + fam(r) }, el("span", { class: "ln", title: r.label }, r.label), el("div", { class: "lb" }, fill), val);
      return { r, node, fill, val };
    });
    const track = el("div", { class: "race", style: "height:" + lanes.length * 34 + "px" }, lanes.map((l) => l.node));
    const scale = Math.max(...rows.filter((r) => r.family !== "Referinta" && r.percent <= 100).map((r) => r.bytes), 1);
    const maxT = Math.max(...rows.map((r) => r.comp_s), 1e-6);
    const at = (c, t) => {
      if (!c) return null;
      const x = t * N, i = Math.min(N, Math.floor(x)), f = x - i;
      const v0 = i === 0 ? 0 : c[i - 1], v1 = c[Math.min(i, N - 1)];
      return v0 + (v1 - v0) * f;
    };
    const scrub = el("input", { type: "range", min: 0, max: 1000, value: 0, "aria-label": "Poziția în fișier" });
    const playBtn = el("button", { class: "sm", type: "button" }, "▶ Redă");
    const note = el("div", { class: "axisnote" });
    function draw() {
      const t = st.t;
      const vals = lanes.map((l) => {
        if (st.mode === "size") {
          const v = l.r.curve ? at(l.r.curve, t) : l.r.bytes * t;
          return { l, v, w: Math.min(100, (v / scale) * 100), key: v,
            text: size(v) + (t > 0 ? " · " + pct((v / (t * sample)) * 100) : "") };
        }
        const p = Math.min(1, (t * maxT) / Math.max(l.r.comp_s, 1e-9));
        return { l, v: p, w: p * 100, key: -p * 1e6 + l.r.comp_s, text: p >= 1 ? "gata în " + tsec(l.r.comp_s) : Math.round(p * 100) + "%" };
      });
      [...vals].sort((a, b) => a.key - b.key).forEach((x, rank) => {
        x.l.node.style.transform = "translateY(" + rank * 34 + "px)";
        x.l.node.classList.toggle("win", rank === 0 && t >= 1);
      });
      vals.forEach((x) => { x.l.fill.style.width = x.w + "%"; x.l.val.textContent = x.text; });
      scrub.value = Math.round(t * 1000);
      note.textContent = st.mode === "size"
        ? "Parcurs: " + pct(t * 100, 0) + " din eșantion (" + size(t * sample) + "). Bara arată câți octeți a scris fiecare algoritm până aici; mai scurt = mai bine."
        : "Timp scurs: " + tsec(t * maxT) + ". Bara arată cât din eșantion a comprimat fiecare algoritm; cine umple primul bara a terminat primul.";
    }
    function frame(now) {
      if (!st.playing) return;
      st.t = Math.max(0, Math.min(1, st.t + (Math.max(0, now - st.last) / 7000) * st.speed));
      st.last = now;
      draw();
      if (st.t >= 1) { st.playing = false; playBtn.textContent = "↺ Reia"; return; }
      timers.push(requestAnimationFrame(frame));
    }
    function play() {
      if (st.t >= 1) st.t = 0;
      st.playing = true; st.last = performance.now(); playBtn.textContent = "❚❚ Pauză";
      timers.push(requestAnimationFrame(frame));
    }
    playBtn.addEventListener("click", () => { if (st.playing) { st.playing = false; playBtn.textContent = "▶ Redă"; } else play(); });
    scrub.addEventListener("input", () => { st.playing = false; playBtn.textContent = "▶ Redă"; st.t = scrub.value / 1000; draw(); });
    const modeBtns = [["size", "Cursa mărimii"], ["time", "Cursa timpului"]].map(([m, label]) => {
      const b = el("button", { type: "button", class: m === "size" ? "on" : "" }, label);
      b.addEventListener("click", () => { st.mode = m; modeBtns.forEach((x) => x.classList.toggle("on", x === b)); st.t = 0; draw(); if (!still) play(); else { st.t = 1; draw(); } });
      return b;
    });
    const speed = el("select", { "aria-label": "Viteza animației" }, el("option", { value: 0.5 }, "0,5×"), el("option", { value: 1, selected: true }, "1×"), el("option", { value: 3 }, "3×"));
    speed.addEventListener("change", () => { st.speed = +speed.value; });
    if (still) { st.t = 1; draw(); playBtn.textContent = "↺ Reia"; } else { draw(); setTimeout(play, 500); }
    return el("section", { class: "sec" }, el("h2", {}, "Cursa"),
      el("p", { class: "sub" }, "Algoritmii parcurg același eșantion. Trageți de cursor ca să vedeți clasamentul în orice punct al fișierului."),
      el("div", { class: "ctl" }, el("div", { class: "segbtn" }, modeBtns), playBtn, speed, scrub), track, note);
  }

  /* ---------------------------------------------------------------- duel */
  function duel(rows) {
    const withCurve = rows.filter((r) => r.curve);
    if (withCurve.length < 2) return el("div", {});
    const N = data.points, zone = data.sample_bytes / N;
    const zones = (r) => r.curve.map((v, k) => ((v - (k ? r.curve[k - 1] : 0)) * 8) / zone);
    const opt = (sel) => withCurve.map((r, i) => el("option", { value: i, selected: i === sel }, r.label));
    const ia = Math.max(0, withCurve.findIndex((r) => r.key === "sca"));
    let ib = withCurve.findIndex((r) => r.key === "cm-mix");
    if (ib < 0 || ib === ia) ib = ia === 0 ? 1 : 0;
    const sa = el("select", { "aria-label": "Primul algoritm" }, opt(ia)), sb = el("select", { "aria-label": "Al doilea algoritm" }, opt(ib));
    const host = el("div", {}), tip = el("div", { class: "tip" }), verdict = el("p", { class: "verdict" });
    function draw() {
      const A = withCurve[+sa.value], B = withCurve[+sb.value], za = zones(A), zb = zones(B);
      const W = 800, H = 250, L = 40, R = 10, T = 10, Bm = 26, pw = W - L - R, ph = H - T - Bm;
      const ymax = Math.min(9, Math.max(0.5, Math.max(...za, ...zb) * 1.08));
      const x = (k) => L + ((k + 0.5) / N) * pw, y = (v) => T + ph - (Math.min(v, ymax) / ymax) * ph;
      const g = svg("svg", { viewBox: "0 0 " + W + " " + H, class: "svgbox", role: "img", "aria-label": "Biți pe octet în fiecare zonă a fișierului, " + A.label + " față de " + B.label });
      for (let i = 0; i <= 4; i++) {
        const v = (ymax * i) / 4;
        g.append(svg("line", { x1: L, x2: W - R, y1: y(v), y2: y(v), class: "grid" }), svg("text", { x: L - 6, y: y(v) + 4, "text-anchor": "end" }, num(v, 1)));
      }
      [0, 25, 50, 75, 100].forEach((p) => g.append(svg("text", { x: L + (p / 100) * pw, y: H - 6, "text-anchor": "middle" }, p + "%")));
      let wa = 0, wb = 0;
      for (let k = 0; k < N; k++) {
        if (za[k] === zb[k]) continue;
        const aWins = za[k] < zb[k];
        if (aWins) wa++; else wb++;
        const y0 = y(Math.max(za[k], zb[k])), y1 = y(Math.min(za[k], zb[k]));
        g.append(svg("rect", { x: L + (k / N) * pw, width: pw / N + 0.4, y: y0, height: Math.max(0.5, y1 - y0), class: "zone " + fam(aWins ? A : B) + (aWins ? "" : " b") }));
      }
      const line = (z, r, dash) => svg("polyline", { points: z.map((v, k) => x(k) + "," + y(v)).join(" "), class: "ln " + fam(r), "stroke-dasharray": dash || null });
      g.append(line(zb, B, "5 3"), line(za, A));
      const guide = svg("line", { y1: T, y2: T + ph, class: "guide", visibility: "hidden" });
      g.append(guide);
      g.addEventListener("mousemove", (e) => {
        const box = g.getBoundingClientRect(), px = ((e.clientX - box.left) / box.width) * W;
        const k = Math.max(0, Math.min(N - 1, Math.floor(((px - L) / pw) * N)));
        guide.setAttribute("x1", x(k)); guide.setAttribute("x2", x(k)); guide.setAttribute("visibility", "visible");
        tip.textContent = "Zona " + (k + 1) + " din " + N + " (" + pct((k / N) * 100, 0) + "–" + pct(((k + 1) / N) * 100, 0) + "): " +
          A.label + " " + num(za[k], 2) + " biți/octet · " + B.label + " " + num(zb[k], 2) + " biți/octet";
      });
      g.addEventListener("mouseleave", () => { guide.setAttribute("visibility", "hidden"); tip.textContent = ""; });
      host.replaceChildren(el("div", { class: "legend" },
        el("span", { class: fam(A) }, el("i", {}), A.label + " (linie continuă)"), el("span", { class: fam(B) }, el("i", {}), B.label + " (linie întreruptă)"),
        el("span", {}, "zonele colorate: diferența, în culoarea celui care câștigă")), g);
      const small = A.bytes <= B.bytes ? A : B, big = small === A ? B : A;
      const fast = A.comp_mbs >= B.comp_mbs ? A : B, slow = fast === A ? B : A;
      verdict.replaceChildren(
        el("b", { class: fam(small) }, small.label), " scoate o arhivă cu " + pct((1 - small.bytes / big.bytes) * 100) + " mai mică (" + size(small.bytes) + " față de " + size(big.bytes) + ") și câștigă " +
        (small === A ? wa : wb) + " din " + N + " zone. ",
        el("b", { class: fam(fast) }, fast.label), " comprimă de " + num(fast.comp_mbs / Math.max(slow.comp_mbs, 1e-9), 1) + " ori mai repede.");
    }
    sa.addEventListener("change", draw); sb.addEventListener("change", draw);
    draw();
    return el("section", { class: "sec" }, el("h2", {}, "Duel"),
      el("p", { class: "sub" }, "Doi algoritmi față în față: câți biți cheltuie fiecare pe octet, zonă cu zonă. Treceți cu mouse-ul peste grafic pentru valori."),
      el("div", { class: "ctl" }, sa, el("span", { class: "meta" }, "față de"), sb), host, tip, verdict);
  }

  /* ---------------------------------------------------------------- viteza - compresie */
  function scatter(rows) {
    const host = el("div", {});
    let axis = "comp_mbs";
    function draw() {
      const W = 800, H = 300, L = 46, R = 120, T = 12, Bm = 34, pw = W - L - R, ph = H - T - Bm;
      const pts = rows.filter((r) => r[axis] > 0 && r.family !== "Referinta");
      const lx = pts.map((r) => Math.log10(r[axis])), x0 = Math.floor(Math.min(...lx)), x1 = Math.ceil(Math.max(...lx) + 0.01);
      const ymax = Math.min(110, Math.max(...pts.map((r) => r.percent)) * 1.08);
      const x = (v) => L + ((Math.log10(v) - x0) / (x1 - x0)) * pw, y = (v) => T + ph - (Math.min(v, ymax) / ymax) * ph;
      const g = svg("svg", { viewBox: "0 0 " + W + " " + H, class: "svgbox", role: "img", "aria-label": "Viteză față de mărimea arhivei" });
      for (let i = 0; i <= 4; i++) { const v = (ymax * i) / 4; g.append(svg("line", { x1: L, x2: L + pw, y1: y(v), y2: y(v), class: "grid" }), svg("text", { x: L - 6, y: y(v) + 4, "text-anchor": "end" }, num(v, 0) + "%")); }
      for (let e = x0; e <= x1; e++) g.append(svg("text", { x: x(Math.pow(10, e)), y: H - 14, "text-anchor": "middle" }, (e >= 0 ? Math.pow(10, e) : num(Math.pow(10, e), -e)) + " MB/s"));
      const sorted = [...pts].sort((a, b) => b[axis] - a[axis]);
      const front = []; let bestP = Infinity;
      sorted.forEach((r) => { if (r.percent < bestP) { front.push(r); bestP = r.percent; } });
      g.append(svg("polyline", { class: "front", points: front.map((r) => x(r[axis]) + "," + y(r.percent)).join(" ") }));
      const placed = [];
      [...pts].sort((a, b) => a[axis] - b[axis]).forEach((r) => {
        const onFront = front.includes(r), cx = x(r[axis]), cy = y(r.percent);
        let ly = cy + 4;                                   // etichetele apropiate urca una peste alta
        while (placed.some((q) => Math.abs(q[0] - cx) < 110 && Math.abs(q[1] - ly) < 14)) ly -= 14;
        placed.push([cx, ly]);
        g.append(svg("circle", { cx, cy, r: onFront ? 7 : 5, class: "dot " + fam(r) },
          svg("title", {}, r.label + ": " + pct(r.percent, 2) + " din original, " + mbs(r[axis]))),
          svg("text", { x: cx + 10, y: ly, class: "lab" }, r.label));
      });
      host.replaceChildren(g);
    }
    const btns = [["comp_mbs", "Viteza de comprimare"], ["dec_mbs", "Viteza de decomprimare"]].map(([k, label]) => {
      const b = el("button", { type: "button", class: k === axis ? "on" : "" }, label);
      b.addEventListener("click", () => { axis = k; btns.forEach((z) => z.classList.toggle("on", z === b)); draw(); });
      return b;
    });
    draw();
    return el("section", { class: "sec" }, el("h2", {}, "Viteză față de compresie"),
      el("p", { class: "sub" }, "Jos-dreapta e cel mai bine: arhivă mică și viteză mare. Linia întreruptă unește variantele pe care nicio alta nu le întrece la ambele (frontiera Pareto)."),
      el("div", { class: "ctl" }, el("div", { class: "segbtn" }, btns)), host);
  }

  /* ---------------------------------------------------------------- redarea deciziilor */
  function replay(rows) {
    const list = rows.filter((r) => r.segs && r.segs.length);
    if (!list.length) return el("div", {});
    const bytes = Uint8Array.from(atob(data.preview), (c) => c.charCodeAt(0));
    const sel = el("select", { "aria-label": "Algoritmul redat" }, list.map((r, i) => el("option", { value: i, selected: r.key === "sca" && r.label === "SCA" }, r.label)));
    const view = el("div", { class: "replay", "aria-label": "Datele, colorate după deciziile algoritmului" });
    const cB = el("b", {}, "0"), cT = el("b", {}, "0"), cR = el("b", {}, "0"), cN = el("b", {}, "0");
    const playBtn = el("button", { class: "sm", type: "button" }, "▶ Redă"), allBtn = el("button", { class: "sm", type: "button" }, "Arată tot");
    const speed = el("select", { "aria-label": "Viteza redării" }, el("option", { value: 60 }, "lent"), el("option", { value: 200, selected: true }, "normal"), el("option", { value: 900 }, "rapid"));
    const legend = el("div", { class: "legend" });
    const st = { i: 0, pos: 0, bits: 0, playing: false, last: 0, acc: 0 };
    const caret = el("span", { class: "caret" });
    const txt = (a, b) => { let s = ""; for (let k = a; k < b; k++) { const c = bytes[k]; s += c === 10 ? "↵\n" : c >= 32 && c < 127 ? String.fromCharCode(c) : "·"; } return s; };
    function reset() {
      st.i = 0; st.pos = 0; st.bits = 0; st.acc = 0; st.playing = false;
      view.replaceChildren(caret); playBtn.textContent = "▶ Redă"; counters();
      const r = list[+sel.value], kinds = new Set(r.segs.map((s) => s[2]));
      legend.replaceChildren(...[...kinds].map((k) => k === 4
        ? el("span", {}, el("i", { style: "background:rgba(214,69,48,.75)" }), "octet prezis de model (mai roșu = mai mulți biți)")
        : el("span", {}, el("i", { class: "k" + k + " alt" }), data.kinds[k])));
    }
    function counters() {
      cB.textContent = st.pos; cT.textContent = st.i; cN.textContent = Math.round(st.bits);
      cR.textContent = st.pos ? num(st.bits / st.pos, 2) : "0";
    }
    function addNext() {
      const r = list[+sel.value], s = r.segs[st.i];
      if (!s) return false;
      const end = Math.min(s[0] + s[1], bytes.length);
      const span = el("span", { title: data.kinds[s[2]] + ": " + s[1] + (s[1] === 1 ? " octet, " : " octeți, ") + num(s[3], 1) + " biți" }, txt(s[0], end));
      if (s[2] === 4) span.style.backgroundColor = "rgba(214,69,48," + (0.06 + 0.8 * Math.min(1, s[3] / 8)).toFixed(2) + ")";
      else span.className = "k" + s[2] + (st.i % 2 ? " alt" : "");
      view.insertBefore(span, caret);
      st.i++; st.pos = end; st.bits += s[3];
      return st.i < r.segs.length && end < bytes.length;
    }
    function frame(now) {
      if (!st.playing) return;
      st.acc += ((now - st.last) / 1000) * +speed.value; st.last = now;
      let more = true;
      while (more && st.pos < st.acc) more = addNext();
      counters(); view.scrollTop = view.scrollHeight;
      if (!more) { st.playing = false; playBtn.textContent = "↺ Reia"; return; }
      timers.push(requestAnimationFrame(frame));
    }
    function showAll() { st.playing = false; while (addNext()) { /* tot */ } counters(); playBtn.textContent = "↺ Reia"; }
    playBtn.addEventListener("click", () => {
      if (st.playing) { st.playing = false; playBtn.textContent = "▶ Redă"; return; }
      if (st.i >= list[+sel.value].segs.length || playBtn.textContent.startsWith("↺")) reset();
      st.playing = true; st.last = performance.now(); st.acc = st.pos; playBtn.textContent = "❚❚ Pauză";
      timers.push(requestAnimationFrame(frame));
    });
    allBtn.addEventListener("click", () => { reset(); showAll(); });
    sel.addEventListener("change", () => { reset(); showAll(); });
    reset();
    showAll();                                   // pagina e completa si fara animatie; „Reia” o reda pas cu pas
    return el("section", { class: "sec" }, el("h2", {}, "Redarea deciziilor"),
      el("p", { class: "sub" }, "Primii " + bytes.length + " octeți, în ordinea în care îi codează algoritmul. Fiecare bucată colorată e o decizie; treceți cu mouse-ul peste ea ca să vedeți cât a costat."),
      el("div", { class: "ctl" }, sel, playBtn, allBtn, speed), legend, view,
      el("div", { class: "counters" }, el("span", {}, "octeți parcurși: ", cB), el("span", {}, "decizii: ", cT), el("span", {}, "biți cheltuiți: ", cN), el("span", {}, "biți pe octet: ", cR)));
  }

  /* ---------------------------------------------------------------- tabel */
  function table(rows) {
    const cols = [["label", "Algoritm", false], ["bytes", "Octeți", true], ["percent", "% din original", true], ["bits_per_byte", "Biți/octet", true],
      ["comp_mbs", "Comprimare", true], ["dec_mbs", "Decomprimare", true], ["comp_s", "Timp", true]];
    let key = "bytes", dir = 1;
    const body = el("tbody", {}), head = el("tr", {});
    const max = Math.max(100, ...rows.map((r) => r.percent));
    function draw() {
      head.replaceChildren(...cols.map(([k, label, numeric]) => {
        const th = el("th", { class: "sort" + (numeric ? " num" : "") + (k === key ? " on" : "") }, label + (k === key ? (dir > 0 ? " ↑" : " ↓") : ""));
        th.addEventListener("click", () => { dir = k === key ? -dir : 1; key = k; draw(); });
        return th;
      }), el("th", { class: "meter" }), el("th", {}, "Verificat"));
      const sorted = [...rows].sort((a, b) => (typeof a[key] === "string" ? a[key].localeCompare(b[key]) : a[key] - b[key]) * dir);
      body.replaceChildren(...sorted.map((r) => el("tr", { class: fam(r) },
        el("td", {}, el("span", { class: "fam" }), r.label), el("td", { class: "num" }, r.bytes.toLocaleString("ro-RO")),
        el("td", { class: "num" }, pct(r.percent, 2)), el("td", { class: "num" }, num(r.bits_per_byte, 3)),
        el("td", { class: "num" }, mbs(r.comp_mbs)), el("td", { class: "num" }, mbs(r.dec_mbs)), el("td", { class: "num" }, tsec(r.comp_s)),
        el("td", { class: "meter" }, el("i", { style: "width:" + Math.max(2, Math.min(100, (r.percent / max) * 100)) + "%" })),
        el("td", {}, r.verified ? "da" : "NU"))));
    }
    draw();
    const csv = "algoritm;octeti;procent;biti_pe_octet;comprimare_MB_s;decomprimare_MB_s;timp_s;verificat\n" +
      rows.map((r) => [r.label, r.bytes, r.percent, r.bits_per_byte, r.comp_mbs, r.dec_mbs, r.comp_s, r.verified ? "da" : "nu"].join(";")).join("\n");
    const dl = noDownload ? null : el("a", { class: "btn ghost", download: "comparatie_bitshrink.csv", href: URL.createObjectURL(new Blob([csv], { type: "text/csv" })) }, "Descarcă CSV");
    return el("section", { class: "sec" }, el("h2", {}, "Toate cifrele"),
      el("p", { class: "sub" }, "Dimensiunea inițială: " + size(data.sample_bytes) + ". Apăsați pe un antet ca să sortați."),
      el("div", { class: "tbl lab-table" }, el("table", {}, el("thead", {}, head), body)), dl);
  }

  window.BitShrinkLab = { render, stop: stopAll, families: FAM };
})();
