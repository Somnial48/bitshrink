"use strict";
/* Arhivatorul din aplicatia de calculator, ca WinRAR / 7-Zip, gandit pentru oricine:
 *   - rasfoiesti folderele (Acasa › Documente › ...), selectezi, apesi „Comprima” sau „Extrage”;
 *   - dublu-clic pe o arhiva .bshk o DESCHIDE: vezi fisierele din ea, intri in foldere, deschizi un fisier,
 *     extragi tot sau doar ce alegi, unde vrei („Aici”, „In folderul «nume»”, „In alt folder…”);
 *   - ferestrele „Comprima” si „Extrage” intreaba doar ce conteaza: numele, viteza, parola, locul;
 *   - clic dreapta = meniul cu ce se poate face; „Ajutor” explica in 3 pasi.
 * Nimic nu se suprascrie: rezultatele noi primesc „ (2)”, „ (3)”...
 * Apare doar cand pagina e deschisa de aplicatie (jetonul vine in fragmentul URL #t=...). */
(() => {
  let token = "";
  try {
    const h = new URLSearchParams(location.hash.slice(1));
    token = h.get("t") || sessionStorage.getItem("bs-token") || "";
    if (h.get("t")) { sessionStorage.setItem("bs-token", token); history.replaceState(null, "", location.pathname); }
  } catch (_) { /* fara sessionStorage: jetonul ramane doar in memorie */ }
  if (!token) return;

  const NS = "http://www.w3.org/2000/svg";
  const ICONS = {
    pack: "M4 7h16v13H4zM9 7V4h6v3M9 12h6M12 10v5",
    unpack: "M4 7h16v13H4zM12 10v6M9 13l3 3 3-3",
    eye: "M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12zM12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6z",
    test: "M5 12l4 4 10-10",
    info: "M12 8v.01M11 12h1v5h1M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18z",
    help: "M9.5 9a2.5 2.5 0 1 1 3.5 2.3c-.6.3-1 .9-1 1.6v.6M12 17v.01M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18z",
    edit: "M4 20h4L19 9l-4-4L4 16zM14 6l4 4",
    bits: "M4 6h4v4H4zM10 6h4v4h-4zM16 6h4v4h-4zM4 14h4v4H4zM10 14h4v4h-4z",
    back: "M15 6l-6 6 6 6", up: "M12 19V6M6 11l6-6 6 6", refresh: "M20 11a8 8 0 1 0-2.3 5.7M20 5v6h-6",
    folder: "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
    file: "M6 3h8l4 4v14H6zM14 3v4h4",
    archive: "M6 3h12v18H6zM11 3v2h2V3M11 7h2v2h-2zM11 11h2v2h-2zM10 15h4v3h-4z",
    place: "M3 10l9-6 9 6v10H3z",
    close: "M6 6l12 12M18 6L6 18",
    lock: "M6 11h12v9H6zM8 11V8a4 4 0 0 1 8 0v3",
  };
  function icon(name, cls) {
    const s = document.createElementNS(NS, "svg");
    s.setAttribute("viewBox", "0 0 24 24"); s.setAttribute("aria-hidden", "true"); s.setAttribute("class", "ico " + (cls || name));
    const p = document.createElementNS(NS, "path");
    p.setAttribute("d", ICONS[name]);
    s.append(p);
    return s;
  }
  document.querySelectorAll("#v-desk [data-icon]").forEach((b) => b.prepend(icon(b.dataset.icon)));

  async function local(url, opts) {
    const o = Object.assign({}, opts || {});
    o.headers = Object.assign({ "X-BitShrink-Token": token }, o.headers || {});
    if (o.json !== undefined) { o.method = o.method || "POST"; o.body = JSON.stringify(o.json); o.headers["Content-Type"] = "application/json"; delete o.json; }
    return api(url, o);
  }
  const q = (p) => "?path=" + encodeURIComponent(p);
  const when = (s) => (s ? new Date(s * 1000).toLocaleString("ro-RO", { day: "2-digit", month: "2-digit", year: "numeric", hour: "2-digit", minute: "2-digit" }) : "");
  const ext = (n) => (n.includes(".") ? n.split(".").pop().toLowerCase() : "");
  const KINDS = { pdf: "Document PDF", doc: "Document Word", docx: "Document Word", xls: "Foaie Excel", xlsx: "Foaie Excel", ppt: "Prezentare",
    pptx: "Prezentare", txt: "Text", md: "Text", csv: "Tabel", jpg: "Fotografie", jpeg: "Fotografie", png: "Imagine", gif: "Imagine",
    heic: "Fotografie", bmp: "Imagine", mp4: "Video", mov: "Video", avi: "Video", mkv: "Video", mp3: "Muzică", wav: "Sunet", m4a: "Sunet",
    zip: "Arhivă ZIP", rar: "Arhivă RAR", "7z": "Arhivă 7-Zip", tar: "Arhivă tar", exe: "Program", app: "Aplicație", dmg: "Imagine disc",
    html: "Pagină web", js: "Cod", py: "Cod", c: "Cod", json: "Date", sqlite: "Bază de date", db: "Bază de date" };
  const kind = (it) => it.dir ? "Folder" : it.archive || ext(it.name) === "bshk" ? "Arhivă BitShrink" : KINDS[ext(it.name)] || (ext(it.name) ? ext(it.name).toUpperCase() + " fișier" : "Fișier");
  const isArchive = (it) => !it.dir && !it.entry && (it.archive || ext(it.name) === "bshk");
  const base = (p) => String(p).split(/[\\/]/).filter(Boolean).pop() || p;
  const dirOf = (p) => { const s = String(p).replace(/[\\/]+$/, ""), i = Math.max(s.lastIndexOf("/"), s.lastIndexOf("\\")); return i > 0 ? s.slice(0, i) : (i === 0 ? s.slice(0, 1) : s); };
  const finder = () => (/Mac/.test(navigator.platform) ? "Finder" : /Win/.test(navigator.platform) ? "Explorer" : "folder");
  const mod = /Mac/.test(navigator.platform) ? "⌘" : "Ctrl";
  const S = { path: "", items: [], sel: new Set(), anchor: -1, cursor: -1, history: [], sort: "name", dir: 1, rows: [], home: "", arch: null };

  /* ---------------------------------------------------------------- navigare in foldere */
  async function open(path, push = true) {
    try {
      const r = await local("/api/local/list" + q(path));
      if (push && S.path && (S.path !== r.path || S.arch)) S.history.push(S.path);
      S.arch = null;
      S.path = r.path; S.parent = r.parent; S.items = r.items; S.sel.clear(); S.anchor = S.cursor = -1;
      $("d-path").value = r.path;
      draw(); side();
      try { localStorage.setItem("bs-last", r.path); } catch (_) { /* fara stocare */ }
    } catch (e) { status(e.message, true); }
  }
  /* ---------------------------------------------------------------- o arhiva deschisa (ca in WinRAR) */
  async function openArchive(it, password) {
    status("Se deschide arhiva „" + it.name + "”…");
    document.body.classList.add("busy");
    try {
      const r = await local("/api/local/contents", { json: { path: it.path, password: password || null } });
      if (S.path && !S.arch) S.history.push(S.path);
      S.arch = { path: it.path, name: it.name, dir: dirOf(it.path), cwd: "", password: password || null, info: r };
      S.sel.clear(); S.anchor = S.cursor = -1;
      draw(); side();
      $("d-files").focus();
    } catch (e) {
      if (/parol/i.test(e.message)) {
        const pw = await askPassword(it.name, !!password);
        if (pw) return openArchive(it, pw);
        status("Arhiva are parolă; fără ea nu se poate deschide.", true);
      } else status(e.message, true);
    } finally { document.body.classList.remove("busy"); }
  }
  function closeArchive() { const d = S.arch && S.arch.dir; S.arch = null; open(d || S.path, false); }
  function cdArchive(cwd) { S.arch.cwd = cwd; S.sel.clear(); S.anchor = S.cursor = -1; draw(); side(); }
  /* elementele din folderul curent al arhivei (calea completa din arhiva ramane in .path) */
  function archRows() {
    const A = S.arch, pre = A.cwd ? A.cwd + "/" : "", map = new Map();
    for (const e of A.info.entries) {
      if (pre && !e.path.startsWith(pre)) continue;
      const rest = e.path.slice(pre.length);
      if (!rest) continue;
      const i = rest.indexOf("/"), nm = i < 0 ? rest : rest.slice(0, i), isDir = i >= 0 || e.dir;
      const cur = map.get(nm) || { name: nm, path: pre + nm, dir: isDir, size: 0, mtime: 0, entry: true };
      if (isDir) { cur.dir = true; if (!e.dir) cur.size += e.size; } else { cur.size = e.size; cur.mtime = e.mtime; }
      map.set(nm, cur);
    }
    return [...map.values()];
  }
  async function openEntry(it) {
    const A = S.arch;
    status("Se deschide „" + it.name + "”…");
    try {
      await local("/api/local/open", { json: { path: A.path, entry: it.path, strip: A.cwd || null, password: A.password } });
      status("„" + it.name + "” s-a deschis cu programul lui (o copie temporară; arhiva rămâne neschimbată).");
    } catch (e) { status(e.message, true); }
  }

  /* ---------------------------------------------------------------- lista si adresa */
  function sorted(items) {
    const k = S.sort, d = S.dir;
    return [...items].sort((a, b) => (b.dir - a.dir) || d * (k === "size" ? (a.size || 0) - (b.size || 0)
      : k === "mtime" ? a.mtime - b.mtime : k === "type" ? kind(a).localeCompare(kind(b), "ro") || a.name.localeCompare(b.name, "ro")
        : a.name.localeCompare(b.name, "ro", { numeric: true, sensitivity: "base" })));
  }
  function draw() {
    S.rows = sorted(S.arch ? archRows() : S.items);
    $("d-rows").replaceChildren(...S.rows.map((it, i) => {
      const tr = el("tr", { class: S.sel.has(it.path) ? "sel" : "", "data-i": i, "aria-selected": S.sel.has(it.path) },
        el("td", { class: "nm" }, icon(it.dir ? "folder" : isArchive(it) ? "archive" : "file"), el("span", {}, it.name)),
        el("td", { class: "num" }, it.dir && !it.entry ? "" : size(it.size)),
        el("td", {}, when(it.mtime)), el("td", {}, kind(it)));
      tr.addEventListener("mousedown", (e) => pick(i, e));
      tr.addEventListener("dblclick", () => activate(it));
      tr.addEventListener("contextmenu", (e) => { e.preventDefault(); if (!S.sel.has(it.path)) pick(i, e); menu(e.clientX, e.clientY); });
      return tr;
    }));
    $("d-empty").hidden = S.rows.length > 0;
    $("d-empty").textContent = S.arch ? "Folder gol în arhivă" : "Folder gol. Trage aici fișiere din " + finder() + " ca să le comprimi.";
    document.querySelectorAll("#v-desk th.sort").forEach((th) => {
      th.classList.toggle("on", th.dataset.sort === S.sort);
      th.dataset.dir = th.dataset.sort === S.sort ? (S.dir > 0 ? "↑" : "↓") : "";
    });
    crumbs(); archbar(); tools(); status();
  }
  /* „Acasă › Documente › Proiect” în locul căii lungi; în arhivă: „… › Poze.tar.bshk › Poze” */
  function crumbs() {
    const box = $("d-crumbs"), parts = [];
    const folderPath = S.arch ? S.arch.dir : S.path;
    let rest = folderPath, start = "", label0 = "";
    if (S.home && (folderPath === S.home || folderPath.startsWith(S.home + "/") || folderPath.startsWith(S.home + "\\"))) {
      start = S.home; label0 = "Acasă"; rest = folderPath.slice(S.home.length);
    } else if (/^[A-Za-z]:[\\/]/.test(folderPath)) { start = folderPath.slice(0, 3); label0 = folderPath.slice(0, 2); rest = folderPath.slice(3); }
    else { start = "/"; label0 = "Disc"; rest = folderPath.slice(1); }
    const sep = folderPath.includes("\\") && !folderPath.includes("/") ? "\\" : "/";
    parts.push({ label: label0, go: () => open(start), home: label0 === "Acasă" });
    let acc = start;
    for (const seg of rest.split(/[\\/]/).filter(Boolean)) {
      acc = acc.endsWith(sep) ? acc + seg : acc + sep + seg;
      const target = acc;
      parts.push({ label: seg, go: () => open(target) });
    }
    if (S.arch) {
      parts.push({ label: S.arch.name, go: () => cdArchive(""), archive: true });
      let c = "";
      for (const seg of S.arch.cwd.split("/").filter(Boolean)) { c = c ? c + "/" + seg : seg; const t = c; parts.push({ label: seg, go: () => cdArchive(t) }); }
    }
    box.replaceChildren(...parts.flatMap((p, i) => {
      const b = el("button", { class: "crumb" + (i === parts.length - 1 ? " on" : "") + (p.archive ? " arc" : ""), type: "button", onclick: p.go },
        p.home ? icon("place", "home") : p.archive ? icon("archive") : null, p.label);
      return i ? [el("span", { class: "csep", "aria-hidden": "true" }, "›"), b] : [b];
    }));
    box.scrollLeft = box.scrollWidth;
    $("d-up").disabled = S.arch ? false : !S.parent;
    $("d-back").disabled = !S.history.length && !S.arch;
  }
  function archbar() {
    const bar = $("d-archbar");
    if (!S.arch) { bar.hidden = true; return; }
    const A = S.arch.info, files = A.entries.filter((e) => !e.dir).length;
    bar.hidden = false;
    bar.replaceChildren(icon("archive"),
      el("div", { class: "grow" }, el("b", {}, "Ești în arhiva „" + S.arch.name + "”"),
        el("span", {}, files + (files === 1 ? " fișier" : " fișiere") + " · " + size(A.total) + " în " + size(A.archive_bytes) +
          (A.protected ? " · protejată cu parolă" : "") + " · dublu-clic pe un fișier îl deschide")),
      el("button", { class: "pri", type: "button", onclick: () => extractDialog({ arch: S.arch, entries: [] }) }, "Extrage tot…"),
      el("button", { class: "ghost", type: "button", onclick: closeArchive }, "Închide arhiva"));
  }
  function tools() {
    const a = !!S.arch, sel = selected();
    $("d-pack").disabled = a;
    $("d-view").disabled = a;
    $("d-hint").textContent = a ? "Dublu-clic: deschide · Backspace: un nivel mai sus · " + mod + "+A: tot · clic dreapta: opțiuni"
      : "Dublu-clic pe o arhivă: o deschide · clic dreapta: opțiuni · trage fișiere aici ca să le comprimi";
    $("d-unpack").title = a ? (sel.length ? "Extrage elementele selectate din arhivă" : "Extrage tot din arhivă") : "Scoate fișierele din arhiva selectată";
  }
  function pick(i, e) {
    const it = S.rows[i];
    if (e.shiftKey && S.anchor >= 0) {
      if (!(e.metaKey || e.ctrlKey)) S.sel.clear();
      const [a, b] = [Math.min(S.anchor, i), Math.max(S.anchor, i)];
      for (let k = a; k <= b; k++) S.sel.add(S.rows[k].path);
    } else if (e.metaKey || e.ctrlKey) {
      S.sel.has(it.path) ? S.sel.delete(it.path) : S.sel.add(it.path);
      S.anchor = i;
    } else if (!(e.button === 2 && S.sel.has(it.path))) {
      S.sel.clear(); S.sel.add(it.path); S.anchor = i;
    }
    S.cursor = i;
    paintSel(); side();
  }
  function paintSel() {
    [...$("d-rows").children].forEach((tr, i) => {
      const on = S.sel.has(S.rows[i].path);
      tr.classList.toggle("sel", on); tr.classList.toggle("cursor", i === S.cursor); tr.setAttribute("aria-selected", on);
    });
    tools(); status();
  }
  const selected = () => S.rows.filter((it) => S.sel.has(it.path));
  function activate(it) {
    if (S.arch) return it.dir ? cdArchive(it.path) : openEntry(it);
    if (it.dir) open(it.path);
    else if (isArchive(it)) openArchive(it);
    else compressDialog([it]);
  }
  function upLevel() {
    if (S.arch) return S.arch.cwd ? cdArchive(S.arch.cwd.includes("/") ? S.arch.cwd.slice(0, S.arch.cwd.lastIndexOf("/")) : "") : closeArchive();
    if (S.parent) open(S.parent);
  }
  function status(text, err) {
    const sel = selected();
    const bytes = sel.reduce((s, it) => s + (it.size || 0), 0);
    $("d-status").className = err ? "err-t" : "";
    $("d-status").textContent = text || (S.rows.length + (S.rows.length === 1 ? " obiect" : " obiecte") +
      (sel.length ? " · " + sel.length + " selectate" + (bytes ? " (" + size(bytes) + ")" : "") : ""));
  }

  /* ---------------------------------------------------------------- panoul din dreapta */
  const row = (k, v) => [el("dt", {}, k), el("dd", {}, v)];
  let sideSeq = 0;
  async function side() {
    const sel = selected(), box = $("d-side"), seq = ++sideSeq;
    if (S.arch) {
      const A = S.arch.info;
      box.replaceChildren(el("h3", {}, icon("archive"), S.arch.name),
        el("dl", {}, row("Fișiere", String(A.entries.filter((e) => !e.dir).length)), row("Mărime reală", size(A.total)),
          row("Arhiva", size(A.archive_bytes)), row("Parolă", A.protected ? "da" : "nu")),
        sel.length ? el("p", {}, sel.length + (sel.length === 1 ? " element selectat" : " elemente selectate") + ".") : el("p", { class: "meta" }, "Selectează fișiere ca să extragi doar o parte; altfel se extrage tot."),
        el("div", { class: "acts col" },
          el("button", { class: "pri", onclick: () => extractDialog({ arch: S.arch, entries: sel.map((x) => x.path) }) }, sel.length ? "Extrage selecția…" : "Extrage tot…"),
          el("button", { class: "ghost", onclick: () => runJob({ action: "test", paths: [S.arch.path], password: S.arch.password }, "Verificarea arhivei", [S.arch.name]) }, "Testează arhiva"),
          el("button", { class: "ghost", onclick: closeArchive }, "Închide arhiva")));
      return;
    }
    if (!sel.length) {
      box.replaceChildren(el("div", { class: "side-empty" }, icon("archive", "big"),
        el("p", { class: "lead" }, "Ce vrei să faci?"),
        el("ol", { class: "steps" },
          el("li", {}, el("b", {}, "Comprimă: "), "selectează fișiere sau foldere și apasă „Comprimă”."),
          el("li", {}, el("b", {}, "Deschide o arhivă: "), "dublu-clic pe un fișier .bshk."),
          el("li", {}, el("b", {}, "Extrage: "), "selectează arhiva și apasă „Extrage”.")),
        el("p", { class: "meta" }, "Fișierele originale nu se modifică și nimic nu se suprascrie."),
        el("button", { class: "link", onclick: helpDialog }, "Mai multe în Ajutor")));
      return;
    }
    if (sel.length > 1) {
      const archives = sel.filter(isArchive);
      box.replaceChildren(el("h3", {}, sel.length + " obiecte selectate"),
        el("dl", {}, row("Fișiere", String(sel.filter((x) => !x.dir).length)), row("Foldere", String(sel.filter((x) => x.dir).length)),
          row("Mărime", size(sel.reduce((s, it) => s + (it.size || 0), 0)))),
        el("div", { class: "acts col" },
          archives.length < sel.length ? el("button", { class: "pri", onclick: () => compressDialog(sel) }, "Comprimă…") : null,
          archives.length ? el("button", { class: archives.length === sel.length ? "pri" : "ghost", onclick: () => extractDialog({ archives }) }, "Extrage arhivele…") : null));
      return;
    }
    const it = sel[0];
    box.replaceChildren(el("h3", {}, icon(it.dir ? "folder" : isArchive(it) ? "archive" : "file"), it.name), el("div", { class: "status" }, "Se citesc detaliile…"));
    try {
      const r = await local("/api/local/info" + q(it.path));
      if (seq !== sideSeq) return;
      const parts = [el("h3", {}, icon(it.dir ? "folder" : isArchive(it) ? "archive" : "file"), it.name)];
      const a = r.archive;
      if (a) {
        const pct = a.raw_len ? (100 * r.size / a.raw_len) : 0;
        parts.push(el("div", { class: "ratio" }, el("b", {}, (a.raw_len ? pct.toFixed(0) : "–") + "%"), el("span", {}, "din mărimea reală")),
          el("div", { class: "rbar" }, el("i", { style: "width:" + Math.min(100, Math.max(1, pct)) + "%" })),
          el("dl", {}, row("Conține", a.name || "–"), row("Mărime reală", a.raw_len != null ? size(a.raw_len) : "–"), row("Arhiva", size(r.size)),
            row("Parolă", a.protected ? "da" : "nu")),
          el("div", { class: "acts col" },
            el("button", { class: "pri", onclick: () => openArchive(it) }, "Deschide arhiva"),
            el("button", { class: "ghost", onclick: () => extractDialog({ archives: [it] }) }, "Extrage…")),
          el("details", { class: "tech" }, el("summary", {}, "Detalii tehnice"),
            el("dl", {}, row("Algoritm", a.algo), row("Transformări", a.chain.length ? a.chain.join(" → ") : "niciuna"),
              row("Restaurare", a.fidelity === "pixeli" ? "pixeli identici" : "octet cu octet"),
              row("SHA-256", a.sha256 ? a.sha256.slice(0, 16) + "…" : "–"), row("Format", ".bshk v" + a.version))));
      } else {
        parts.push(el("dl", {}, row("Tip", kind(it)), row("Mărime", it.dir ? "folder" : size(r.size)), row("Modificat", when(r.mtime))),
          el("div", { class: "acts col" }, el("button", { class: "pri", onclick: () => compressDialog([it]) }, "Comprimă…")),
          it.dir ? null : el("button", { class: "link", onclick: animate }, "Vezi cum se comprimă, bit cu bit"));
      }
      parts.push(el("button", { class: "link", onclick: () => local("/api/local/reveal", { json: { path: it.path } }).catch(() => {}) }, "Arată în " + finder()));
      box.replaceChildren(...parts);
    } catch (e) { if (seq === sideSeq) box.replaceChildren(el("div", { class: "err" }, e.message)); }
  }

  /* ---------------------------------------------------------------- ferestre de dialog */
  function dialog(title, body, okLabel, opts = {}) {
    return new Promise((resolve) => {
      const ok = el("button", { class: "pri", type: "submit" }, okLabel);
      const cancel = el("button", { class: "ghost", type: "button" }, opts.cancel || "Anulează");
      const form = el("form", { class: "dlg " + (opts.cls || ""), role: "dialog", "aria-modal": "true", "aria-label": title },
        el("div", { class: "dhead" }, el("h3", {}, title), el("button", { class: "ib x", type: "button", "aria-label": "Închide", onclick: () => done(null) }, icon("close"))),
        ...body, el("div", { class: "acts end" }, cancel, ok));
      const modal = el("div", { class: "modal" }, form);
      const done = (v) => { modal.remove(); document.removeEventListener("keydown", esc, true); $("d-files").focus(); resolve(v); };
      const esc = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); done(null); } };
      form.addEventListener("submit", (e) => { e.preventDefault(); const v = opts.value ? opts.value() : true; if (v !== undefined) done(v); });
      cancel.addEventListener("click", () => done(null));
      modal.addEventListener("mousedown", (e) => { if (e.target === modal) done(null); });
      document.addEventListener("keydown", esc, true);
      document.body.append(modal);
      (form.querySelector("[autofocus]") || ok).focus();
    });
  }
  const field = (label, input, hint) => el("label", { class: "field" }, el("span", { class: "flabel" }, label), input, hint ? el("small", {}, hint) : null);
  function passwordInput(placeholder) {
    const inp = el("input", { type: "password", autocomplete: "new-password", placeholder: placeholder || "fără parolă", spellcheck: "false" });
    const eye = el("button", { class: "ib", type: "button", title: "Arată parola", "aria-label": "Arată parola" }, icon("eye"));
    eye.addEventListener("click", () => { inp.type = inp.type === "password" ? "text" : "password"; });
    return { box: el("div", { class: "pw" }, inp, eye), inp };
  }
  async function askPassword(name, wrong) {
    const p = passwordInput("parola arhivei");
    p.inp.setAttribute("autofocus", "");
    return dialog("Arhiva are parolă", [
      el("p", {}, (wrong ? "Parola nu a fost bună. " : "") + "„" + name + "” este protejată. Scrie parola ca să continui."),
      p.box], "Continuă", { value: () => p.inp.value || undefined, cls: "narrow" });
  }
  function seg(options, value) {
    let cur = value;
    const hint = el("small", { class: "seghint" });
    const btns = options.map((o) => {
      const b = el("button", { type: "button", class: "segb" + (o.value === cur ? " on" : ""), "aria-pressed": o.value === cur }, o.label);
      b.addEventListener("click", () => { cur = o.value; btns.forEach((x, i) => { x.classList.toggle("on", options[i].value === cur); x.setAttribute("aria-pressed", options[i].value === cur); }); hint.textContent = o.hint; });
      return b;
    });
    hint.textContent = options.find((o) => o.value === cur).hint;
    return { box: el("div", {}, el("div", { class: "seg", role: "group" }, btns), hint), get: () => cur };
  }
  function radios(name, options) {
    const box = el("div", { class: "radios" });
    options.forEach((o, i) => {
      const r = el("input", { type: "radio", name, value: o.value, checked: i === 0 || null });
      box.append(el("label", { class: "radio" }, r, el("span", {}, el("b", {}, o.label), o.hint ? el("small", {}, o.hint) : null, o.extra || null)));
    });
    return { box, get: () => (box.querySelector("input:checked") || {}).value };
  }

  /* „Comprimă”: numele arhivei, o singură arhivă sau câte una, viteza, parola */
  async function compressDialog(items) {
    items = items.filter((x) => !x.entry);
    if (!items.length) return status("Selectează ce vrei să comprimi.", true);
    const many = items.length > 1;
    const folderName = base(S.path) || "Arhivă";
    const def = many ? folderName + ".tar.bshk" : items[0].name + (items[0].dir ? ".tar.bshk" : ".bshk");
    const name = el("input", { value: def, spellcheck: "false", autofocus: "" });
    const how = many ? radios("bs-how", [
      { value: "one", label: "O singură arhivă", hint: "toate împreună, ca un .zip" },
      { value: "each", label: "Câte o arhivă pentru fiecare", hint: items.length + " arhive separate" }]) : null;
    if (how) how.box.addEventListener("change", () => { name.disabled = how.get() === "each"; });
    const lvl = seg([
      { value: "rapid", label: "Rapidă", hint: "Termină cel mai repede; arhiva iese puțin mai mare." },
      { value: "echilibrat", label: "Normală", hint: "Recomandat: echilibru între mărime și timp." },
      { value: "maxim", label: "Maximă", hint: "Arhiva cea mai mică; durează mai mult." }], "echilibrat");
    const pw = passwordInput();
    const what = many ? items.length + " obiecte (" + size(items.reduce((s, it) => s + (it.size || 0), 0)) + ")" : "„" + items[0].name + "”";
    const ok = await dialog("Comprimă " + what, [
      field("Numele arhivei", name, "Se salvează în același folder: " + (base(dirOf(items[0].path)) || dirOf(items[0].path))),
      how ? field("Cum", how.box) : null,
      field("Comprimare", lvl.box),
      field("Parolă (opțional)", pw.box, "Fără parola corectă, BitShrink nu deschide arhiva și observă orice modificare. Parola nu criptează conținutul: pentru documente secrete folosește și criptare."),
    ].filter(Boolean), "Comprimă", { value: () => true });
    if (!ok) return;
    const one = many && how.get() !== "each";
    await runJob({ action: one ? "pack_one" : "pack", paths: items.map((x) => x.path), objective: lvl.get(), password: pw.inp.value || null,
      name: (one || !many) ? name.value.trim() || null : null }, one ? "Comprimare într-o singură arhivă" : "Comprimare", items.map((x) => x.name));
  }

  /* „Extrage”: aici, într-un folder nou cu numele arhivei sau în alt folder; din arhiva deschisă: tot sau selecția */
  async function extractDialog(o) {
    const archives = o.arch ? [{ path: o.arch.path, name: o.arch.name }] : (o.archives || []).filter(isArchive);
    if (!archives.length) return status("Selectează una sau mai multe arhive .bshk.", true);
    const first = archives[0], where = dirOf(first.path), stem = first.name.replace(/\.bshk$/i, "").replace(/\.tar$/i, "");
    let other = "";
    const otherLabel = el("small", { class: "path" }, "niciun folder ales");
    const choose = el("button", { class: "ghost sm", type: "button" }, "Alege…");
    const dest = radios("bs-dest", [
      { value: "here", label: "Aici, lângă arhivă", hint: base(where) || where },
      { value: "sub", label: archives.length > 1 ? "Fiecare în folderul ei" : "Într-un folder nou: „" + stem + "”", hint: "nimic nu se amestecă cu fișierele existente" },
      { value: "other", label: "În alt folder…", hint: null, extra: el("span", { class: "pick" }, choose, otherLabel) }]);
    choose.addEventListener("click", async () => {
      const p = await pickFolder(other || where);
      if (p) { other = p; otherLabel.textContent = p; dest.box.querySelector('input[value="other"]').checked = true; }
    });
    let prot = o.arch ? o.arch.info.protected : false;
    if (!o.arch && archives.length === 1) { try { prot = !!(await local("/api/local/info" + q(first.path))).archive.protected; } catch (_) { /* necunoscut */ } }
    const pw = passwordInput("parola arhivei");
    if (o.arch && o.arch.password) pw.inp.value = o.arch.password;
    const n = o.entries && o.entries.length;
    const title = n ? "Extrage " + n + (n === 1 ? " element" : " elemente") + " din „" + first.name + "”"
      : archives.length > 1 ? "Extrage " + archives.length + " arhive" : "Extrage „" + first.name + "”";
    const ok = await dialog(title, [field("Unde?", dest.box), prot ? field("Parolă", pw.box) : null].filter(Boolean), "Extrage", {
      value: () => { if (dest.get() === "other" && !other) { otherLabel.textContent = "Alege mai întâi folderul."; otherLabel.classList.add("err-t"); return undefined; } return true; } });
    if (!ok) return;
    const d = dest.get();
    await runJob({ action: "unpack", paths: archives.map((x) => x.path), dest: d === "other" ? other : null, subfolder: d === "sub",
      entries: n ? o.entries : null, strip: o.arch && n ? o.arch.cwd || null : null,
      password: pw.inp.value || null }, "Extragere", archives.map((x) => x.name));
  }

  /* alegerea unui folder (destinația extragerii), în aplicație: aceleași locuri și aceeași navigare */
  function pickFolder(start) {
    return new Promise((resolve) => {
      let cur = "";
      const list = el("div", { class: "fpick" }), here = el("div", { class: "path" });
      const places = el("div", { class: "fplaces" });
      async function go(p) {
        try {
          const r = await local("/api/local/list" + q(p));
          cur = r.path; here.textContent = r.path;
          const dirs = r.items.filter((x) => x.dir);
          list.replaceChildren(...[
            r.parent ? el("button", { type: "button", class: "frow up", onclick: () => go(r.parent) }, icon("up"), "Un nivel mai sus") : null,
            ...dirs.map((x) => el("button", { type: "button", class: "frow", onclick: () => go(x.path) }, icon("folder"), x.name)),
            dirs.length ? null : el("div", { class: "meta" }, "Niciun subfolder aici.")].filter(Boolean));
        } catch (e) { here.textContent = e.message; }
      }
      local("/api/local/places").then((r) => places.replaceChildren(...r.places.map((p) =>
        el("button", { type: "button", class: "ghost sm", onclick: () => go(p.path) }, p.name)))).catch(() => {});
      dialog("Alege folderul", [places, here, list], "Alege acest folder", { value: () => cur || undefined, cls: "wide" }).then(resolve);
      go(start);
    });
  }

  /* „Ajutor”: în 3 pași, plus meniul de clic dreapta din Finder / Explorer */
  function helpDialog() {
    const msg = el("p", { class: "meta" });
    const go = (on) => async () => {
      try { msg.textContent = (await local("/api/integrare", { json: { on }, headers: { "X-BitShrink": "1" } })).message; }
      catch (e) { msg.textContent = e.message; }
    };
    try { localStorage.setItem("bs-help", "1"); } catch (_) { /* fara stocare */ }
    return dialog("Cum se folosește BitShrink", [
      el("ol", { class: "steps mare" },
        el("li", {}, el("b", {}, "Ca să faci o arhivă: "), "selectează fișierele sau folderele (", mod, "+clic pentru mai multe), apasă ", el("b", {}, "Comprimă"), ", apoi încă o dată Comprimă. Arhiva .bshk apare lângă ele."),
        el("li", {}, el("b", {}, "Ca să vezi ce e într-o arhivă: "), "dublu-clic pe ea. Intri în foldere ca de obicei; dublu-clic pe un fișier îl deschide."),
        el("li", {}, el("b", {}, "Ca să scoți fișierele: "), "apasă ", el("b", {}, "Extrage"), " și alege unde: aici, într-un folder nou sau în alt folder.")),
      el("p", {}, "Originalele nu se schimbă și nimic nu se suprascrie: dacă un nume există deja, noul fișier primește „ (2)”. Fiecare arhivă e verificată înainte să fie salvată."),
      el("h4", {}, "Direct din " + finder()),
      el("p", {}, /Mac/.test(navigator.platform)
        ? "Clic dreapta pe un fișier sau folder → Quick Actions → „Comprimă cu BitShrink”; pe o arhivă → „Dezarhivează cu BitShrink”."
        : "Clic dreapta pe un fișier sau folder → „Comprimă cu BitShrink”; pe o arhivă → „Dezarhivează cu BitShrink”. Mai multe fișiere: „Trimite către → BitShrink (o singură arhivă)”."),
      el("div", { class: "acts" }, el("button", { class: "ghost", type: "button", onclick: go(true) }, "Adaugă în meniul de clic dreapta"),
        el("button", { class: "ghost", type: "button", onclick: go(false) }, "Scoate")), msg,
    ], "Am înțeles", { cls: "wide", cancel: "Închide" });
  }

  /* ---------------------------------------------------------------- meniul de clic dreapta din listă */
  function menu(x, y) {
    closeMenu();
    const sel = selected(), one = sel.length === 1 ? sel[0] : null, items = [];
    const add = (label, fn, cls) => items.push(el("button", { type: "button", class: "mi " + (cls || ""), onclick: () => { closeMenu(); fn(); } }, label));
    const sepr = () => items.push(el("div", { class: "msep" }));
    if (S.arch) {
      if (one && one.dir) add("Deschide folderul", () => cdArchive(one.path), "b");
      if (one && !one.dir) add("Deschide", () => openEntry(one), "b");
      add(sel.length ? "Extrage selecția…" : "Extrage tot…", () => extractDialog({ arch: S.arch, entries: sel.map((s) => s.path) }));
      sepr(); add("Închide arhiva", closeArchive);
    } else if (sel.length) {
      const archives = sel.filter(isArchive), others = sel.filter((s) => !isArchive(s));
      if (one && one.dir) add("Deschide", () => open(one.path), "b");
      if (one && isArchive(one)) add("Deschide arhiva", () => openArchive(one), "b");
      if (archives.length) {
        add("Extrage aici", () => runJob({ action: "unpack", paths: archives.map((a) => a.path) }, "Extragere", archives.map((a) => a.name)));
        add(archives.length === 1 ? "Extrage în „" + archives[0].name.replace(/\.bshk$/i, "").replace(/\.tar$/i, "") + "”" : "Extrage fiecare în folderul ei",
          () => runJob({ action: "unpack", paths: archives.map((a) => a.path), subfolder: true }, "Extragere", archives.map((a) => a.name)));
        add("Extrage în…", () => extractDialog({ archives }));
        add("Testează", () => runJob({ action: "test", paths: archives.map((a) => a.path) }, "Verificarea arhivelor", archives.map((a) => a.name)));
      }
      if (others.length) {
        if (archives.length) sepr();
        add("Comprimă…", () => compressDialog(sel));
        const quick = others.length === 1 ? others[0].name + (others[0].dir ? ".tar.bshk" : ".bshk") : (base(S.path) || "Arhivă") + ".tar.bshk";
        add("Comprimă în „" + quick + "”", () => runJob({ action: others.length > 1 ? "pack_one" : "pack", paths: others.map((s) => s.path), name: quick },
          "Comprimare", others.map((s) => s.name)));
      }
      sepr();
      if (one) add("Arată în " + finder(), () => local("/api/local/reveal", { json: { path: one.path } }).catch(() => {}));
      add("Informații", () => { side(); $("d-side").classList.add("flash"); setTimeout(() => $("d-side").classList.remove("flash"), 500); });
    } else {
      add("Selectează tot", () => { S.rows.forEach((it) => S.sel.add(it.path)); paintSel(); side(); });
      add("Reîncarcă", () => open(S.path, false));
    }
    const m = el("div", { class: "ctx", role: "menu" }, items);
    document.body.append(m);
    const r = m.getBoundingClientRect();
    m.style.left = Math.min(x, innerWidth - r.width - 6) + "px";
    m.style.top = Math.min(y, innerHeight - r.height - 6) + "px";
    setTimeout(() => document.addEventListener("mousedown", outside, true), 0);
  }
  function outside(e) { if (!e.target.closest(".ctx")) closeMenu(); }
  function closeMenu() { document.querySelectorAll(".ctx").forEach((m) => m.remove()); document.removeEventListener("mousedown", outside, true); }

  /* ---------------------------------------------------------------- operații, cu fereastra de progres */
  async function runJob(req, title, names) {
    const bar = el("i", {}), file = el("div", { class: "pfile" }), phase = el("div", { class: "pphase" }), clock = el("span", {});
    const box = el("div", { class: "dlg", role: "dialog", "aria-modal": "true", "aria-label": title },
      el("h3", {}, title), file, phase, el("div", { class: "pbar" }, bar), el("div", { class: "meta" }, clock));
    const modal = el("div", { class: "modal" }, box);
    document.body.append(modal);
    const t0 = performance.now();
    const timer = setInterval(() => { clock.textContent = "timp: " + secs((performance.now() - t0) / 1000); }, 200);
    file.textContent = names.length === 1 ? names[0] : names.length + " obiecte" + (req.action === "pack_one" ? " → o singură arhivă" : "");
    phase.textContent = "Pornesc…";
    bar.classList.add("busy");
    let res;
    try {
      const r = await local("/api/local/run", { json: Object.assign({ objective: "echilibrat" }, req) });
      for (let delay = 120; ; delay = Math.min(delay * 1.2, 600)) {
        const j = await api("/api/jobs/" + r.job_id);
        if (j.status === "done") { res = j.result; break; }
        if (j.status === "error") throw new Error(j.error || "Operația a eșuat");
        if (j.progress) {
          const p = j.progress;
          if (p.n > 1) { file.textContent = p.name + "  (" + (p.i + 1) + " din " + p.n + ")"; bar.classList.remove("busy"); bar.style.width = (100 * p.i / p.n) + "%"; }
          else if (p.name) file.textContent = p.name;
          phase.textContent = p.text;
        }
        await new Promise((ok) => setTimeout(ok, delay));
      }
    } catch (e) { res = { items: [{ ok: false, line: e.message }], failed: 1 }; }
    clearInterval(timer);
    bar.classList.remove("busy"); bar.style.width = "100%";
    const ok = res.items.filter((x) => x.ok).length;
    const needPass = res.items.some((x) => !x.ok && /parol|HMAC|autentic/i.test(x.line));
    const out = res.items.find((x) => x.out);
    const pw = passwordInput("parola arhivei");
    const retry = needPass ? el("div", { class: "note" }, el("p", {}, "Arhiva are parolă. Scrie-o și încearcă din nou:"), pw.box,
      el("button", { class: "pri", type: "button", onclick: () => { close(); runJob(Object.assign({}, req, { password: pw.inp.value || null }), title, names); } }, "Încearcă din nou")) : null;
    box.replaceChildren(...[el("h3", {}, (res.failed ? "⚠ " : "✓ ") + title + (res.failed ? ": " + ok + " din " + res.items.length + " reușite" : ": gata")),
      el("ul", { class: "plist" }, res.items.map((x) => el("li", { class: x.ok ? "ok" : "bad" }, x.line))),
      retry, el("div", { class: "meta" }, "timp: " + secs((performance.now() - t0) / 1000)),
      el("div", { class: "acts end" },
        out ? el("button", { class: "ghost", onclick: () => local("/api/local/reveal", { json: { path: out.out } }).catch(() => {}) }, "Arată în " + finder()) : null,
        el("button", { class: "pri", onclick: close }, "Închide"))].filter(Boolean));
    (needPass ? pw.inp : box.querySelector(".acts button.pri")).focus();
    function close() { modal.remove(); document.removeEventListener("keydown", esc); $("d-files").focus(); }
    function esc(e) { if (e.key === "Escape" || (e.key === "Enter" && !needPass)) { e.preventDefault(); close(); } }
    document.addEventListener("keydown", esc);
    const outs = res.items.filter((x) => x.out).map((x) => x.out);
    if (S.path && !S.arch && req.action !== "test") {
      await open(S.path, false);
      outs.forEach((p) => S.sel.add(p));
      S.cursor = S.rows.findIndex((it) => S.sel.has(it.path));
      paintSel(); side();
    }
  }
  function animate() {
    const it = selected().find((x) => !x.dir);
    if (!it) return status("Selectează un fișier pentru animație.", true);
    BitsTab.fromLocal((order, limit) => local("/api/local/trace" + q(it.path) + "&order=" + order + "&limit=" + limit), it.name);
  }

  /* ---------------------------------------------------------------- tastatura si bara de unelte */
  $("d-files").addEventListener("keydown", (e) => {
    const n = S.rows.length;
    if (e.key === "Backspace" || (e.key === "ArrowUp" && e.altKey)) { e.preventDefault(); return upLevel(); }
    if (!n) return;
    const move = (to) => {
      e.preventDefault();
      to = Math.max(0, Math.min(n - 1, to));
      if (e.shiftKey) {
        if (S.anchor < 0) S.anchor = Math.max(0, S.cursor);
        S.sel.clear();
        for (let k = Math.min(S.anchor, to); k <= Math.max(S.anchor, to); k++) S.sel.add(S.rows[k].path);
      } else { S.sel.clear(); S.sel.add(S.rows[to].path); S.anchor = to; }
      S.cursor = to; paintSel(); side();
      $("d-rows").children[to].scrollIntoView({ block: "nearest" });
    };
    if (e.key === "ArrowDown") move(S.cursor + 1);
    else if (e.key === "ArrowUp") move(S.cursor < 0 ? 0 : S.cursor - 1);
    else if (e.key === "Home") move(0);
    else if (e.key === "End") move(n - 1);
    else if (e.key === "Enter" && S.cursor >= 0) { e.preventDefault(); selected().length > 1 ? (S.arch ? extractDialog({ arch: S.arch, entries: selected().map((x) => x.path) }) : compressDialog(selected())) : activate(S.rows[S.cursor]); }
    else if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "a") { e.preventDefault(); S.rows.forEach((it) => S.sel.add(it.path)); paintSel(); side(); }
    else if (e.key === "ContextMenu" || (e.shiftKey && e.key === "F10")) {
      e.preventDefault();
      const tr = $("d-rows").children[Math.max(0, S.cursor)];
      const r = tr ? tr.getBoundingClientRect() : { left: 100, bottom: 100 };
      menu(r.left + 40, r.bottom);
    }
  });
  $("d-files").addEventListener("contextmenu", (e) => { if (!e.target.closest("tr")) { e.preventDefault(); S.sel.clear(); paintSel(); menu(e.clientX, e.clientY); } });
  $("d-files").addEventListener("mousedown", (e) => { if (!e.target.closest("tr") && !e.target.closest("th") && e.button === 0) { S.sel.clear(); paintSel(); side(); } });
  document.querySelectorAll("#v-desk th.sort").forEach((th) => th.addEventListener("click", () => {
    S.dir = S.sort === th.dataset.sort ? -S.dir : 1; S.sort = th.dataset.sort; draw();
  }));
  $("d-pack").addEventListener("click", () => compressDialog(selected()));
  $("d-unpack").addEventListener("click", () => S.arch ? extractDialog({ arch: S.arch, entries: selected().map((x) => x.path) })
    : extractDialog({ archives: selected() }));
  $("d-view").addEventListener("click", () => {
    const a = selected().find(isArchive);
    if (a) openArchive(a); else status("Selectează o arhivă .bshk ca să vezi ce conține.", true);
  });
  $("d-test").addEventListener("click", () => {
    if (S.arch) return runJob({ action: "test", paths: [S.arch.path], password: S.arch.password }, "Verificarea arhivei", [S.arch.name]);
    const a = selected().filter(isArchive);
    if (!a.length) return status("Selectează una sau mai multe arhive .bshk.", true);
    runJob({ action: "test", paths: a.map((x) => x.path) }, "Verificarea arhivelor", a.map((x) => x.name));
  });
  $("d-info").addEventListener("click", () => { side(); $("d-side").classList.add("flash"); setTimeout(() => $("d-side").classList.remove("flash"), 500); });
  $("d-help").addEventListener("click", helpDialog);
  $("d-up").addEventListener("click", upLevel);
  $("d-back").addEventListener("click", () => { if (S.arch) return closeArchive(); if (S.history.length) open(S.history.pop(), false); });
  $("d-refresh").addEventListener("click", () => (S.arch ? openArchive({ path: S.arch.path, name: S.arch.name }, S.arch.password) : open(S.path, false)));
  $("d-edit").addEventListener("click", () => {
    const inp = $("d-path"), on = inp.hidden;
    inp.hidden = !on; $("d-crumbs").hidden = on;
    if (on) { inp.value = S.arch ? S.arch.dir : S.path; inp.focus(); inp.select(); }
  });
  $("d-path").addEventListener("keydown", (e) => {
    if (e.key === "Enter") { open($("d-path").value.trim()); $("d-path").hidden = true; $("d-crumbs").hidden = false; }
    if (e.key === "Escape") { $("d-path").hidden = true; $("d-crumbs").hidden = false; }
  });
  $("d-path").addEventListener("blur", () => { $("d-path").hidden = true; $("d-crumbs").hidden = false; });
  document.addEventListener("keydown", (e) => {                       // scurtaturi ca in WinRAR: Alt+A comprima, Alt+E extrage
    if ($("v-desk").hidden || document.querySelector(".modal") || !e.altKey) return;
    if (e.code === "KeyA") { e.preventDefault(); $("d-pack").click(); }
    else if (e.code === "KeyE") { e.preventDefault(); $("d-unpack").click(); }
  });

  /* fisiere trase din Finder/Explorer peste fereastra sau deschise cu aplicatia (caile complete) */
  window.BitShrinkDesk = {
    open(paths) {                                                   // din Finder, cu aplicatia deja deschisa
      if (!paths || !paths.length) return;
      $("tab-desk").click();
      this.dropped(paths);
    },
    dropped(paths) {
      if (!paths || !paths.length || $("v-desk").hidden) return;   // in celelalte tab-uri, tragerea are rostul ei
      const items = paths.map((p) => ({ path: p, name: base(p), dir: false, archive: /\.bshk$/i.test(p) }));
      const archives = items.filter((x) => x.archive), others = items.filter((x) => !x.archive);
      if (others.length) compressDialog(others);
      else if (archives.length === 1) openArchive(archives[0]);
      else if (archives.length) extractDialog({ archives });
    },
  };
  const deskOn = () => !$("v-desk").hidden && !document.querySelector(".modal");
  document.addEventListener("dragover", (e) => { if (deskOn()) { e.preventDefault(); e.dataTransfer.dropEffect = "copy"; $("d-files").classList.add("over"); } });
  document.addEventListener("dragleave", (e) => { if (!e.relatedTarget) $("d-files").classList.remove("over"); });
  document.addEventListener("drop", async (e) => {
    $("d-files").classList.remove("over");
    if (!deskOn() || !e.dataTransfer || !e.dataTransfer.files.length) return;
    e.preventDefault();
    const files = e.dataTransfer.files, names = [...files].map((f) => f.name);
    try {
      const wv = window.chrome && window.chrome.webview;            // Windows (WebView2): caile vin cu mesajul acesta
      if (wv && wv.postMessageWithAdditionalObjects) wv.postMessageWithAdditionalObjects("FilesDropped", files);
      const r = await local("/api/local/dropped", { json: { names } });
      if (r.paths.length) window.BitShrinkDesk.dropped(r.paths);
      else status("Tragerea nu a adus căi de fișiere; folosește butoanele de sus.", true);
    } catch (err) { status(err.message, true); }
  });

  /* ---------------------------------------------------------------- pornire */
  document.body.classList.add("desktop");
  $("tab-desk").hidden = false;
  $("tab-desk").click();
  const more = $("tab-more");                                       // partea tehnica, ascunsa sub „Mai mult”
  more.hidden = false;
  more.addEventListener("click", () => {
    const on = !document.body.classList.contains("show-more");
    document.body.classList.toggle("show-more", on);
    more.setAttribute("aria-expanded", on);
    more.textContent = on ? "Mai puțin ▴" : "Mai mult ▾";
  });
  $("tab-desk").addEventListener("click", () => { document.body.classList.remove("show-more"); more.setAttribute("aria-expanded", false); more.textContent = "Mai mult ▾"; });
  local("/api/local/places").then((r) => {
    S.home = r.home;
    $("d-places").replaceChildren(...r.places.map((p) => {
      const b = el("button", { class: "place", title: p.path }, icon(p.name === "Acasă" ? "place" : "folder", p.name === "Acasă" ? "home" : "folder"), p.name);
      b.addEventListener("click", () => open(p.path));
      return b;
    }));
    let start = r.home;
    try { start = localStorage.getItem("bs-last") || r.home; } catch (_) { /* fara stocare */ }
    open(start).then(() => { if (!S.path) open(r.home); });
    $("d-files").focus();
    let seen = false;
    try { seen = !!localStorage.getItem("bs-help"); } catch (_) { seen = true; }
    if (!seen) setTimeout(helpDialog, 400);                          // prima pornire: cei 3 pasi
  }).catch((e) => status(e.message, true));
})();
