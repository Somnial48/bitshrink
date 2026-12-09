"use strict";
/* Fereastra mica de progres pentru actiunile rapide (clic dreapta, dublu-clic pe .bshk, tragere peste iconita).
 * desktop.py o actualizeaza cu BSProgress.update(...) si BSProgress.done(...). */
(() => {
  const $ = (id) => document.getElementById(id);
  const t0 = Date.now();
  let reveal = null;
  const clock = setInterval(() => {
    const s = (Date.now() - t0) / 1000;
    $("q-clock").textContent = "timp: " + (s < 90 ? s.toFixed(1).replace(".", ",") + " s" : Math.round(s / 60) + " min");
  }, 200);
  const api = () => (window.pywebview && window.pywebview.api) || null;

  window.BSProgress = {
    update(p) {
      $("q-title").textContent = p.title || "BitShrink";
      $("q-file").textContent = p.n > 1 ? p.name + "  (" + (p.i + 1) + " din " + p.n + ")" : p.name;
      $("q-phase").textContent = p.text || "";
      const bar = $("q-bar");
      if (p.n > 1) { bar.classList.remove("busy"); bar.style.width = (100 * p.i / p.n) + "%"; }
    },
    done(r) {
      clearInterval(clock);
      const bar = $("q-bar");
      bar.classList.remove("busy");
      bar.style.width = "100%";
      $("q-title").textContent = (r.failed ? "⚠ " : "✓ ") + r.title;
      $("q-file").textContent = "";
      $("q-phase").textContent = "";
      $("q-list").replaceChildren(...r.items.map((x) => {
        const li = document.createElement("li");
        li.className = x.ok ? "ok" : "bad";
        li.textContent = x.line;
        return li;
      }));
      $("q-list").hidden = false;
      $("q-acts").hidden = false;
      reveal = r.items.find((x) => x.out);
      $("q-reveal").hidden = !reveal;
      $("q-reveal").textContent = r.reveal_label || "Arată";
      $("q-close").focus();
    },
  };
  /* aplicatia C: fara punte JavaScript, progresul se citeste de la serverul local (cookie-ul vine din boot.js) */
  const local = !api() && /^http/.test(location.protocol);
  const post = (url, body) => fetch(url, { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body || {}) });
  const close = () => (api() ? api().close() : post("/api/quick/close"));
  const show = (path) => (api() ? api().reveal(path) : post("/api/local/reveal", { path }));
  $("q-close").addEventListener("click", close);
  $("q-reveal").addEventListener("click", () => reveal && show(reveal.out));
  document.addEventListener("keydown", (e) => { if ((e.key === "Escape" || e.key === "Enter") && !$("q-acts").hidden) close(); });
  if (local) {
    const tick = async () => {
      try {
        const r = await (await fetch("/api/quick")).json();
        if (r.done) {
          window.BSProgress.done({ title: r.title + (r.failed ? ": " + (r.items.length - r.failed) + " din " + r.items.length + " reușite" : ": gata"),
            failed: r.failed, items: r.items, reveal_label: r.reveal_label });
          return;
        }
        if (r.name) window.BSProgress.update(r);
      } catch (_) { /* serverul porneste: incercam din nou */ }
      setTimeout(tick, 150);
    };
    tick();
  }
})();
