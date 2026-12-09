"use strict";
/* Primul script al paginii BitShrink de pe site: interfata aplicatiei ruleaza neschimbata, iar cererile ei
 * /api/... (fetch, XMLHttpRequest, descarcari) merg la libbitshrink compilata in WebAssembly, intr-un
 * Web Worker, nu la un server. Comprimarea si restaurarea se fac in acest tab; fisierul nu pleaca nicaieri. */
(() => {
  const worker = new Worker("bitshrink-worker.js");
  const pending = new Map();
  let seq = 0;
  worker.onmessage = (e) => { const p = pending.get(e.data.id); if (p) { pending.delete(e.data.id); p(e.data); } };
  worker.onerror = () => { for (const p of pending.values()) p({ status: 500, ctype: "application/json", body: new TextEncoder().encode('{"detail":"Modulul WebAssembly nu a putut porni"}').buffer }); pending.clear(); };

  const isApi = (u) => u.origin === location.origin && u.pathname.startsWith("/api/");
  async function call(url, method, body, ctype) {
    let buf = null;
    if (body instanceof FormData) {                       /* acelasi corp multipart pe care l-ar trimite browserul */
      const r = new Response(body);
      ctype = r.headers.get("content-type");
      buf = await r.arrayBuffer();
    } else if (typeof body === "string") { buf = new TextEncoder().encode(body).buffer; }
    else if (body instanceof ArrayBuffer) buf = body;
    const id = ++seq;
    const res = await new Promise((ok) => {
      pending.set(id, ok);
      worker.postMessage({ id, method: method || "GET", path: url.pathname, query: url.search.slice(1), ctype: ctype || "", body: buf }, buf ? [buf] : []);
    });
    const headers = { "Content-Type": res.ctype || "application/octet-stream" };
    if (res.disposition) headers["Content-Disposition"] = res.disposition;
    return new Response(res.body, { status: res.status, headers });
  }
  function headerOf(h, name) {
    if (!h) return "";
    if (h instanceof Headers) return h.get(name) || "";
    for (const k of Object.keys(h)) if (k.toLowerCase() === name.toLowerCase()) return h[k];
    return "";
  }

  /* ---------------- fetch */
  const realFetch = window.fetch.bind(window);
  window.fetch = (input, opts) => {
    const u = new URL(typeof input === "string" ? input : input.url, location.href);
    if (!isApi(u)) return realFetch(input, opts);
    opts = opts || {};
    return call(u, opts.method, opts.body, headerOf(opts.headers, "Content-Type"));
  };

  /* ---------------- XMLHttpRequest (incarcarile din app.js si lab.js) */
  const RealXHR = window.XMLHttpRequest;
  class ShimXHR {
    constructor() { this._real = null; this.upload = {}; this.status = 0; this.response = null; this.responseType = ""; this.readyState = 0; }
    open(method, url) {
      const u = new URL(url, location.href);
      if (!isApi(u)) { this._real = new RealXHR(); this._real.open(method, url); return; }
      this._method = method; this._url = u; this.readyState = 1;
    }
    setRequestHeader(k, v) { if (this._real) this._real.setRequestHeader(k, v); else (this._h = this._h || {})[k] = v; }
    send(body) {
      if (this._real) {
        const r = this._real;
        r.responseType = this.responseType;
        r.upload.onprogress = this.upload.onprogress;
        r.onload = () => { this.status = r.status; this.response = r.response; this.onload && this.onload(); };
        r.onerror = () => this.onerror && this.onerror();
        return r.send(body);
      }
      if (this.upload.onprogress) this.upload.onprogress({ lengthComputable: true, loaded: 1, total: 1 });
      call(this._url, this._method, body, this._h && headerOf(this._h, "Content-Type")).then(async (res) => {
        this.status = res.status;
        this.readyState = 4;
        const text = await res.text();
        try { this.response = this.responseType === "json" ? JSON.parse(text) : text; } catch (_) { this.response = null; }
        this.onload && this.onload();
      }).catch(() => this.onerror && this.onerror());
    }
  }
  window.XMLHttpRequest = ShimXHR;

  /* ---------------- descarcari: legaturile /api/... devin fisiere salvate din memorie */
  document.addEventListener("click", async (e) => {
    const a = e.target.closest && e.target.closest("a[href]");
    if (!a) return;
    const u = new URL(a.getAttribute("href"), location.href);
    if (!isApi(u)) return;
    e.preventDefault();
    const res = await call(u, "GET");
    if (!res.ok) { alert("Rezultatul nu mai este disponibil."); return; }
    const cd = res.headers.get("Content-Disposition") || "";
    let name = a.getAttribute("download") || "rezultat";
    const m = /filename\*=UTF-8''([^;]+)/.exec(cd) || /filename="([^"]+)"/.exec(cd);
    if (m) { try { name = decodeURIComponent(m[1]); } catch (_) { name = m[1]; } }
    const blob = await res.blob();
    if (window.BitShrinkAndroid) {                    /* aplicatia Android: fisierul se salveaza prin sistem (unde alegi tu) */
      const fr = new FileReader();
      fr.onload = () => window.BitShrinkAndroid.salveaza(name, String(fr.result).split(",", 2)[1] || "");
      fr.readAsDataURL(blob);
      return;
    }
    const url = URL.createObjectURL(blob);
    const tmp = document.createElement("a");
    tmp.href = url; tmp.download = name;
    document.body.append(tmp); tmp.click(); tmp.remove();
    setTimeout(() => URL.revokeObjectURL(url), 60000);
  }, true);
})();
