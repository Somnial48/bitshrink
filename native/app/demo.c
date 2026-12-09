/* Seturi de date demonstrative, generate local (ca bitshrink/demo.py; aceleasi tipuri de date,
 * generatorul aleator fiind propriu, cifrele exacte difera de versiunea Python). */
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t rs;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }
static double rnd01(void) { return (rnd() + 0.5) / 4294967296.0; }
static double gauss(void) { return sqrt(-2 * log(rnd01())) * cos(6.283185307179586 * rnd01()); }

static const char *const NAMES[] = {
    "Cod sursa al interfetei (text real)", "Log de server web (text repetitiv)", "CSV senzor temperatura (numeric)",
    "Date aleatoare (incompresibile)", "Imagine: captura de ecran",
};
int app_demo_count(void) { return (int)(sizeof(NAMES) / sizeof(NAMES[0])); }
const char *app_demo_name(int i) { return i >= 0 && i < app_demo_count() ? NAMES[i] : NULL; }

static void ui_text(bs_buf *o) {
    for (int i = 0; i < BS_NASSETS; i++) {
        const char *p = BS_ASSETS[i].path;
        if (strncmp(p, "/despre/", 8) && (strstr(p, ".js") || strstr(p, ".css") || strstr(p, ".html"))) {
            bs_buf_put(o, BS_ASSETS[i].data, BS_ASSETS[i].len);
            bs_buf_putc(o, '\n');
        }
    }
}
static void server_log(bs_buf *o) {
    static const char *paths[] = {"/index.html", "/api/v1/users", "/api/v1/orders", "/static/app.js", "/login", "/static/style.css"};
    static const char *agents[] = {"Mozilla/5.0 (Macintosh)", "Mozilla/5.0 (Windows NT 10.0)", "curl/8.4.0"};
    static const int codes[] = {200, 200, 200, 304, 404};
    rs = 42;
    for (int i = 0; i < 4000; i++)
        bs_buf_printf(o, "%s192.168.%u.%u - - [09/Nov/2026:20:%02d:%02d +0200] \"GET %s HTTP/1.1\" %d %u \"%s\"", i ? "\n" : "",
                      rnd() % 4, 1 + rnd() % 254, (i / 60) % 60, i % 60, paths[rnd() % 6], codes[rnd() % 5], 200 + rnd() % 8801, agents[rnd() % 3]);
}
static void sensor_csv(bs_buf *o) {
    rs = 1;
    bs_buf_printf(o, "timp,temperatura");
    for (int i = 0; i < 6000; i++) bs_buf_printf(o, "\n%d,%.2f", i, 21 + 2 * sin(i / 300.0) + 0.05 * gauss());
}
static void screen(bs_buf *o) {                                  /* [3, 360, 640], planar ca in Python */
    enum { H = 360, W = 640 };
    uint8_t *img = malloc((size_t)3 * H * W);
    if (!img) return;
#define PX(y, x, r, g, b) (img[(0 * H + (y)) * W + (x)] = (uint8_t)(r), img[(1 * H + (y)) * W + (x)] = (uint8_t)(g), img[(2 * H + (y)) * W + (x)] = (uint8_t)(b))
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) PX(y, x, 245, 245, 245);
    for (int y = 0; y < 40; y++) for (int x = 0; x < W; x++) PX(y, x, 40, 60, 120);
    for (int k = 0; k < 9; k++) {
        int y0 = 60 + k * 32;
        for (int y = y0; y < y0 + 22; y++) for (int x = 20; x < 620; x++) PX(y, x, 220 - k * 10, 230, 255 - k * 12);
        for (int y = y0 + 6; y < y0 + 16; y++) for (int x = 30; x < 30 + 40 + k * 50; x++) PX(y, x, 30, 30, 30);
    }
    for (int y = 300; y < 340; y++) for (int x = 480; x < 620; x++) PX(y, x, 46, 160, 67);
#undef PX
    bs_buf_put(o, img, (size_t)3 * H * W);
    free(img);
}
int app_demo_load(const char *name, bs_buf *out, bj **meta, char *file_name, size_t cap) {
    *meta = NULL;
    if (!name) return -1;
    if (!strcmp(name, NAMES[0])) { ui_text(out); snprintf(file_name, cap, "interfata_bitshrink.txt"); }
    else if (!strcmp(name, NAMES[1])) { server_log(out); snprintf(file_name, cap, "access.log"); }
    else if (!strcmp(name, NAMES[2])) { sensor_csv(out); snprintf(file_name, cap, "senzor.csv"); }
    else if (!strcmp(name, NAMES[3])) { rs = 7; for (int i = 0; i < 65536; i++) bs_buf_putc(out, (int)(rnd() & 0xFF)); snprintf(file_name, cap, "aleator.bin"); }
    else if (!strcmp(name, NAMES[4])) {
        screen(out);
        *meta = bj_obj();
        bj *s = bj_set(*meta, "shape", bj_arr());
        bj_push(s, bj_i(3)); bj_push(s, bj_i(360)); bj_push(s, bj_i(640));
        snprintf(file_name, cap, "ecran.png");
    } else return -1;
    return 0;
}
