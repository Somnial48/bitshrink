/* Server HTTP/1.1 minimal, legat doar la 127.0.0.1. Fiecare conexiune are firul ei;
 * cererile sunt limitate (antet 64 KB, corp BS_HTTP_MAX_BODY), iar raspunsurile au antetele de securitate
 * ale serviciului Python (CSP strict, fara cadre, fara referer). */
#include "http.h"
#include "plat.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSESOCK closesocket
#define BADSOCK INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define CLOSESOCK close
#define BADSOCK (-1)
#endif

#ifndef BS_HTTP_MAX_BODY
#define BS_HTTP_MAX_BODY ((size_t)2 << 30)
#endif
#define HDR_MAX (64 << 10)

static const char *SEC_HEADERS =
    "X-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
    "Content-Security-Policy: default-src 'self'; img-src 'self' data:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n";

static int strncasecmp_(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int x = tolower((unsigned char)a[i]), y = tolower((unsigned char)b[i]);
        if (x != y || !x) return x - y;
    }
    return 0;
}
static sock_t g_listen = BADSOCK;
static http_handler g_handler;
static void *g_ctx;
static volatile int g_stop;

/* ------------------------------------------------------------ utilitare */
void http_urldecode(const char *in, size_t n, char *out, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; i < n && o + 1 < cap; i++) {
        char c = in[i];
        if (c == '+') c = ' ';
        else if (c == '%' && i + 2 < n && isxdigit((unsigned char)in[i + 1]) && isxdigit((unsigned char)in[i + 2])) {
            char h[3] = {in[i + 1], in[i + 2], 0};
            c = (char)strtol(h, NULL, 16);
            i += 2;
        }
        out[o++] = c;
    }
    out[o] = 0;
}
int http_query(const char *q, const char *key, char *out, size_t cap) {
    size_t kl = strlen(key);
    for (const char *p = q; p && *p;) {
        const char *amp = strchr(p, '&'), *end = amp ? amp : p + strlen(p), *eq = memchr(p, '=', (size_t)(end - p));
        char k[128];
        http_urldecode(p, (size_t)((eq ? eq : end) - p), k, sizeof(k));
        if (strlen(k) == kl && !memcmp(k, key, kl)) {
            if (eq) http_urldecode(eq + 1, (size_t)(end - eq - 1), out, cap); else if (cap) out[0] = 0;
            return 0;
        }
        p = amp ? amp + 1 : NULL;
    }
    return -1;
}
static const uint8_t *memmem_(const uint8_t *h, size_t hn, const uint8_t *n, size_t nn) {
    if (nn == 0 || hn < nn) return NULL;
    for (size_t i = 0; i + nn <= hn; i++) if (h[i] == n[0] && !memcmp(h + i, n, nn)) return h + i;
    return NULL;
}
static int urlencoded(const http_req *r, http_part *parts, int max) {
    /* campurile se decodifica pe loc in corpul cererii (rezultatul e mereu mai scurt) */
    char *s = (char *)r->body, *end = s + r->body_len;
    int n = 0;
    while (s < end && n < max) {
        char *amp = memchr(s, '&', (size_t)(end - s)), *e = amp ? amp : end, *eq = memchr(s, '=', (size_t)(e - s));
        http_part *p = &parts[n];
        memset(p, 0, sizeof(*p));
        char *ke = eq ? eq : e;
        char key[128];
        http_urldecode(s, (size_t)(ke - s), key, sizeof(key));
        snprintf(p->name, sizeof(p->name), "%s", key);
        if (eq) {
            size_t o = 0;
            for (char *q = eq + 1; q < e; q++) {
                char c = *q;
                if (c == '+') c = ' ';
                else if (c == '%' && q + 2 < e && isxdigit((unsigned char)q[1]) && isxdigit((unsigned char)q[2])) { char h[3] = {q[1], q[2], 0}; c = (char)strtol(h, NULL, 16); q += 2; }
                eq[1 + o++] = c;
            }
            p->data = (const uint8_t *)eq + 1; p->len = o;
        } else { p->data = (const uint8_t *)e; p->len = 0; }
        n++;
        s = amp ? amp + 1 : end;
    }
    return n;
}
int http_multipart(const http_req *r, http_part *parts, int max) {
    if (r->body && strstr(r->content_type, "application/x-www-form-urlencoded")) return urlencoded(r, parts, max);
    const char *b = strstr(r->content_type, "boundary=");
    if (!b || !r->body) return 0;
    char bnd[200];
    b += 9;
    if (*b == '"') b++;
    size_t bl = 0;
    while (b[bl] && b[bl] != '"' && b[bl] != ';' && bl < 190) bl++;
    snprintf(bnd, sizeof(bnd), "--%.*s", (int)bl, b);
    size_t L = strlen(bnd);
    const uint8_t *p = memmem_(r->body, r->body_len, (const uint8_t *)bnd, L), *end = r->body + r->body_len;
    int n = 0;
    while (p && n < max) {
        p += L;
        if (p + 2 <= end && p[0] == '-' && p[1] == '-') break;
        if (p + 2 <= end && p[0] == '\r' && p[1] == '\n') p += 2;
        const uint8_t *he = memmem_(p, (size_t)(end - p), (const uint8_t *)"\r\n\r\n", 4);
        if (!he) break;
        http_part *pt = &parts[n];
        memset(pt, 0, sizeof(*pt));
        char hdr[2048];
        size_t hl = (size_t)(he - p) < sizeof(hdr) - 1 ? (size_t)(he - p) : sizeof(hdr) - 1;
        memcpy(hdr, p, hl); hdr[hl] = 0;
        const char *nm = strstr(hdr, "name=\"");
        if (nm) { nm += 6; size_t k = 0; while (nm[k] && nm[k] != '"' && k < sizeof(pt->name) - 1) { pt->name[k] = nm[k]; k++; } pt->name[k] = 0; }
        const char *fn = strstr(hdr, "filename=\"");
        if (fn) { fn += 10; size_t k = 0; while (fn[k] && fn[k] != '"' && k < sizeof(pt->filename) - 1) { pt->filename[k] = fn[k]; k++; } pt->filename[k] = 0; }
        const uint8_t *data = he + 4;
        char nb[210];
        snprintf(nb, sizeof(nb), "\r\n%s", bnd);
        const uint8_t *next = memmem_(data, (size_t)(end - data), (const uint8_t *)nb, strlen(nb));
        if (!next) break;
        pt->data = data; pt->len = (size_t)(next - data);
        n++;
        p = next + 2;
    }
    return n;
}
const http_part *http_part_get(const http_part *parts, int n, const char *name) {
    for (int i = 0; i < n; i++) if (!strcmp(parts[i].name, name)) return &parts[i];
    return NULL;
}
char *http_part_str(const http_part *p) {
    if (!p) return NULL;
    char *s = malloc(p->len + 1);
    if (!s) return NULL;
    memcpy(s, p->data, p->len); s[p->len] = 0;
    return s;
}
void res_bytes(http_res *r, const char *ctype, const void *d, size_t n) {
    r->status = r->status ? r->status : 200;
    snprintf(r->content_type, sizeof(r->content_type), "%s", ctype);
    r->body.n = 0;
    bs_buf_put(&r->body, d, n);
}
void res_json(http_res *r, int status, const bj *v) {
    r->status = status;
    snprintf(r->content_type, sizeof(r->content_type), "application/json");
    r->body.n = 0;
    bj_dump(v, &r->body);
}
void res_error(http_res *r, int status, const char *detail) {
    bj *o = bj_obj();
    bj_set(o, "detail", bj_s(detail));
    res_json(r, status, o);
    bj_free(o);
}

/* ------------------------------------------------------------ conexiuni */
static int send_all(sock_t s, const void *d, size_t n) {
    const char *p = (const char *)d;
    while (n) {
        int k = (int)send(s, p, n > (1u << 30) ? (1u << 30) : (int)n, 0);
        if (k <= 0) return -1;
        p += k; n -= (size_t)k;
    }
    return 0;
}
static const char *reason(int st) {
    switch (st) {
        case 200: return "OK"; case 400: return "Bad Request"; case 403: return "Forbidden"; case 404: return "Not Found";
        case 405: return "Method Not Allowed"; case 413: return "Payload Too Large"; case 429: return "Too Many Requests";
        case 500: return "Internal Server Error"; case 503: return "Service Unavailable"; default: return "OK";
    }
}
static void hdr_val(const char *hdrs, const char *name, char *out, size_t cap) {
    out[0] = 0;
    size_t nl = strlen(name);
    for (const char *p = hdrs; p && *p;) {
        const char *e = strstr(p, "\r\n");
        if (!e) break;
        if ((size_t)(e - p) > nl && p[nl] == ':' && !strncasecmp_(p, name, nl)) {
            const char *v = p + nl + 1;
            while (*v == ' ') v++;
            size_t k = (size_t)(e - v) < cap - 1 ? (size_t)(e - v) : cap - 1;
            memcpy(out, v, k); out[k] = 0;
            return;
        }
        p = e + 2;
    }
}
static void conn_thread(void *arg) {
    sock_t s = (sock_t)(intptr_t)arg;
    char *buf = malloc(HDR_MAX + 1);
    if (!buf) { CLOSESOCK(s); return; }
    for (int served = 0; served < 1000 && !g_stop; served++) {
        size_t got = 0;
        char *he = NULL;
        while (!he) {
            if (got >= HDR_MAX) goto done;
            int k = (int)recv(s, buf + got, (int)(HDR_MAX - got), 0);
            if (k <= 0) goto done;
            got += (size_t)k; buf[got] = 0;
            he = strstr(buf, "\r\n\r\n");
        }
        http_req rq; memset(&rq, 0, sizeof(rq));
        char *line_end = strstr(buf, "\r\n");
        char target[6144] = "", version[16] = "";
        *line_end = 0;
        if (sscanf(buf, "%7s %6143s %15s", rq.method, target, version) != 3) goto done;
        char *hdrs = line_end + 2;
        he[2] = 0;                                         /* antetele se termina cu un singur \r\n */
        char *q = strchr(target, '?');
        if (q) { *q = 0; snprintf(rq.query, sizeof(rq.query), "%s", q + 1); }
        http_urldecode(target, strlen(target), rq.path, sizeof(rq.path));
        hdr_val(hdrs, "Host", rq.host, sizeof(rq.host));
        hdr_val(hdrs, "Origin", rq.origin, sizeof(rq.origin));
        hdr_val(hdrs, "Content-Type", rq.content_type, sizeof(rq.content_type));
        hdr_val(hdrs, "X-BitShrink-Token", rq.token, sizeof(rq.token));
        hdr_val(hdrs, "Cookie", rq.cookie, sizeof(rq.cookie));
        hdr_val(hdrs, "X-BitShrink", rq.custom, sizeof(rq.custom));
        char cl[32], conn[32];
        hdr_val(hdrs, "Content-Length", cl, sizeof(cl));
        hdr_val(hdrs, "Connection", conn, sizeof(conn));
        rq.keep_alive = strcmp(version, "HTTP/1.0") && strncasecmp_(conn, "close", 5);
        size_t clen = cl[0] ? (size_t)strtoull(cl, NULL, 10) : 0;
        size_t have = got - (size_t)(he + 4 - buf);
        http_res rs; memset(&rs, 0, sizeof(rs));
        if (clen > BS_HTTP_MAX_BODY) { res_error(&rs, 413, "Fisierul depaseste limita aplicatiei"); rq.keep_alive = 0; goto reply; }
        if (clen) {
            rq.body = malloc(clen);
            if (!rq.body) { res_error(&rs, 413, "Memorie insuficienta pentru fisier"); rq.keep_alive = 0; goto reply; }
            size_t k = have < clen ? have : clen;
            memcpy(rq.body, he + 4, k);
            while (k < clen) {
                int r = (int)recv(s, (char *)rq.body + k, (int)((clen - k) > (1u << 30) ? (1u << 30) : (clen - k)), 0);
                if (r <= 0) { free(rq.body); goto done; }
                k += (size_t)r;
            }
            rq.body_len = clen;
        }
        g_handler(&rq, &rs, g_ctx);
    reply:
        free(rq.body);
        {
            const uint8_t *body = rs.static_body ? rs.static_body : rs.body.p;
            size_t blen = rs.static_body ? rs.static_len : rs.body.n;
            bs_buf h = {0};
            bs_buf_printf(&h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%s%s",
                          rs.status ? rs.status : 200, reason(rs.status), rs.content_type[0] ? rs.content_type : "application/octet-stream",
                          blen, SEC_HEADERS, rq.keep_alive ? "Connection: keep-alive\r\n" : "Connection: close\r\n");
            if (rs.disposition[0]) bs_buf_printf(&h, "Content-Disposition: %s\r\n", rs.disposition);
            bs_buf_printf(&h, "Cache-Control: %s\r\n\r\n", rs.cache ? "max-age=60" : "no-store");
            int bad = send_all(s, h.p, h.n) || (blen && strcmp(rq.method, "HEAD") && send_all(s, body, blen));
            bs_buf_free(&h);
            bs_buf_free(&rs.body);
            if (bad || !rq.keep_alive) goto done;
        }
    }
done:
    free(buf);
    CLOSESOCK(s);
}
static void accept_thread(void *arg) {
    (void)arg;
    while (!g_stop) {
        struct sockaddr_in a; socklen_t al = sizeof(a);
        sock_t c = accept(g_listen, (struct sockaddr *)&a, &al);
        if (c == BADSOCK) { if (g_stop) break; plat_sleep_ms(10); continue; }
        if (a.sin_addr.s_addr != htonl(INADDR_LOOPBACK)) { CLOSESOCK(c); continue; }   /* doar conexiuni locale */
        int one = 1;
        setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
        if (plat_spawn(conn_thread, (void *)(intptr_t)c)) CLOSESOCK(c);
    }
}
int http_start(http_handler h, void *ctx) {
#if defined(_WIN32)
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return -1;
#endif
    g_handler = h; g_ctx = ctx;
    g_listen = socket(AF_INET, SOCK_STREAM, 0);
    if (g_listen == BADSOCK) return -1;
    struct sockaddr_in a; memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = 0;
    if (bind(g_listen, (struct sockaddr *)&a, sizeof(a)) || listen(g_listen, 64)) { CLOSESOCK(g_listen); return -1; }
    socklen_t al = sizeof(a);
    getsockname(g_listen, (struct sockaddr *)&a, &al);
    if (plat_spawn(accept_thread, NULL)) return -1;
    return ntohs(a.sin_port);
}
void http_stop(void) {
    g_stop = 1;
    if (g_listen != BADSOCK) CLOSESOCK(g_listen);
}
