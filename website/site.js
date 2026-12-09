"use strict";
/* Site-ul de prezentare: leaga datele masurate (data.js) de vizualizarile din labview.js. */
(() => {
  const D = window.BITSHRINK_DATA, CFG = window.BITSHRINK_SITE || {};
  const $ = (id) => document.getElementById(id);
  const FAM = BitShrinkLab.families;
  const num = (v, d) => v.toFixed(d === undefined ? 1 : d).replace(".", ",");
  function el(tag, props, ...kids) {
    const n = document.createElement(tag);
    for (const [k, v] of Object.entries(props || {})) { if (k === "class") n.className = v; else if (k.startsWith("on") && typeof v === "function") n.addEventListener(k.slice(2), v); else if (v !== null && v !== undefined && v !== false) n.setAttribute(k, v); }
    for (const c of kids.flat()) if (c !== null && c !== undefined && c !== false) n.append(c);
    return n;
  }
  const ok = (s) => s.rows.filter((r) => !r.error && r.family !== "Referinta");
  const best = (s) => ok(s).reduce((a, b) => (b.bytes < a.bytes ? b : a));
  const row = (s, label) => s.rows.find((r) => r.label === label && !r.error);

  /* legaturi configurabile (config.js) */
  const inService = location.pathname.startsWith("/despre");
  const app = CFG.app || (inService ? "/" : "aplicatie/");        /* implicit: aplicatia WebAssembly de pe site */
  $("open-app").href = app;
  const links = [];
  if (CFG.repo) links.push(el("a", { href: CFG.repo }, "Codul sursă"));
  if (CFG.releases) links.push(el("a", { href: CFG.releases }, "Pachetele pentru Windows, macOS și Linux"));
  if (links.length) $("links").append(...links.flatMap((a, i) => (i ? [" · ", a] : [a])));

  /* erou: cursa pe logul de server */
  const heroSet = D.sets.find((s) => s.title.startsWith("Log")) || D.sets[0];
  $("hero-cap").textContent = heroSet.title.toLowerCase() + " · " + Math.round(heroSet.sample_bytes / 1024) + " KB · măsurat, nu simulat";
  BitShrinkLab.render(heroSet, $("hero-race"), { only: ["race"] });
  const scaWins = D.sets.filter((s) => best(s).key === "sca").length;
  const hb = best(heroSet);
  const verified = D.sets.reduce((n, s) => n + s.rows.filter((r) => r.verified).length, 0);
  const facts = [[num(hb.percent, 1) + "%", "din logul de server, cu " + hb.label], [scaWins + " din " + D.sets.length, "tipuri de date câștigate de SCA"],
    [String(verified), "rulări verificate bit cu bit"]];
  $("facts").append(...facts.flatMap(([a, b]) => [el("div", {}, el("dt", {}, a), el("dd", {}, b))]));

  /* laboratorul, pe seturi */
  const tabs = D.sets.map((s, i) => {
    const b = el("button", { type: "button", role: "tab", class: i === 1 ? "on" : "" }, s.title);
    b.addEventListener("click", () => { tabs.forEach((t) => t.classList.toggle("on", t === b)); show(s); });
    return b;
  });
  function show(s) { BitShrinkLab.render(s, $("lab-out"), { only: ["podium", "duel", "scatter", "replay", "table"], noDownload: true }); }
  $("settabs").append(...tabs);
  show(D.sets[1] || D.sets[0]);
  $("measured").textContent = "Măsurat pe " + D.machine + " la " + D.generated.split("-").reverse().join(".") +
    ", pe eșantioane de cel mult 256 KB din seturile demonstrative ale aplicației. Vitezele depind de calculator; mărimile, nu.";

  /* SCA fata de ceilalti */
  const cols = ["SCA", "SCA rapid", "Context mixing", "LZ-aritmetic", "LZ77-optim"];
  const t = $("sca-table");
  t.append(el("thead", {}, el("tr", {}, el("th", {}, "Date"), cols.map((c) => el("th", { class: "num" }, c)))));
  const wins = [], losses = [];
  t.append(el("tbody", {}, D.sets.map((s) => {
    const vals = cols.map((c) => row(s, c));
    const min = Math.min(...vals.filter(Boolean).map((r) => r.percent));
    const sca = row(s, "SCA"), cm = row(s, "Context mixing"), b = best(s);
    if (b.percent >= 99) { /* date incompresibile: nu castiga nimeni */ }
    else if (sca && b.key === "sca" && cm) wins.push(s.title.toLowerCase() + " (" + num(sca.percent, 2) + "% față de " + num(cm.percent, 2) + "% la context mixing)");
    else if (sca) losses.push(s.title.toLowerCase() + ": câștigă " + b.label + " cu " + num(b.percent, 2) + "%, SCA are " + num(Math.min(sca.percent, (row(s, "SCA rapid") || sca).percent), 2) + "%");
    return el("tr", {}, el("td", {}, s.title), vals.map((r) => el("td", { class: "num" + (r && r.percent === min ? " best" : "") }, r ? num(r.percent, 2) + "%" : "–")));
  })));
  const sp = heroSet.rows.find((r) => r.label === "SCA"), la = heroSet.rows.find((r) => r.label === "LZ-aritmetic");
  $("sca-notes").append(
    wins.length ? el("li", {}, el("b", {}, "Câștigă pe: "), wins.join("; ") + ".") : null,
    losses.length ? el("li", {}, el("b", {}, "Pierde pe: "), losses.join("; ") + ".") : null,
    el("li", {}, el("b", {}, "Date aleatoare: "), "nimic nu le poate micșora; toți algoritmii rămân la aproximativ 100%, cum e corect."),
    el("li", {}, el("b", {}, "Garanția din modul maxim: "), "arbitrajul poate alege oricând doar predicția statistică, deci SCA nu iese mai slab decât propriul model decât prin costul indicatoarelor, sub o miime de bit pe octet."),
    sp && la ? el("li", {}, el("b", {}, "Prețul: "), "viteza. Pe logul de server SCA decomprimă cu " + num(sp.dec_mbs, 1) + " MB/s, iar LZ-aritmetic cu " + num(la.dec_mbs, 0) + " MB/s. Când contează timpul, aplicația recomandă altceva.") : null);

  /* algoritmii */
  $("algos").append(...D.algorithms.filter((a) => a.family !== "Referinta").sort((a, b) => (b.key === "sca") - (a.key === "sca")).map((a) =>
    el("article", { class: "algo " + (FAM[a.family] || "f-ref") }, el("h3", {}, a.name, el("small", {}, a.family)),
      el("p", {}, a.description),
      window.BitExplain && BitExplain.has(a.key) ? el("button", { class: "ex-btn ex-pri ex-open", type: "button", onclick: () => BitExplain.open(a.key, $("explain"), a) }, "▶ Vezi cum lucrează") : null)));

  if (window.BitExplain) BitExplain.types($("tipuri"), $("explain"), (k) => D.algorithms.find((a) => a.key === k));

  /* obiectivele din propunere */
  const goals = [
    ["Concepția sistemului informațional", "docs/CONCEPTIE.md: viziune, cerințe, arhitectură"],
    ["Entitățile participante", "utilizator, fișier, arhivă, parametri: lista din stânga și diagrama de clase"],
    ["Modelarea funcțională", "diagramele de cazuri de utilizare și de flux de date, mai jos"],
    ["Arhitectura modulară", "fiecare algoritm e un plugin; interfețele nu conțin logică de compresie"],
    ["Încărcarea și selecția fișierelor", "tragere în pagină, mai multe fișiere, tip detectat din conținut"],
    ["Text și fișiere generale: LZW, LZ77, RLE", "LZW-FP, LZ77-optim, RLE-optim, plus LZ-aritmetic, context mixing și SCA"],
    ["Imagini: RLE pe canale de culoare", "canale R, G, B separate, predictori, decorelare de culoare"],
    ["Video: cadru de referință și diferențe", "diferențe între cadre și compensare de mișcare"],
    ["Opțiuni și parametri de compresie", "obiectiv, metodă, parametri pe algoritm, parolă"],
    ["Interfața grafică", "aplicație pentru Windows, macOS și Linux, serviciu web, laborator"],
    ["Comparare înainte și după", "mărime inițială și finală, rată, timp, cursă, duel, redarea deciziilor"],
    ["Testare și integritate", "SHA-256 la fiecare rulare, teste automate, fuzzing al decodoarelor"],
  ];
  $("goals").append(...goals.map(([a, b]) => el("li", {}, el("div", {}, a, el("small", {}, b)))));
})();
