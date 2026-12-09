"use strict";
const $ = (id) => document.getElementById(id);
function el(tag, props, ...kids) {
  const n = document.createElement(tag);
  for (const [k, v] of Object.entries(props || {})) {
    if (k === "class") n.className = v;
    else if (k === "style") n.style.cssText = v;   // prin CSSOM: compatibil cu politica CSP
    else if (k.startsWith("on")) n.addEventListener(k.slice(2), v);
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
function secs(s) {
  if (s < 0.1) return "sub 0,1 s";
  if (s < 90) return s.toFixed(1).replace(".", ",") + " s";
  return Math.round(s / 60) + " min";
}
const speed = (v) => (v >= 100 ? Math.round(v) : v.toFixed(1)) + " MB/s";

async function api(url, opts) {
  const r = await fetch(url, opts);
  let body = null;
  try { body = await r.json(); } catch (_) { /* raspuns fara JSON */ }
  if (!r.ok) throw new Error((body && body.detail) || "Eroare de server (" + r.status + ")");
  return body;
}
async function waitJob(id) {
  for (let delay = 120; ; delay = Math.min(delay * 1.25, 800)) {        /* intrebari dese: rezultatul apare imediat */
    const j = await api("/api/jobs/" + id);
    if (j.status === "done") return j.result;
    if (j.status === "error") throw new Error(j.error || "Procesarea a eșuat");
    await new Promise((res) => setTimeout(res, delay));
  }
}
function upload(url, form, onProgress) {
  return new Promise((resolve, reject) => {
    const x = new XMLHttpRequest();
    x.open("POST", url);
    x.responseType = "json";
    x.upload.onprogress = (e) => { if (e.lengthComputable) onProgress(e.loaded / e.total); };
    x.onload = () => (x.status < 300 ? resolve(x.response) : reject(new Error((x.response && x.response.detail) || "Eroare " + x.status)));
    x.onerror = () => reject(new Error("Conexiune întreruptă"));
    x.send(form);
  });
}

/* rezultatele se pastreaza 5 minute pe server (sau in tab, la WebAssembly), apoi se sterg */
function expiry(seconds, jobId, link, again) {
  const end = Date.now() + (seconds || 300) * 1000;
  const note = el("p", { class: "hint expiry" });
  const tick = () => {
    if (!note.isConnected && Date.now() > end - (seconds || 300) * 1000 + 2000) { clearInterval(iv); return; }
    const left = Math.max(0, Math.round((end - Date.now()) / 1000));
    if (left > 0) { note.textContent = "Fișierul se păstrează încă " + Math.floor(left / 60) + ":" + String(left % 60).padStart(2, "0") + " min; după 5 minute se șterge."; return; }
    clearInterval(iv);
    doneJobs.delete(jobId); refreshBundle();
    link.replaceWith(again ? el("button", { class: "btn pri", onclick: again }, "Comprimă din nou") : el("span", { class: "meta" }, "Expirat"));
    note.textContent = "Au trecut 5 minute: fișierul a fost șters." + (again ? " Apasă „Comprimă din nou” ca să-l obții iar." : " Încarcă din nou arhiva.");
  };
  const iv = setInterval(tick, 1000);
  tick();
  return note;
}

const doneJobs = new Set();
const cards = [];
function refreshBundle() {
  const a = $("bundle");
  a.hidden = doneJobs.size < 2;
  a.href = "/api/bundle?jobs=" + [...doneJobs].join(",");
  $("all").hidden = cards.filter((c) => c.ready && !c.jobDone).length < 2;
}

class FileCard {
  constructor(file) {
    this.file = file;
    this.fidelity = "octeti";
    this.root = el("article", { class: "card" });
    $("cards").prepend(this.root);
    cards.push(this);
    this.start();
  }
  renderHead(extra) {
    const fo = this.file.bitshrinkFolder;                 /* folder: tar necomprimat facut de folder.js */
    return el("div", { class: "head" },
      el("div", { class: "name" }, fo ? el("span", { class: "pill folder" }, "Folder") : null, fo ? fo.name : this.file.name, extra || null),
      el("div", { class: "meta" }, fo ? size(fo.bytes) + " în " + fo.files + (fo.files === 1 ? " fișier" : " fișiere") + (fo.dirs ? ", " + fo.dirs + (fo.dirs === 1 ? " subfolder" : " subfoldere") : "") : size(this.file.size)));
  }
  say(text) { this.root.replaceChildren(this.renderHead(), el("div", { class: "status" }, text)); }
  fail(msg) { this.root.replaceChildren(this.renderHead(), el("div", { class: "err" }, msg)); this.ready = false; refreshBundle(); }
  async start() {
    try {
      this.say("Se încarcă...");
      const f = new FormData();
      f.append("file", this.file);
      f.append("objective", $("objective").value);
      f.append("fidelity", this.fidelity);
      const up = await upload("/api/uploads", f, (p) => this.say("Se încarcă: " + Math.round(p * 100) + "%"));
      this.uid = up.upload_id;
      await this.analyzed(up.job_id);
    } catch (e) { this.fail(e.message); }
  }
  async reanalyze() {
    try {
      this.ready = false;
      const f = new FormData();
      f.append("objective", $("objective").value);
      f.append("fidelity", this.fidelity);
      const r = await api("/api/uploads/" + this.uid + "/analyze", { method: "POST", body: f });
      await this.analyzed(r.job_id);
    } catch (e) { this.fail(e.message); }
  }
  async analyzed(jobId) {
    this.say("Se măsoară algoritmii pe conținutul fișierului...");
    this.a = await waitJob(jobId);
    this.fidelity = this.a.fidelity;
    this.sel = this.a.recommended ? JSON.stringify(this.a.recommended.config) : null;
    this.jobDone = false;
    this.ready = !!this.a.recommended;
    this.slot = null;                                     /* analiza noua: rezultatul vechi nu mai corespunde */
    this.draw();
    refreshBundle();
    if (this.ready && !$("manual").checked) this.compress();     // modul simplu: fara niciun clic in plus
  }
  draw() {
    const a = this.a, p = a.profile;
    const rows = a.ranking.filter((r) => !r.error);
    const max = Math.max(100, ...rows.map((r) => r.percent));
    const rec = a.recommended && JSON.stringify(a.recommended.config);
    const tbody = el("tbody", {}, rows.map((r) => {
      const key = JSON.stringify(r.config);
      return el("tr", { class: key === this.sel ? "sel" : "", onclick: () => this.choose(key) },
        el("td", {}, el("input", { type: "radio", name: "s" + this.uid, checked: key === this.sel, "aria-label": "Alege " + r.label }), " ", r.label, key === rec ? el("span", { class: "pill" }, "recomandat") : null),
        el("td", { class: "num" }, size(r.est_bytes)),
        el("td", { class: "num" }, r.percent.toFixed(1).replace(".", ",") + "%"),
        el("td", { class: "meter" }, el("i", { style: "width:" + Math.max(2, Math.min(100, (r.percent / max) * 100)) + "%" })),
        el("td", { class: "num" }, speed(r.comp_mbs)),
        el("td", { class: "num" }, secs(r.est_comp_s)));
    }));
    const parts = [
      this.renderHead(el("span", { class: "pill" }, p.label)),
      el("p", { class: "reason" }, a.reason),
      a.notes.map((n) => el("div", { class: "note" }, n)),
      a.exact ? null : el("div", { class: "note" }, "Fișier mare: dimensiunile și timpii sunt estimați pe eșantioane."),
      a.ranking.filter((r) => r.error).map((r) => el("div", { class: "note" }, r.label + ": " + r.error)),
      el("div", { class: "tbl" }, el("table", {},
        el("thead", {}, el("tr", {}, el("th", {}, "Metodă"), el("th", { class: "num" }, a.exact ? "Arhivă" : "Arhivă (est.)"), el("th", { class: "num" }, "% din fișier"), el("th", { class: "meter" }), el("th", { class: "num" }, "Viteză"), el("th", { class: "num" }, "Timp"))),
        tbody)),
    ];
    const acts = el("div", { class: "acts" });
    if (p.media_kind) {
      const sel = el("select", { onchange: (e) => { this.fidelity = e.target.value; this.reanalyze(); } },
        el("option", { value: "octeti", selected: this.fidelity === "octeti" }, "Fișier identic, octet cu octet"),
        el("option", { value: "pixeli", selected: this.fidelity === "pixeli" }, "Doar pixeli identici"));
      acts.append(el("label", {}, "Restaurare", sel));
    }
    const chosen = rows.find((r) => JSON.stringify(r.config) === this.sel);
    const go = el("button", { class: "pri", onclick: () => this.compress(), disabled: this.busy || false }, chosen ? "Comprimă cu " + chosen.label : "Comprimă");
    acts.prepend(go);
    this.go = go;
    parts.push(acts);
    if (a.pixel_hint && a.pixel_hint.smaller) parts.push(el("div", { class: "note" }, "În modul „Doar pixeli identici”, " + a.pixel_hint.label + " ar ajunge la ~" + String(a.pixel_hint.percent).replace(".", ",") + "%, dar fișierul restaurat nu ar mai fi identic octet cu octet."));
    this.slot = this.slot || el("div", {});              /* rezultatul ramane cand se alege alta metoda */
    const flat = parts.flat().filter(Boolean);
    if ($("manual").checked || !this.ready) this.root.replaceChildren(...flat, this.slot);
    else this.root.replaceChildren(flat[0], this.slot,
      el("details", { class: "more", open: this.open || false, ontoggle: (e) => { this.open = e.target.open; } },
        el("summary", {}, "Vezi măsurătorile sau alege altă metodă"), ...flat.slice(1)));
  }
  choose(key) {
    if (this.busy || key === this.sel) return;
    this.sel = key;
    this.draw();
    if (!$("manual").checked) this.compress();            /* modul simplu: metoda aleasa se aplica imediat */
  }
  async compress() {
    if (!this.sel || this.busy) return;
    this.busy = true;
    this.go.disabled = true;
    const label = (this.a.ranking.find((r) => JSON.stringify(r.config) === this.sel) || {}).label || "";
    this.slot.replaceChildren(el("div", { class: "status" }, "Se comprimă cu " + label + " și se verifică..."));
    try {
      const body = { config: JSON.parse(this.sel), fidelity: this.fidelity, password: $("password").value || null };
      const r = await api("/api/uploads/" + this.uid + "/compress", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) });
      const res = await waitJob(r.job_id);
      this.jobDone = true;
      if (this.lastJob) doneJobs.delete(this.lastJob);     /* „Descarcă tot”: doar ultima arhiva a fiecarui fisier */
      this.lastJob = r.job_id;
      doneJobs.add(r.job_id);
      const link = el("a", { class: "btn pri", href: "/api/jobs/" + r.job_id + "/download", download: res.filename }, "Descarcă");
      const stored = /^Stocare/.test(res.label) && !res.kept_size && res.archive_bytes > res.original_bytes;
      this.slot.replaceChildren(el("div", { class: "done" },
        el("span", { class: "big" }, size(res.archive_bytes)),
        el("span", { class: "meta" }, res.percent.toFixed(1).replace(".", ",") + (this.file.bitshrinkFolder ? "% din folder, " : "% din fișier, ") + res.label + ", verificat" + (res.protected ? ", protejat cu parolă" : "")),
        link,
        res.kept_size ? el("p", { class: "hint" }, res.note || "Metoda aleasă ar fi mărit fișierul; arhiva păstrează dimensiunea originală.") : null,
        stored ? el("p", { class: "hint" }, "Stocarea copiază fișierul neschimbat; în plus sunt doar numele și eticheta SHA-256 (" + (res.archive_bytes - res.original_bytes) + " octeți).") : null,
        expiry(res.expires_s, r.job_id, link, () => this.compress())));
      refreshBundle();
    } catch (e) {
      this.slot.replaceChildren(el("div", { class: "err" }, e.message));
    } finally { this.busy = false; this.draw(); }
  }
}

async function restore(file) {
  const card = el("article", { class: "card" });
  $("cards").prepend(card);
  const head = el("div", { class: "head" }, el("div", { class: "name" }, file.name), el("div", { class: "meta" }, size(file.size)));
  const say = (t) => card.replaceChildren(head, el("div", { class: "status" }, t));
  try {
    say("Se încarcă...");
    const f = new FormData();
    f.append("file", file);
    if ($("password").value) f.append("password", $("password").value);
    const up = await upload("/api/decompress", f, () => {});
    say("Se restaurează și se verifică...");
    const res = await waitJob(up.job_id);
    const link = el("a", { class: "btn pri", href: "/api/jobs/" + up.job_id + "/download", download: res.filename }, "Descarcă " + res.filename);
    card.replaceChildren(head, el("div", { class: "done" },
      el("span", { class: "big" }, size(res.bytes)),
      el("span", { class: "meta" }, "verificat, " + res.algo + (res.chain.length ? " după " + res.chain.join(" → ") : "") + (res.fidelity === "pixeli" ? ", pixeli identici" : ", octeți identici")),
      link, expiry(res.expires_s, up.job_id, link, null),
      /\.tar$/i.test(res.filename) ? el("p", { class: "hint" }, "Este un folder împachetat ca .tar (necomprimat): se deschide cu dublu-clic în Finder sau Explorer. " +
        "Aplicația BitShrink de pe calculator (Arhivator, clic dreapta pe arhivă) restaurează direct folderul.") : null));
  } catch (e) { card.replaceChildren(head, el("div", { class: "err" }, e.message)); }
}

function wireDrop(id, input, handler, onFolder) {
  const d = $(id);
  const take = (list) => [...list].forEach(handler);
  input.addEventListener("change", () => { take(input.files); input.value = ""; });
  d.addEventListener("keydown", (e) => { if (e.key === "Enter" || e.key === " ") { e.preventDefault(); input.click(); } });
  for (const t of ["dragenter", "dragover"]) d.addEventListener(t, (e) => { e.preventDefault(); d.classList.add("over"); });
  for (const t of ["dragleave", "drop"]) d.addEventListener(t, (e) => { e.preventDefault(); d.classList.remove("over"); });
  d.addEventListener("drop", async (e) => {
    if (!window.BitFolder) return take(e.dataTransfer.files);
    try {
      const got = await BitFolder.fromDrop(e.dataTransfer);  /* folderele trase: citite recursiv, cu subfoldere */
      take(got.files);
      got.folders.forEach(onFolder);
    } catch (err) { take(e.dataTransfer.files); }
  });
}
function folderCard(folder) {
  try { new FileCard(BitFolder.tar(folder)); } catch (e) {
    const card = el("article", { class: "card" }, el("div", { class: "head" }, el("div", { class: "name" }, folder.name)), el("div", { class: "err" }, e.message));
    $("cards").prepend(card);
  }
}
wireDrop("drop", $("files"), (f) => (/\.bshk$/i.test(f.name) ? restore(f) : new FileCard(f)), folderCard);
/* aplicatia Android: fisierele trimise din alte aplicatii („Trimite catre BitShrink”) sau o arhiva .bshk deschisa */
window.BitShrinkPrimite = () => {
  if (!window.BitShrinkAndroid) return;
  let lista = [];
  try { lista = JSON.parse(window.BitShrinkAndroid.primite() || "[]"); } catch (_) { return; }
  for (const f of lista) {
    const bin = atob(f.b64), u = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i);
    const file = new File([u], f.name);
    /\.bshk$/i.test(f.name) ? restore(file) : new FileCard(file);
  }
};
if (window.BitShrinkAndroid) window.BitShrinkPrimite();
if (window.BitFolder && BitFolder.supported() && !window.BitShrinkAndroid) {   /* Android: WebView nu poate alege foldere */
  $("pick-folder").addEventListener("click", () => $("folder-in").click());
  $("folder-in").addEventListener("change", () => {
    const got = BitFolder.fromPicker($("folder-in").files);
    got.folders.forEach(folderCard);
    got.files.forEach((f) => new FileCard(f));
    $("folder-in").value = "";
  });
} else $("pick-folder").closest(".drop-alt").hidden = true;
async function shell(on) {
  $("shell-on").disabled = $("shell-off").disabled = true;
  try {
    const r = await api("/api/integrare", { method: "POST", headers: { "Content-Type": "application/json", "X-BitShrink": "1" }, body: JSON.stringify({ on }) });
    $("shell-text").textContent = r.message;
  } catch (e) { $("shell-text").textContent = e.message; }
  $("shell-on").disabled = $("shell-off").disabled = false;
}
$("shell-on").addEventListener("click", () => shell(true));
$("shell-off").addEventListener("click", () => shell(false));
$("objective").addEventListener("change", () => cards.filter((c) => c.ready && !c.busy).forEach((c) => c.reanalyze()));
/* „Aleg eu metoda”: tabelul apare/dispare imediat pe cardurile deja analizate */
$("manual").addEventListener("change", () => cards.filter((c) => c.a).forEach((c) => {
  c.draw();
  if (!$("manual").checked && c.ready && !c.jobDone && !c.busy) c.compress();   /* modul simplu: comprima ce a ramas */
}));
$("all").addEventListener("click", () => cards.filter((c) => c.ready && !c.jobDone).forEach((c) => c.compress()));
document.querySelectorAll("button.tab").forEach((t) => t.addEventListener("click", () => {
  document.querySelectorAll("button.tab").forEach((x) => { x.classList.toggle("on", x === t); x.setAttribute("aria-selected", x === t); });
  document.querySelectorAll(".view").forEach((v) => { v.hidden = v.id !== t.dataset.view; });
}));
api("/api/catalog").then((c) => {
  $("catalog").replaceChildren(...c.algorithms.map((a) => el("div", { class: "card" + (a.key === "sca" ? " own" : "") },
    el("h3", {}, a.name, el("span", { class: "pill" }, a.family), a.key === "sca" ? el("span", { class: "pill own" }, "algoritmul echipei") : null),
    el("p", {}, a.description),
    window.BitExplain && BitExplain.has(a.key) ? el("button", { class: "sm pri ex-open", type: "button", onclick: () => BitExplain.open(a.key, $("explain"), a) }, "▶ Vezi cum lucrează") : null)));
  if (window.BitExplain) BitExplain.types($("tipuri"), $("explain"), (k) => c.algorithms.find((a) => a.key === k));
  if (c.site) $("about").hidden = false;
  if (c.desktop) {
    $("shell").hidden = false;
    if (!c.shell_menu) { $("shell-on").hidden = $("shell-off").hidden = true; $("shell-text").textContent = c.shell_note; }
  }
  if (c.native_stale || !c.native) {
    $("catalog").prepend(el("div", { class: "note wide" }, c.native
      ? "Nucleul C este mai vechi decât sursa: rulați „python3 scripts/build_native.py” ca să apară și algoritmul SCA."
      : "Nucleul C nu este compilat: rulează doar algoritmii de bază. Rulați „python3 scripts/build_native.py”."));
  }
}).catch(() => {});
