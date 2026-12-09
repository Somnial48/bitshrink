"use strict";
/* Primul script al paginii. In aplicatia de calculator, jetonul de pornire vine in fragmentul URL (#t=...);
 * il punem intr-un cookie SameSite=Strict, ca toate cererile paginii sa fie autorizate, iar cele trimise
 * din alte site-uri sa nu-l aiba. In browser, fara #t=, nu face nimic. */
(() => {
  try {
    const t = new URLSearchParams(location.hash.slice(1)).get("t");
    if (t && /^[A-Za-z0-9_-]{16,128}$/.test(t)) document.cookie = "bstok=" + t + "; SameSite=Strict; path=/";
  } catch (_) { /* fara cookie: aplicatia C refuza cererile, versiunea Python nu are nevoie de el */ }
})();
