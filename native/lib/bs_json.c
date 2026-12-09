/* JSON minimal pentru antetul arhivelor si API-ul aplicatiei.
 * Intrarea poate fi ostila: adancimea, marimea si UTF-8 sunt verificate, numerele foarte mari sunt refuzate. */
#include "bitshrink.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BJ_MAX_DEPTH 64
#define BJ_MAX_ITEMS (1 << 20)

/* ------------------------------------------------------------ tampon */
int bs_buf_put(bs_buf *b, const void *d, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 256;
        while (c < b->n + n + 1) c *= 2;
        uint8_t *p = realloc(b->p, c);
        if (!p) return -1;
        b->p = p; b->cap = c;
    }
    if (n) memcpy(b->p + b->n, d, n);
    b->n += n;
    b->p[b->n] = 0;
    return 0;
}
int bs_buf_putc(bs_buf *b, int c) { uint8_t x = (uint8_t)c; return bs_buf_put(b, &x, 1); }
int bs_buf_printf(bs_buf *b, const char *fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (k < 0) return -1;
    if ((size_t)k < sizeof(tmp)) return bs_buf_put(b, tmp, (size_t)k);
    char *big = malloc((size_t)k + 1);
    if (!big) return -1;
    va_start(ap, fmt);
    vsnprintf(big, (size_t)k + 1, fmt, ap);
    va_end(ap);
    int r = bs_buf_put(b, big, (size_t)k);
    free(big);
    return r;
}
void bs_buf_free(bs_buf *b) { free(b->p); b->p = NULL; b->n = b->cap = 0; }
void bs_hex(const uint8_t *d, size_t n, char *out) {
    static const char H[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) { out[2 * i] = H[d[i] >> 4]; out[2 * i + 1] = H[d[i] & 15]; }
    out[2 * n] = 0;
}

/* ------------------------------------------------------------ constructori */
static bj *bj_new(bj_type t) { bj *v = calloc(1, sizeof(bj)); if (v) v->t = t; return v; }
bj *bj_obj(void) { return bj_new(BJ_OBJ); }
bj *bj_arr(void) { return bj_new(BJ_ARR); }
bj *bj_null(void) { return bj_new(BJ_NULL); }
bj *bj_bool(int x) { bj *v = bj_new(BJ_BOOL); if (v) v->b = !!x; return v; }
bj *bj_i(int64_t x) { bj *v = bj_new(BJ_NUM); if (v) { v->isint = 1; v->i = x; v->num = (double)x; } return v; }
bj *bj_d(double x) { bj *v = bj_new(BJ_NUM); if (v) v->num = x; return v; }
bj *bj_sn(const char *s, size_t n) {
    bj *v = bj_new(BJ_STR);
    if (!v) return NULL;
    v->s = malloc(n + 1);
    if (!v->s) { free(v); return NULL; }
    memcpy(v->s, s, n); v->s[n] = 0; v->slen = n;
    return v;
}
bj *bj_s(const char *s) { return bj_sn(s ? s : "", s ? strlen(s) : 0); }
void bj_free(bj *v) {
    if (!v) return;
    for (size_t i = 0; i < v->n; i++) { bj_free(v->items[i]); if (v->keys) free(v->keys[i]); }
    free(v->items); free(v->keys); free(v->s); free(v);
}
static int bj_grow(bj *c) {
    if (c->n < c->cap) return 0;
    size_t nc = c->cap ? c->cap * 2 : 8;
    if (nc > BJ_MAX_ITEMS) return -1;
    bj **it = realloc(c->items, nc * sizeof(bj *));
    if (!it) return -1;
    c->items = it;
    if (c->t == BJ_OBJ) {
        char **k = realloc(c->keys, nc * sizeof(char *));
        if (!k) return -1;
        c->keys = k;
    }
    c->cap = nc;
    return 0;
}
bj *bj_push(bj *a, bj *v) {
    if (!a || !v || a->t != BJ_ARR || bj_grow(a)) { bj_free(v); return NULL; }
    a->items[a->n++] = v;
    return v;
}
bj *bj_set(bj *o, const char *key, bj *v) {
    if (!o || !v || o->t != BJ_OBJ) { bj_free(v); return NULL; }
    for (size_t i = 0; i < o->n; i++)
        if (strcmp(o->keys[i], key) == 0) { bj_free(o->items[i]); o->items[i] = v; return v; }
    if (bj_grow(o)) { bj_free(v); return NULL; }
    o->keys[o->n] = strdup(key);
    if (!o->keys[o->n]) { bj_free(v); return NULL; }
    o->items[o->n++] = v;
    return v;
}
bj *bj_get(const bj *o, const char *key) {
    if (!o || o->t != BJ_OBJ) return NULL;
    for (size_t i = 0; i < o->n; i++) if (strcmp(o->keys[i], key) == 0) return o->items[i];
    return NULL;
}
const char *bj_str(const bj *v) { return v && v->t == BJ_STR ? v->s : NULL; }
int bj_int(const bj *v, int64_t *out) {
    if (!v || v->t != BJ_NUM || !v->isint) return -1;
    *out = v->i;
    return 0;
}
bj *bj_clone(const bj *v) {
    if (!v) return NULL;
    bj *c;
    switch (v->t) {
        case BJ_NULL: return bj_null();
        case BJ_BOOL: return bj_bool(v->b);
        case BJ_NUM: c = v->isint ? bj_i(v->i) : bj_d(v->num); return c;
        case BJ_STR: return bj_sn(v->s, v->slen);
        case BJ_ARR: c = bj_arr(); for (size_t i = 0; c && i < v->n; i++) if (!bj_push(c, bj_clone(v->items[i]))) { bj_free(c); return NULL; } return c;
        case BJ_OBJ: c = bj_obj(); for (size_t i = 0; c && i < v->n; i++) if (!bj_set(c, v->keys[i], bj_clone(v->items[i]))) { bj_free(c); return NULL; } return c;
    }
    return NULL;
}

/* ------------------------------------------------------------ citire */
typedef struct { const char *s; size_t n, i; } bj_in;
static void ws(bj_in *p) { while (p->i < p->n && (p->s[p->i] == ' ' || p->s[p->i] == '\t' || p->s[p->i] == '\n' || p->s[p->i] == '\r')) p->i++; }
static int put_utf8(bs_buf *b, uint32_t c) {
    uint8_t u[4]; int k;
    if (c < 0x80) { u[0] = (uint8_t)c; k = 1; }
    else if (c < 0x800) { u[0] = (uint8_t)(0xC0 | c >> 6); u[1] = (uint8_t)(0x80 | (c & 63)); k = 2; }
    else if (c < 0x10000) { u[0] = (uint8_t)(0xE0 | c >> 12); u[1] = (uint8_t)(0x80 | (c >> 6 & 63)); u[2] = (uint8_t)(0x80 | (c & 63)); k = 3; }
    else { u[0] = (uint8_t)(0xF0 | c >> 18); u[1] = (uint8_t)(0x80 | (c >> 12 & 63)); u[2] = (uint8_t)(0x80 | (c >> 6 & 63)); u[3] = (uint8_t)(0x80 | (c & 63)); k = 4; }
    return bs_buf_put(b, u, (size_t)k);
}
static int hex4(bj_in *p, uint32_t *v) {
    if (p->i + 4 > p->n) return -1;
    *v = 0;
    for (int k = 0; k < 4; k++) {
        char c = p->s[p->i++];
        *v <<= 4;
        if (c >= '0' && c <= '9') *v |= (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') *v |= (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') *v |= (uint32_t)(c - 'A' + 10);
        else return -1;
    }
    return 0;
}
static int utf8_len(const uint8_t *s, size_t n) {          /* lungimea unei secvente UTF-8 valide, sau 0 */
    uint8_t c = s[0];
    int k = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    if (!k || (size_t)k > n) return 0;
    for (int j = 1; j < k; j++) if ((s[j] & 0xC0) != 0x80) return 0;
    if (k == 2 && c < 0xC2) return 0;
    if (k == 3 && ((c == 0xE0 && s[1] < 0xA0) || (c == 0xED && s[1] >= 0xA0))) return 0;
    if (k == 4 && ((c == 0xF0 && s[1] < 0x90) || c > 0xF4 || (c == 0xF4 && s[1] >= 0x90))) return 0;
    return k;
}
static bj *parse_str(bj_in *p) {
    bs_buf b = {0};
    p->i++;                                                 /* ghilimeaua */
    while (p->i < p->n) {
        uint8_t c = (uint8_t)p->s[p->i];
        if (c == '"') { p->i++; bj *v = bj_sn(b.p ? (char *)b.p : "", b.n); bs_buf_free(&b); return v; }
        if (c < 0x20) break;
        if (c == '\\') {
            if (++p->i >= p->n) break;
            char e = p->s[p->i++];
            uint32_t u;
            switch (e) {
                case '"': bs_buf_putc(&b, '"'); break;
                case '\\': bs_buf_putc(&b, '\\'); break;
                case '/': bs_buf_putc(&b, '/'); break;
                case 'b': bs_buf_putc(&b, 8); break;
                case 'f': bs_buf_putc(&b, 12); break;
                case 'n': bs_buf_putc(&b, 10); break;
                case 'r': bs_buf_putc(&b, 13); break;
                case 't': bs_buf_putc(&b, 9); break;
                case 'u':
                    if (hex4(p, &u)) goto fail;
                    if (u >= 0xD800 && u < 0xDC00) {                   /* pereche de surogate */
                        uint32_t lo;
                        if (p->i + 2 > p->n || p->s[p->i] != '\\' || p->s[p->i + 1] != 'u') goto fail;
                        p->i += 2;
                        if (hex4(p, &lo) || lo < 0xDC00 || lo > 0xDFFF) goto fail;
                        u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (u >= 0xDC00 && u < 0xE000) goto fail;
                    if (put_utf8(&b, u)) goto fail;
                    break;
                default: goto fail;
            }
            continue;
        }
        int k = utf8_len((const uint8_t *)p->s + p->i, p->n - p->i);
        if (!k || bs_buf_put(&b, p->s + p->i, (size_t)k)) goto fail;
        p->i += (size_t)k;
    }
fail:
    bs_buf_free(&b);
    return NULL;
}
static bj *parse_val(bj_in *p, int depth);
static bj *parse_num(bj_in *p) {
    size_t st = p->i;
    int isint = 1;
    if (p->i < p->n && p->s[p->i] == '-') p->i++;
    if (p->i >= p->n || p->s[p->i] < '0' || p->s[p->i] > '9') return NULL;
    if (p->s[p->i] == '0') p->i++; else while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') p->i++;
    if (p->i < p->n && p->s[p->i] == '.') {
        isint = 0; p->i++;
        if (p->i >= p->n || p->s[p->i] < '0' || p->s[p->i] > '9') return NULL;
        while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') p->i++;
    }
    if (p->i < p->n && (p->s[p->i] == 'e' || p->s[p->i] == 'E')) {
        isint = 0; p->i++;
        if (p->i < p->n && (p->s[p->i] == '+' || p->s[p->i] == '-')) p->i++;
        if (p->i >= p->n || p->s[p->i] < '0' || p->s[p->i] > '9') return NULL;
        while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') p->i++;
    }
    size_t len = p->i - st;
    if (len > 40) return NULL;
    char tmp[48];
    memcpy(tmp, p->s + st, len); tmp[len] = 0;
    if (isint) {
        if (len > 19) return NULL;                         /* nu tinem numere care nu incap in 64 de biti */
        return bj_i(strtoll(tmp, NULL, 10));
    }
    return bj_d(strtod(tmp, NULL));
}
static int lit(bj_in *p, const char *w) {
    size_t k = strlen(w);
    if (p->i + k > p->n || memcmp(p->s + p->i, w, k)) return -1;
    p->i += k;
    return 0;
}
static bj *parse_val(bj_in *p, int depth) {
    if (depth > BJ_MAX_DEPTH) return NULL;
    ws(p);
    if (p->i >= p->n) return NULL;
    char c = p->s[p->i];
    if (c == '"') return parse_str(p);
    if (c == 'n') return lit(p, "null") ? NULL : bj_null();
    if (c == 't') return lit(p, "true") ? NULL : bj_bool(1);
    if (c == 'f') return lit(p, "false") ? NULL : bj_bool(0);
    if (c == '[') {
        bj *a = bj_arr(); p->i++; ws(p);
        if (p->i < p->n && p->s[p->i] == ']') { p->i++; return a; }
        for (;;) {
            bj *v = parse_val(p, depth + 1);
            if (!v || !bj_push(a, v)) { bj_free(a); return NULL; }
            ws(p);
            if (p->i < p->n && p->s[p->i] == ',') { p->i++; continue; }
            if (p->i < p->n && p->s[p->i] == ']') { p->i++; return a; }
            bj_free(a); return NULL;
        }
    }
    if (c == '{') {
        bj *o = bj_obj(); p->i++; ws(p);
        if (p->i < p->n && p->s[p->i] == '}') { p->i++; return o; }
        for (;;) {
            ws(p);
            if (p->i >= p->n || p->s[p->i] != '"') { bj_free(o); return NULL; }
            bj *k = parse_str(p);
            ws(p);
            if (!k || p->i >= p->n || p->s[p->i] != ':') { bj_free(k); bj_free(o); return NULL; }
            p->i++;
            bj *v = parse_val(p, depth + 1);
            if (!v || !bj_set(o, k->s, v)) { bj_free(k); bj_free(o); return NULL; }
            bj_free(k);
            ws(p);
            if (p->i < p->n && p->s[p->i] == ',') { p->i++; continue; }
            if (p->i < p->n && p->s[p->i] == '}') { p->i++; return o; }
            bj_free(o); return NULL;
        }
    }
    return parse_num(p);
}
bj *bj_parse(const char *s, size_t n) {
    if (!s || n > (64u << 20)) return NULL;
    bj_in p = {s, n, 0};
    bj *v = parse_val(&p, 0);
    ws(&p);
    if (v && p.i != n) { bj_free(v); return NULL; }
    return v;
}

/* ------------------------------------------------------------ scriere */
static int dump_str(const char *s, size_t n, bs_buf *b) {
    if (bs_buf_putc(b, '"')) return -1;
    for (size_t i = 0; i < n; i++) {
        uint8_t c = (uint8_t)s[i];
        if (c == '"' || c == '\\') { if (bs_buf_putc(b, '\\') || bs_buf_putc(b, c)) return -1; }
        else if (c == '\n') { if (bs_buf_put(b, "\\n", 2)) return -1; }
        else if (c == '\r') { if (bs_buf_put(b, "\\r", 2)) return -1; }
        else if (c == '\t') { if (bs_buf_put(b, "\\t", 2)) return -1; }
        else if (c < 0x20 || c == 0x7F) { if (bs_buf_printf(b, "\\u%04x", c)) return -1; }
        else if (bs_buf_putc(b, c)) return -1;
    }
    return bs_buf_putc(b, '"');
}
int bj_dump(const bj *v, bs_buf *b) {
    if (!v) return bs_buf_put(b, "null", 4);
    switch (v->t) {
        case BJ_NULL: return bs_buf_put(b, "null", 4);
        case BJ_BOOL: return v->b ? bs_buf_put(b, "true", 4) : bs_buf_put(b, "false", 5);
        case BJ_NUM:
            if (v->isint) return bs_buf_printf(b, "%lld", (long long)v->i);
            if (v->num != v->num || v->num > 1e300 || v->num < -1e300) return bs_buf_put(b, "null", 4);
            return bs_buf_printf(b, "%.17g", v->num);
        case BJ_STR: return dump_str(v->s, v->slen, b);
        case BJ_ARR:
            if (bs_buf_putc(b, '[')) return -1;
            for (size_t i = 0; i < v->n; i++) if ((i && bs_buf_putc(b, ',')) || bj_dump(v->items[i], b)) return -1;
            return bs_buf_putc(b, ']');
        case BJ_OBJ:
            if (bs_buf_putc(b, '{')) return -1;
            for (size_t i = 0; i < v->n; i++) {
                if ((i && bs_buf_putc(b, ',')) || dump_str(v->keys[i], strlen(v->keys[i]), b) || bs_buf_putc(b, ':') || bj_dump(v->items[i], b))
                    return -1;
            }
            return bs_buf_putc(b, '}');
    }
    return -1;
}
char *bj_dumps(const bj *v) {
    bs_buf b = {0};
    if (bj_dump(v, &b)) { bs_buf_free(&b); return NULL; }
    if (!b.p) return strdup("null");
    return (char *)b.p;
}
