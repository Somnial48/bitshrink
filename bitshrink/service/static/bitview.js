"use strict";
/* Animatia „bit cu bit”: reda urma codorului aritmetic real (bitshrink/bittrace.py).
 * De sine statator: primeste rezultatul /api/bittrace sau /api/local/trace si il deseneaza.
 * Starea dupa k biti codati este citita direct din urma, deci derularea e instantanee. */
(() => {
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
  const b64 = (s) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0));
  const num = (v, d) => v.toLocaleString("ro-RO", { minimumFractionDigits: d, maximumFractionDigits: d });
  const int = (v) => Math.round(v).toLocaleString("ro-RO");
  const hex = (v, w) => v.toString(16).toUpperCase().padStart(w, "0");
  const glyph = (c) => (c === 10 ? "↵" : c === 13 ? "␍" : c === 9 ? "⇥" : c === 32 ? "␣" : c > 32 && c < 127 ? String.fromCharCode(c) : "·");
  const heat = (bits, a) => "hsla(" + Math.round(155 - 150 * Math.min(1, bits / 8)) + ",68%,48%," + a + ")";
  const KIND_TXT = ["literal", "copiere", "repetiție", "frază", "octet prezis"];
  const SPEEDS = [["1", "1 bit/s"], ["4", "4 biți/s"], ["16", "16 biți/s"], ["80", "80 biți/s"], ["600", "600 biți/s"], ["0", "instant"]];
  let active = null;

  function render(t, host) {
    if (active) active.stop();
    const input = b64(t.input), output = b64(t.output);
    const B = t.bits, n = t.n, total = 8 * n, one = 2 ** t.prec_bits;
    const cost = new Float64Array(total), cum = new Float64Array(total + 1);
    for (let j = 0; j < total; j++) {
      const p0 = B.p0[j] / one;
      cost[j] = -Math.log2(B.bit[j] ? 1 - p0 : p0);
      cum[j + 1] = cum[j] + cost[j];
    }
    const st = { k: 0, playing: false, last: 0, acc: 0, tween: 1, raf: 0, shown: -1 };
    const reduce = window.matchMedia && matchMedia("(prefers-reduced-motion: reduce)").matches;

    /* ------------------------------------------------ harta octetilor */
    const cells = [];
    const map = el("div", { class: "bv-map", role: "list", "aria-label": "Octeții de intrare" });
    for (let i = 0; i < n; i++) {
      const c = el("span", { role: "listitem", title: "octetul " + i + ": " + glyph(input[i]) + " (0x" + hex(input[i], 2) + "), " + num(t.bytes.cost[i], 2) + " biți" }, glyph(input[i]));
      c.addEventListener("click", () => { pause(); go(i * 8 + 1); });
      cells.push(c);
      map.append(c);
    }

    /* ------------------------------------------------ deciziile algoritmului echipei */
    let decMarker = null, decBox = null;
    const d = t.decisions;
    if (d && d.segs.length) {
      decMarker = el("i", { class: "bv-mark" });
      const track = el("div", { class: "bv-track" }, d.segs.map((s) => {
        const seg = el("span", { title: KIND_TXT[s[2]] + ": " + s[1] + (s[1] === 1 ? " octet, " : " octeți, ") + num(s[3], 2) + " biți" });
        seg.style.flexGrow = String(s[1]);
        if (s[2] === 4) seg.style.backgroundColor = heat(s[3] / Math.max(1, s[1]), 0.55);
        else seg.className = "k" + s[2];
        return seg;
      }), decMarker);
      const kinds = [...new Set(d.segs.map((s) => s[2]))];
      const copies = d.segs.filter((s) => s[2] !== 4 && s[2] !== 0);
      decBox = el("div", { class: "bv-dec" },
        el("div", { class: "bv-dech" }, el("b", {}, d.label + " pe aceiași octeți"),
          el("span", {}, d.segs.length + " decizii, " + copies.length + " copieri, " + int(d.payload_bytes) + " octeți comprimați")),
        track,
        el("div", { class: "legend" }, kinds.map((k) => k === 4
          ? el("span", {}, el("i", { class: "heatkey" }), "octet prezis de model (verde = ieftin, roșu = scump)")
          : el("span", {}, el("i", { class: "k" + k }), KIND_TXT[k]))));
    }

    /* ------------------------------------------------ cele trei panouri */
    const gl = el("div", { class: "bv-glyph" }), gm = el("div", { class: "bv-gmeta" });
    const bitRow = el("div", { class: "bv-bits" }), ctxLine = el("div", { class: "bv-line" }), nodeLine = el("div", { class: "bv-line" });
    const tiles = [];
    for (let q = 0; q < 8; q++) { const b = el("span", {}); tiles.push(b); bitRow.append(b); }
    const byteTitle = el("h3", {}, "Octetul");
    const cardByte = el("div", { class: "bv-card" }, byteTitle, el("div", { class: "bv-gbox" }, gl, gm), bitRow, ctxLine, nodeLine);

    const p0Seg = el("span", { class: "bv-p0" }), p1Seg = el("span", { class: "bv-p1" });
    const pbar = el("div", { class: "bv-pbar" }, p0Seg, p1Seg);
    const pLeg = el("div", { class: "bv-pleg" });
    const costBig = el("div", { class: "bv-cost" }), verdict = el("p", { class: "bv-verdict" });
    const cardPred = el("div", { class: "bv-card" }, el("h3", {}, "Predicția modelului"), pbar, pLeg, costBig, verdict);

    const canvas = el("canvas", { class: "bv-canvas", height: 230, "aria-hidden": "true" });
    const ivNum = el("div", { class: "bv-ivnum" }), renorm = el("div", { class: "bv-renorm" });
    const cardIv = el("div", { class: "bv-card" }, el("h3", {}, "Intervalul codorului"), canvas, ivNum, renorm);

    /* ------------------------------------------------ iesirea */
    const outTiles = el("div", { class: "bv-out" });
    const barIn = el("i", {}), barOut = el("i", {}), txtIn = el("b", {}), txtOut = el("b", {}), txtRatio = el("b", {});
    const meters = el("div", { class: "bv-meters" },
      el("div", {}, el("span", {}, "biți citiți"), el("div", { class: "bv-m in" }, barIn), txtIn),
      el("div", {}, el("span", {}, "biți scriși"), el("div", { class: "bv-m out" }, barOut), txtOut),
      el("div", { class: "bv-ratio" }, el("span", {}, "biți scriși pe bit citit"), txtRatio));

    /* ------------------------------------------------ comenzi */
    const playBtn = el("button", { class: "sm pri", type: "button" }, "▶ Pornește");
    const mk = (txt, title, fn) => el("button", { class: "sm", type: "button", title, "aria-label": title, onclick: () => { pause(); fn(); } }, txt);
    const speed = el("select", { "aria-label": "Viteza" }, SPEEDS.map(([v, l]) => el("option", { value: v, selected: v === "16" }, l)));
    const scrub = el("input", { type: "range", min: 0, max: total, value: 0, step: 1, "aria-label": "Poziția în fluxul de biți" });
    const pos = el("span", { class: "bv-pos" });
    scrub.addEventListener("input", () => { pause(); go(+scrub.value); });
    playBtn.addEventListener("click", () => (st.playing ? pause() : play()));
    const ctl = el("div", { class: "ctl bv-ctl" }, mk("⏮", "La început", () => go(0)), mk("◀", "Un bit înapoi (←)", () => go(st.k - 1)),
      playBtn, mk("▶|", "Un bit înainte (→)", () => step(1)), mk("▶▶|", "Un octet înainte (Shift →)", () => step(8 - (st.k % 8))),
      speed, scrub, pos);

    const ratioAll = t.total_bits / total;
    const root = el("section", { class: "sec bv", tabindex: "-1" },
      el("div", { class: "bv-head" },
        el("div", {}, el("h2", {}, t.name),
          el("p", { class: "sub" }, int(n) + " octeți = " + int(total) + " biți de intrare. Codorul aritmetic (model de ordin " + t.order + ") îi scrie în " +
            int(output.length) + " octeți = " + num(100 * output.length / n, 1).replace(/,0$/, "") + "% din intrare, " + num(ratioAll, 3) + " biți pe bit.")),
        el("div", { class: "bv-legend" }, el("span", {}, "cost pe octet:"), el("i", { class: "heatbar" }), el("span", {}, "0"), el("span", {}, "8+ biți"))),
      map, decBox, ctl,
      el("div", { class: "bv-stage" }, cardByte, cardPred, cardIv),
      el("div", { class: "bv-bottom" },
        el("div", { class: "bv-card" }, el("h3", {}, "Ieșirea comprimată"), outTiles),
        el("div", { class: "bv-card" }, el("h3", {}, "Bilanț"), meters)),
      el("details", { class: "more bv-explain" }, el("summary", {}, "Ce se întâmplă aici?"),
        el("ol", {},
          el("li", {}, "Fiecare octet este codat ca 8 decizii binare, de la bitul cel mai semnificativ. Pentru fiecare, modelul dă o probabilitate că urmează 0, învățată din ce a văzut până atunci în același context."),
          el("li", {}, "Codorul ține un interval. La fiecare bit îl împarte proporțional cu probabilitatea și păstrează doar partea bitului care a venit. Un bit probabil păstrează aproape tot intervalul, deci costă aproape nimic: −log₂ p biți."),
          el("li", {}, "Când intervalul devine prea îngust (sub 2²⁴), primul său octet nu se mai poate schimba: iese în fișierul comprimat, iar intervalul este mărit de 256 de ori."),
          el("li", {}, "Un bit nu costă un număr întreg de biți: unul probabil costă mult sub 1 bit. Octeții de ieșire de mai sus sunt exact cei produși de algoritmul „Aritmetic” al aplicației.")))
    );
    host.replaceChildren(root);

    /* ------------------------------------------------ desenare */
    function bitBefore(j) { return j > 0 ? [B.low[j - 1], B.range[j - 1]] : [0, 0xFFFFFFFF]; }

    function drawCanvas(j, tw) {
      const cs = getComputedStyle(root);
      const col = (v) => cs.getPropertyValue(v).trim();
      const dpr = window.devicePixelRatio || 1, W = canvas.clientWidth || 300, H = 230;
      if (canvas.width !== Math.round(W * dpr)) canvas.width = Math.round(W * dpr);
      canvas.height = Math.round(H * dpr);
      const g = canvas.getContext("2d");
      g.setTransform(dpr, 0, 0, dpr, 0, 0);
      g.clearRect(0, 0, W, H);
      const x = 16, w = Math.min(120, W * 0.38), top = 8, h = H - 16;
      g.font = "12px ui-sans-serif, system-ui, sans-serif";
      g.textBaseline = "middle";
      if (j < 0) {
        g.fillStyle = col("--soft"); g.fillRect(x, top, w, h);
        g.strokeStyle = col("--line"); g.strokeRect(x + 0.5, top + 0.5, w - 1, h - 1);
        g.fillStyle = col("--mute"); g.fillText("[0, 1): nimic codat încă", x + w + 12, top + h / 2);
        return;
      }
      const [, rB] = bitBefore(j);
      const bound = Math.floor(rB / 2 ** t.prec_bits) * B.p0[j];
      const f = bound / rB, bit = B.bit[j];
      const a = bit ? f : 0, b = bit ? 1 : f;
      const e = 1 - Math.pow(1 - Math.min(1, tw), 3);
      const y0 = top + h * a * (1 - e), y1 = top + h * (b + (1 - b) * e);
      const brand = col("--brand"), mute = col("--mute"), line = col("--line");
      g.globalAlpha = 1 - e;                                      // partea pierduta dispare
      g.fillStyle = col("--soft");
      if (bit) g.fillRect(x, top, w, h * f); else g.fillRect(x, top + h * f, w, h * (1 - f));
      g.globalAlpha = 1;
      g.fillStyle = brand; g.globalAlpha = 0.85; g.fillRect(x, y0, w, Math.max(1, y1 - y0)); g.globalAlpha = 1;
      g.strokeStyle = line; g.strokeRect(x + 0.5, top + 0.5, w - 1, h - 1);
      if (e < 0.98) {                                              // linia de impartire si etichetele
        g.strokeStyle = col("--ink"); g.setLineDash([4, 3]);
        g.beginPath(); g.moveTo(x - 6, top + h * f); g.lineTo(x + w + 6, top + h * f); g.stroke(); g.setLineDash([]);
        g.fillStyle = bit ? mute : col("--ink");
        g.fillText("0 · " + num(100 * f, 1) + "%" + (bit ? "" : "  ← păstrat"), x + w + 12, top + Math.max(10, h * f / 2));
        g.fillStyle = bit ? col("--ink") : mute;
        g.fillText("1 · " + num(100 * (1 - f), 1) + "%" + (bit ? "  ← păstrat" : ""), x + w + 12, top + Math.min(h - 10, h * f + h * (1 - f) / 2));
      } else {
        g.fillStyle = col("--ink");
        g.fillText("partea bitului " + bit + " devine", x + w + 12, top + h / 2 - 9);
        g.fillText("noul interval", x + w + 12, top + h / 2 + 9);
      }
    }

    function show(k, tw) {
      st.tw = tw;
      const j = k - 1, bi = j >= 0 ? j >> 3 : -1, q = j >= 0 ? j & 7 : -1;
      // harta: doar celulele care isi schimba starea
      const done = k >> 3, cur = bi;
      if (st.shown !== k) {
        const lo = Math.min(st.shownDone ?? 0, done), hi = Math.max(st.shownDone ?? n, done);
        for (let i = Math.max(0, lo - 1); i < Math.min(n, hi + 1); i++) paintCell(i, done, cur);
        if (st.shownCur !== undefined && st.shownCur >= 0) paintCell(st.shownCur, done, cur);
        if (cur >= 0) { paintCell(cur, done, cur); if (st.playing) cells[cur].scrollIntoView({ block: "nearest" }); }
        st.shownDone = done; st.shownCur = cur;
      }
      if (decMarker) decMarker.style.left = (100 * Math.min(1, k / total)) + "%";
      scrub.value = k;
      pos.textContent = "bitul " + int(k) + " din " + int(total);
      // octetul curent
      if (bi < 0) {
        byteTitle.textContent = "Octetul";
        gl.textContent = "–"; gm.replaceChildren(el("span", {}, "apasă ▶ sau →"));
        tiles.forEach((tl) => { tl.className = ""; tl.textContent = "·"; });
        ctxLine.textContent = "Modelul începe fără să știe nimic: toate probabilitățile sunt 50%.";
        nodeLine.textContent = "";
        p0Seg.style.width = "50%"; p1Seg.style.width = "50%"; p0Seg.className = "bv-p0"; p1Seg.className = "bv-p1";
        pLeg.replaceChildren(el("span", {}, "0: 50%"), el("span", {}, "1: 50%"));
        costBig.textContent = ""; verdict.textContent = "Fiecare pas codează un bit al intrării.";
        ivNum.textContent = "low = 0x00000000, range = 0xFFFFFFFF";
        renorm.textContent = ""; renorm.className = "bv-renorm";
        drawCanvas(-1, 1);
      } else {
        const c = input[bi];
        byteTitle.textContent = "Octetul " + int(bi + 1) + " din " + int(n);
        gl.textContent = glyph(c);
        gm.replaceChildren(el("span", {}, "0x" + hex(c, 2)), el("span", {}, "zecimal " + c), el("span", {}, "cost total " + num(t.bytes.cost[bi], 2) + " biți"));
        tiles.forEach((tl, i) => {
          tl.textContent = (c >> (7 - i)) & 1;
          tl.className = i < q ? "done" : i === q ? "cur b" + B.bit[j] : "";
          if (i <= q) tl.title = num(cost[bi * 8 + i], 3) + " biți";
        });
        const ctx = t.bytes.ctx[bi];
        ctxLine.textContent = t.order === 0 ? "Context: niciunul (ordin 0), aceleași statistici pentru tot fișierul."
          : t.order === 1 ? (bi === 0 ? "Context: începutul fișierului (octetul anterior 0x00)." : "Context: după „" + glyph(input[bi - 1]) + "” (0x" + hex(input[bi - 1], 2) + "): statisticile învățate după acest octet.")
            : "Context nr. " + ctx + ", calculat din ultimii doi octeți.";
        let pref = ""; for (let i = 0; i < q; i++) pref += (c >> (7 - i)) & 1;
        nodeLine.textContent = "Bitul " + (q + 1) + " din 8; " + (q ? "biții deja codați ai octetului: " + pref + "." : "primul bit al octetului.");
        const p0 = B.p0[j] / one, bit = B.bit[j], pb = bit ? 1 - p0 : p0;
        p0Seg.style.width = (100 * p0) + "%"; p1Seg.style.width = (100 * (1 - p0)) + "%";
        p0Seg.className = "bv-p0" + (bit === 0 ? " hit" : ""); p1Seg.className = "bv-p1" + (bit === 1 ? " hit" : "");
        pLeg.replaceChildren(el("span", {}, "0: " + num(100 * p0, 1) + "%"), el("span", {}, "1: " + num(100 * (1 - p0), 1) + "%"));
        costBig.replaceChildren(el("span", {}, "a venit " + bit + " → "), el("b", { style: "color:" + heat(cost[j] * 1.6, 1) }, num(cost[j], 3) + " biți"),
          el("span", {}, " = −log₂ " + num(pb, 3)));
        verdict.textContent = Math.abs(pb - 0.5) < 0.02
          ? "Modelul nu are încă o preferință (≈50%) în acest context: bitul costă cam un bit."
          : pb >= 0.5
          ? "Modelul se aștepta la " + bit + " (" + num(100 * pb, 1) + "%): bitul costă " + (cost[j] < 1 ? "sub un bit." : "un bit.")
          : "Surpriză: modelul dădea doar " + num(100 * pb, 1) + "% pentru " + bit + ", deci bitul costă mai mult de un bit.";
        ivNum.textContent = "low = 0x" + hex(B.low[j], 8) + ", range = 0x" + hex(B.range[j], 8);
        const emitted = B.out[j] - (j > 0 ? B.out[j - 1] : 0);
        if (B.shift[j]) {
          renorm.className = "bv-renorm on";
          renorm.textContent = "Intervalul a scăzut sub 2²⁴: mărit ×" + (B.shift[j] > 1 ? "256^" + B.shift[j] : "256") + ". " +
            (emitted ? "Ies " + emitted + (emitted === 1 ? " octet" : " octeți") + " în fișierul comprimat." : "Octetul așteaptă un eventual transport (carry), iese la pasul următor.");
        } else { renorm.className = "bv-renorm"; renorm.textContent = "Intervalul e încă destul de larg: nu iese nimic."; }
        drawCanvas(j, tw);
      }
      // iesirea
      const nOut = k ? B.out[k - 1] : 0, newFrom = k > 1 ? B.out[k - 2] : 0;
      const from = Math.max(0, nOut - 72);
      outTiles.replaceChildren(...[
        from ? el("span", { class: "more" }, "+" + int(from) + " anterioare") : null,
        ...Array.from(output.subarray(from, nOut), (v, i) => el("span", { class: from + i >= newFrom && k ? "new" : "" }, hex(v, 2))),
        nOut ? null : el("span", { class: "more" }, "încă niciun octet: intervalul e larg")].filter(Boolean));
      barIn.style.width = (100 * k / total) + "%";
      barOut.style.width = (100 * cum[k] / total) + "%";
      txtIn.textContent = int(k);
      txtOut.textContent = num(cum[k], 1) + " (" + int(nOut) + " octeți = " + int(8 * nOut) + " biți ieșiți)";
      txtRatio.textContent = k ? num(cum[k] / k, 3) : "–";
      st.shown = k;
    }
    function paintCell(i, done, cur) {
      const c = cells[i];
      c.className = i < done ? "done" : "";
      if (i === cur) c.className += " cur";
      c.style.backgroundColor = i < done || i === cur ? heat(t.bytes.cost[i], i === cur && i >= done ? 0.25 : 0.42) : "";
    }

    /* ------------------------------------------------ redare */
    function go(k) { st.k = Math.max(0, Math.min(total, k)); show(st.k, 0); if (st.k >= total) pause(); }   // in pauza: impartirea intervalului
    function step(m) { st.k = Math.max(0, Math.min(total, st.k + m)); st.tween = reduce ? 1 : 0; st.tw0 = performance.now(); tick(); }
    function tick() {
      cancelAnimationFrame(st.raf);
      const frame = (now) => {
        const sp = +speed.value;
        if (st.playing) {
          if (!sp) { st.k = total; pause(); show(st.k, 1); return; }
          st.acc += ((now - st.last) / 1000) * sp; st.last = now;
          if (st.acc >= 1) {
            const m = Math.floor(st.acc); st.acc -= m;
            st.k = Math.min(total, st.k + m); st.tw0 = now;
            if (st.k >= total) { pause(); show(st.k, 1); return; }
          }
        }
        const dur = st.playing ? Math.min(600, 900 / Math.max(1, sp)) : 450;
        const tw = reduce || (st.playing && sp > 40) ? 1 : Math.min(1, (now - (st.tw0 || 0)) / dur);
        show(st.k, tw);
        if (st.playing || tw < 1) st.raf = requestAnimationFrame(frame);
      };
      st.raf = requestAnimationFrame(frame);
    }
    function play() {
      if (st.k >= total) st.k = 0;
      st.playing = true; st.last = performance.now(); st.acc = 1; playBtn.textContent = "❚❚ Pauză"; tick();
    }
    function pause() { st.playing = false; cancelAnimationFrame(st.raf); playBtn.textContent = st.k >= total ? "↺ Reia" : "▶ Continuă"; }
    function onKey(e) {
      if (!root.isConnected || root.closest("[hidden]") || /INPUT|SELECT|TEXTAREA/.test((e.target.tagName || ""))) return;
      if (e.key === " ") { e.preventDefault(); st.playing ? pause() : play(); }
      else if (e.key === "ArrowRight") { e.preventDefault(); pause(); step(e.shiftKey ? 8 : 1); }
      else if (e.key === "ArrowLeft") { e.preventDefault(); pause(); go(st.k - (e.shiftKey ? 8 : 1)); }
    }
    document.addEventListener("keydown", onKey);
    const ro = window.ResizeObserver ? new ResizeObserver(() => show(st.k, st.tw ?? 0)) : null;
    if (ro) ro.observe(canvas);
    show(0, 1);
    playBtn.textContent = "▶ Pornește";
    active = { stop() { pause(); document.removeEventListener("keydown", onKey); if (ro) ro.disconnect(); active = null; }, play, pause };
    return active;
  }

  window.BitView = { render, stop: () => active && active.stop(), pause: () => active && active.pause() };
})();
