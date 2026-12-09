/* Punctul de intrare WebAssembly al site-ului: acelasi API ca serverul local al aplicatiei (api.c),
 * apelat direct, fara retea. Pagina (static/wasm-shim.js) trimite cererile /api/... unui Web Worker,
 * care le da functiei bsw_request; fisierele raman in memoria tab-ului, nu pleaca nicaieri. */
#include "app.h"

#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_win_exit_code = 0;
void win_close_all(void) {}
void app_reveal(const char *path) { (void)path; }
void app_open(const char *path) { (void)path; }
void app_exe_path(char *out, size_t cap) { if (cap) out[0] = 0; }

static char g_tok[40];
static http_res g_res;

EMSCRIPTEN_KEEPALIVE void bsw_init(void) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    uint8_t r[32];
    bs_random(r, sizeof(r));
    for (int i = 0; i < 32; i++) g_tok[i] = T[r[i] & 63];
    g_tok[32] = 0;
    g_api_desktop = 0;                                    /* in browser nu exista acces la disc */
    api_init(g_tok);
}
/* o cerere: metoda, cale, interogare, tipul continutului, corp; raspunsul se citeste cu bsw_res_* */
EMSCRIPTEN_KEEPALIVE int bsw_request(const char *method, const char *path, const char *query, const char *ctype,
                                     uint8_t *body, int len) {
    bs_buf_free(&g_res.body);
    memset(&g_res, 0, sizeof(g_res));
    http_req rq; memset(&rq, 0, sizeof(rq));
    snprintf(rq.method, sizeof(rq.method), "%s", method);
    http_urldecode(path, strlen(path), rq.path, sizeof(rq.path));
    snprintf(rq.query, sizeof(rq.query), "%s", query ? query : "");
    snprintf(rq.content_type, sizeof(rq.content_type), "%s", ctype ? ctype : "");
    snprintf(rq.host, sizeof(rq.host), "127.0.0.1");
    snprintf(rq.token, sizeof(rq.token), "%s", g_tok);
    rq.body = len > 0 ? body : NULL;
    rq.body_len = len > 0 ? (size_t)len : 0;
    api_handle(&rq, &g_res, NULL);
    if (g_res.static_body) { bs_buf_put(&g_res.body, g_res.static_body, g_res.static_len); g_res.static_body = NULL; }
    return g_res.status ? g_res.status : 200;
}
EMSCRIPTEN_KEEPALIVE const char *bsw_res_ctype(void) { return g_res.content_type; }
EMSCRIPTEN_KEEPALIVE const char *bsw_res_disposition(void) { return g_res.disposition; }
EMSCRIPTEN_KEEPALIVE uint8_t *bsw_res_body(void) { return g_res.body.p; }
EMSCRIPTEN_KEEPALIVE int bsw_res_len(void) { return (int)g_res.body.n; }
