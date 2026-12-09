"use strict";
/* Comenzile laboratorului de comparare: trimite fisierul sau setul demonstrativ
 * la /api/lab si da rezultatul vizualizarilor din labview.js. */
(() => {
  const FAM = BitShrinkLab.families;
  let picked = null;
  /* ---------------------------------------------------------------- pornire */
  api("/api/catalog").then((c) => {
    $("lab-demo").replaceChildren(...c.demos.map((d) => el("option", { value: d }, d)));
    $("lab-algos").replaceChildren(...c.algorithms.map((a) => {
      const b = el("button", { class: "chip on " + (FAM[a.family] || "f-ref"), type: "button", "data-key": a.key, "aria-pressed": "true", title: a.description }, a.name);
      b.addEventListener("click", () => { b.classList.toggle("on"); b.setAttribute("aria-pressed", b.classList.contains("on")); });
      return b;
    }));
    if (!c.algorithms.some((a) => a.key === "sca")) {
      $("lab-status").replaceChildren(el("div", { class: "note" }, "Algoritmul SCA nu este disponibil: nucleul C trebuie recompilat cu „python3 scripts/build_native.py”."));
    }
  }).catch(() => {});
  $("lab-file").addEventListener("change", (e) => {
    picked = e.target.files[0] || null;
    $("lab-pick").firstChild.textContent = picked ? picked.name : "Fișierul meu…";
  });
  $("lab-demo").addEventListener("change", () => { picked = null; $("lab-file").value = ""; $("lab-pick").firstChild.textContent = "Fișierul meu…"; });
  $("lab-go").addEventListener("click", run);

  async function run() {
    const keys = [...document.querySelectorAll("#lab-algos .chip.on")].map((b) => b.dataset.key);
    const say = (t, cls) => $("lab-status").replaceChildren(el("div", { class: cls || "status" }, t));
    if (keys.length < 2) return say("Alegeți cel puțin doi algoritmi.", "err");
    BitShrinkLab.stop();
    $("lab-go").disabled = true;
    $("lab-out").replaceChildren();
    try {
      const f = new FormData();
      if (picked) f.append("file", picked); else f.append("demo", $("lab-demo").value);
      f.append("sample_kb", $("lab-sample").value);
      f.append("algos", keys.join(","));
      say("Se încarcă…");
      const up = await upload("/api/lab", f, () => {});
      say("Fiecare algoritm comprimă, decomprimă și este verificat pe eșantion…");
      const result = await waitJob(up.job_id);
      $("lab-status").replaceChildren();
      BitShrinkLab.render(result, $("lab-out"));
    } catch (e) { say(e.message, "err"); } finally { $("lab-go").disabled = false; }
  }
})();
