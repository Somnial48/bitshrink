"use strict";
/* Tab-ul „Bit cu bit”: alege datele, cere urma de la /api/bittrace si o da animatiei (bitview.js).
 * Arhivatorul din aplicatia de calculator foloseste BitsTab.show() pentru un fisier de pe disc. */
(() => {
  let picked = null;
  const say = (t, cls) => $("bits-status").replaceChildren(t ? el("div", { class: cls || "status" }, t) : "");

  function openTab() {
    const t = $("tab-bits");
    if (t) t.click();
  }
  function show(trace) {
    say("");
    BitView.render(trace, $("bits-out"));
    $("bits-out").firstChild.focus({ preventScroll: true });
  }
  async function run() {
    $("bits-go").disabled = true;
    try {
      const f = new FormData();
      const limit = +$("bits-limit").value;
      if (picked) f.append("file", picked.slice(0, limit), picked.name);           // doar inceputul fisierului pleaca
      else f.append("demo", $("bits-demo").value);
      f.append("order", $("bits-order").value);
      f.append("limit", String(limit));
      say("Se codează și se înregistrează fiecare bit…");
      show(await api("/api/bittrace", { method: "POST", body: f }));
    } catch (e) { say(e.message, "err"); } finally { $("bits-go").disabled = false; }
  }

  api("/api/catalog").then((c) => {
    $("bits-demo").replaceChildren(...c.demos.map((d) => el("option", { value: d }, d)));
  }).catch(() => {});
  $("bits-file").addEventListener("change", (e) => {
    picked = e.target.files[0] || null;
    $("bits-pick").firstChild.textContent = picked ? picked.name : "Fișierul meu…";
  });
  $("bits-demo").addEventListener("change", () => { picked = null; $("bits-file").value = ""; $("bits-pick").firstChild.textContent = "Fișierul meu…"; });
  $("bits-go").addEventListener("click", run);
  document.querySelectorAll("button.tab").forEach((t) => t.addEventListener("click", () => {
    if (t.id !== "tab-bits") BitView.pause();                   // animatia se opreste cand pleci din tab
  }));

  window.BitsTab = {
    async fromLocal(fetcher, name) {
      openTab();
      say("Se codează „" + name + "” și se înregistrează fiecare bit…");
      try { show(await fetcher(+$("bits-order").value, +$("bits-limit").value)); } catch (e) { say(e.message, "err"); }
    },
  };
})();
