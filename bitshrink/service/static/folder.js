"use strict";
/* Foldere in pagina (tab-ul „Fișiere”, site-ul, versiunea WebAssembly): folderul tras in pagina sau ales cu
 * butonul devine un singur fisier tar NECOMPRIMAT, exact in formatul pe care il scriu bitshrink/quick.py si
 * native/lib/bs_quick.c (PAX, antet global cu comentariul „BitShrink folder”, intai subfolderele, apoi fisierele,
 * apoi continutul subfolderelor). Comprimarea o face apoi algoritmul ales, ca pentru orice fisier, iar arhiva
 * <folder>.tar.bshk se restaureaza ca folder de arhivator (clic dreapta, aplicatia de calculator) sau ca .tar.
 * Continutul fisierelor nu este citit in memorie: tar-ul este un Blob compus din antete si fisierele originale.
 *   BitFolder.fromDrop(dataTransfer) -> Promise<{files: File[], folders: [{name, entries}]}>
 *   BitFolder.fromPicker(fileList)  -> {files, folders}        (input cu atributul webkitdirectory)
 *   BitFolder.tar(folder)           -> File „nume.tar”, cu .bitshrinkFolder = {name, files, dirs, bytes} */
(() => {
  const MARK = "BitShrink folder", MAX = 2 * 1024 ** 3;
  const enc = new TextEncoder();

  /* ---------------------------------------------------------------- tar (aceleasi octeti ca tar_header din C) */
  function octal(h, off, width, v) {                         /* snprintf("%0*llo", width-1): cifre + NUL */
    const s = Math.floor(v).toString(8).padStart(width - 1, "0");
    for (let i = 0; i < width - 1; i++) h[off + i] = s.charCodeAt(i);
    h[off + width - 1] = 0;
  }
  function header(nameBytes, type, size, mtime) {
    const h = new Uint8Array(512);
    h.set(nameBytes.subarray(0, 100), 0);
    octal(h, 100, 8, type === "5" ? 0o755 : 0o644);
    octal(h, 108, 8, 0); octal(h, 116, 8, 0);
    octal(h, 124, 12, size); octal(h, 136, 12, mtime);
    h.fill(32, 148, 156);
    h[156] = type.charCodeAt(0);
    h.set(enc.encode("ustar\0" + "00"), 257);
    let sum = 0;
    for (let i = 0; i < 512; i++) sum += h[i];
    const cs = sum.toString(8).padStart(6, "0");
    for (let i = 0; i < 6; i++) h[148 + i] = cs.charCodeAt(i);
    h[154] = 0; h[155] = 32;
    return h;
  }
  const pad = (n) => new Uint8Array((512 - (n % 512)) % 512);
  function paxRecord(key, val) {                             /* „<lungime> cheie=valoare\n”, lungimea se include pe sine */
    const base = enc.encode(key).length + enc.encode(val).length + 3;
    let len = base;
    for (;;) { const d = String(len).length; if (base + d === len) break; len = base + d; }
    return enc.encode(`${len} ${key}=${val}\n`);
  }
  function paxBlock(type, rec) {
    return [header(enc.encode(type === "g" ? "pax_global_header" : "././@PaxHeader"), type, rec.length, 0), rec, pad(rec.length)];
  }
  function entry(parts, arc, type, size, mtime) {
    const nb = enc.encode(arc);
    if (nb.length > 99 || nb.some((b) => b >= 0x80)) parts.push(...paxBlock("x", paxRecord("path", arc)));
    parts.push(header(nb, type, size, mtime));
  }

  /* folder = {name, entries: [{path: "a/b.txt", file: File} | {path: "a/sub", dir: true}]} (cai relative la folder) */
  function tar(folder) {
    const root = { dirs: new Map(), files: [] };
    const node = (segs) => { let n = root; for (const s of segs) { if (!n.dirs.has(s)) n.dirs.set(s, { dirs: new Map(), files: [], mtime: 0 }); n = n.dirs.get(s); } return n; };
    let bytes = 0, nfiles = 0, ndirs = 0;
    for (const e of folder.entries) {
      const segs = e.path.split("/").filter((s) => s && s !== "." && s !== "..");
      if (!segs.length) continue;
      if (e.dir) { node(segs); continue; }
      const n = node(segs.slice(0, -1));
      n.files.push({ name: segs[segs.length - 1], file: e.file });
      bytes += e.file.size;
      if (bytes > MAX) throw new Error("Folderul depășește 2 GB; comprimați-l pe bucăți.");
    }
    const parts = [...paxBlock("g", paxRecord("comment", MARK))];
    const mt = (f) => Math.floor((f.lastModified || Date.now()) / 1000);
    const latest = (n) => Math.max(0, ...n.files.map((f) => mt(f.file)), ...[...n.dirs.values()].map(latest));
    const cmp = (a, b) => { const x = enc.encode(a), y = enc.encode(b); for (let i = 0; i < Math.min(x.length, y.length); i++) if (x[i] !== y[i]) return x[i] - y[i]; return x.length - y.length; };  /* ca strcmp */
    (function walk(n, arcbase) {                              /* ca walk() din bs_quick.c */
      const dnames = [...n.dirs.keys()].sort(cmp), files = n.files.slice().sort((a, b) => cmp(a.name, b.name));
      for (const d of dnames) { entry(parts, `${arcbase}/${d}/`, "5", 0, latest(n.dirs.get(d))); ndirs++; }
      for (const f of files) { entry(parts, `${arcbase}/${f.name}`, "0", f.file.size, mt(f.file)); parts.push(f.file, pad(f.file.size)); nfiles++; }
      for (const d of dnames) walk(n.dirs.get(d), `${arcbase}/${d}`);
    })(root, folder.name);
    parts.push(new Uint8Array(1024));
    const out = new File(parts, folder.name + ".tar", { type: "application/x-tar" });
    out.bitshrinkFolder = { name: folder.name, files: nfiles, dirs: ndirs, bytes };
    return out;
  }

  /* ---------------------------------------------------------------- colectarea: tragere si buton */
  const readAll = (reader) => new Promise((ok, bad) => {
    const out = [];
    const next = () => reader.readEntries((list) => { if (!list.length) ok(out); else { out.push(...list); next(); } }, bad);  /* vine in transe */
    next();
  });
  const fileOf = (fe) => new Promise((ok, bad) => fe.file(ok, bad));
  async function collect(dirEntry, prefix, entries) {
    for (const e of await readAll(dirEntry.createReader())) {
      const p = prefix ? prefix + "/" + e.name : e.name;
      if (e.isDirectory) { entries.push({ path: p, dir: true }); await collect(e, p, entries); }
      else if (e.isFile) entries.push({ path: p, file: await fileOf(e) });
    }
  }
  async function fromDrop(dt) {
    const out = { files: [], folders: [] };
    const items = [...(dt.items || [])].filter((it) => it.kind === "file");
    const roots = items.map((it) => (it.webkitGetAsEntry ? it.webkitGetAsEntry() : null));  /* trebuie citite sincron, inainte de primul await */
    const plain = [...(dt.files || [])];
    if (!roots.some((r) => r && r.isDirectory)) { out.files = plain; return out; }
    for (let i = 0; i < roots.length; i++) {
      const r = roots[i];
      if (r && r.isDirectory) { const entries = []; await collect(r, "", entries); out.folders.push({ name: r.name, entries }); }
      else if (r && r.isFile) out.files.push(await fileOf(r));
      else if (plain[i]) out.files.push(plain[i]);
    }
    return out;
  }
  function fromPicker(list) {
    const groups = new Map(), files = [];
    for (const f of list) {
      const rel = f.webkitRelativePath || "";
      const k = rel.indexOf("/");
      if (k < 0) { files.push(f); continue; }
      const top = rel.slice(0, k);
      if (!groups.has(top)) groups.set(top, []);
      groups.get(top).push({ path: rel.slice(k + 1), file: f });
    }
    return { files, folders: [...groups].map(([name, entries]) => ({ name, entries })) };
  }
  const supported = () => "webkitdirectory" in document.createElement("input");

  window.BitFolder = { tar, fromDrop, fromPicker, supported, MARK };
})();
