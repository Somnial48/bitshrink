"use strict";
/* Web Worker-ul site-ului: gazduieste libbitshrink compilata in WebAssembly (bitshrink-wasm.js / .wasm)
 * si raspunde la cererile /api/... ale paginii exact ca serverul local al aplicatiei desktop.
 * Fisierele raman in memoria acestui tab; nu se trimite nimic in retea. */
importScripts("bitshrink-wasm.js");

const ready = BitShrinkWasm().then((M) => { M._bsw_init(); return M; });

self.onmessage = async (e) => {
  const { id, method, path, query, ctype, body } = e.data;
  try {
    const M = await ready;
    const bytes = body ? new Uint8Array(body) : null;
    let ptr = 0;
    if (bytes && bytes.length) {
      ptr = M._malloc(bytes.length);
      if (!ptr) throw new Error("Memorie insuficientă în browser pentru acest fișier");
      M.HEAPU8.set(bytes, ptr);
    }
    const s = (v) => M.stringToNewUTF8(v || "");
    const a = [s(method), s(path), s(query), s(ctype)];
    const status = M._bsw_request(a[0], a[1], a[2], a[3], ptr, bytes ? bytes.length : 0);
    a.forEach((p) => M._free(p));
    if (ptr) M._free(ptr);
    const len = M._bsw_res_len(), bp = M._bsw_res_body();
    const out = len ? M.HEAPU8.slice(bp, bp + len).buffer : new ArrayBuffer(0);
    self.postMessage({ id, status, ctype: M.UTF8ToString(M._bsw_res_ctype()), disposition: M.UTF8ToString(M._bsw_res_disposition()), body: out }, [out]);
  } catch (err) {
    const msg = new TextEncoder().encode(JSON.stringify({ detail: String(err && err.message || err) })).buffer;
    self.postMessage({ id, status: 500, ctype: "application/json", disposition: "", body: msg }, [msg]);
  }
};
