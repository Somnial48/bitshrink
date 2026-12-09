/* Aplicatia BitShrink in C: server local + fereastra nativa + actiuni rapide. */
#ifndef BS_APP_H
#define BS_APP_H

#include <stddef.h>
#include <stdint.h>
#include "bitshrink.h"
#include "bs_lib.h"
#include "http.h"

/* ------------------------------------------------------------ fisierele interfetei, incorporate (static_data.c, generat) */
typedef struct { const char *path, *ctype; const unsigned char *data; size_t len; } bs_asset;
extern bs_asset BS_ASSETS[];                           /* datele se completeaza la pornire (bs_assets_init) */
int bs_assets_init(void);                                /* decomprima interfata incorporata; != 0 la eroare */
extern const int BS_NASSETS;
const bs_asset *app_asset(const char *path);

/* ------------------------------------------------------------ API (api.c) */
void api_init(const char *token);
void api_handle(const http_req *req, http_res *res, void *ctx);
void api_shutdown(void);
void api_dropped_add(const char *path);               /* caile fisierelor trase peste fereastra */
extern int g_api_desktop;                             /* 1 = fereastra arhivatorului (are acces la disc) */

/* actiuni rapide cu fereastra de progres: jobul ruleaza in fundal, pagina progress.html citeste /api/quick */
/* mode: "auto" (arhivele se restaureaza, restul se comprima), "comprima", "dezarhiveaza" (meniul de clic dreapta) */
void *api_quick_start(const char *const *paths, int n, const char *objective, const char *password, const char *title, const char *mode);
int app_quick_one(const char *path, const char *mode, const char *objective, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
int api_quick_run(void *job);
int api_quick_failed(void *job);                      /* -1 cat timp ruleaza, altfel numarul de esecuri */
int api_quick_closed(void);
/* o cerere interna (fara retea), ca descarcarile din fereastra sa fie salvate direct pe disc */
void api_internal_get(const char *path_and_query, http_res *res);

/* ------------------------------------------------------------ seturi demonstrative (demo.c) */
int app_demo_count(void);
const char *app_demo_name(int i);
int app_demo_load(const char *name, bs_buf *out, bj **meta, char *file_name, size_t cap);

/* ------------------------------------------------------------ laboratorul de comparare (lab.c) */
bj *app_lab(const uint8_t *data, int64_t n, int64_t total, const char *name, const bj *meta, const char *const *algos, int nalgos);

/* ------------------------------------------------------------ sistem (integrate.c, main.c) */
extern const char *const APP_MAC_NOTE;
int app_integrate(int on, char *msg, size_t cap);
int app_shell_menu_supported(void);
void app_exe_path(char *out, size_t cap);
void app_reveal(const char *path);
void app_open(const char *path);                         /* cu programul implicit al sistemului */

/* ------------------------------------------------------------ ferestre native (win_mac.c, win_gtk.c, win_win.c) */
typedef struct {
    const char *main_url;                                 /* arhivatorul */
    /* fisiere primite la pornire (argv sau, pe macOS, evenimente Apple): porneste actiunea rapida si da
     * adresa paginii de progres; != 0 daca nu se poate (se deschide atunci fereastra principala) */
    int (*start_quick)(const char *const *paths, int n, char *url, size_t cap);
} win_app;
/* ruleaza bucla de evenimente pana la inchidere; != 0 daca nu exista fereastra nativa (se foloseste browserul) */
int win_run(const win_app *spec, const char *const *paths, int n);
void win_close_all(void);                              /* din orice fir: inchide si iese cu g_win_exit_code */
extern int g_win_exit_code;

#endif
