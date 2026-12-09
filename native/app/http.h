/* Server HTTP/1.1 minimal, doar pe 127.0.0.1, pentru interfata aplicatiei. */
#ifndef BS_HTTP_H
#define BS_HTTP_H

#include "bitshrink.h"

typedef struct {
    char method[8], path[2048], query[4096];
    char host[256], origin[256], content_type[256], token[128], cookie[1024], custom[16];
    uint8_t *body; size_t body_len;
    int keep_alive;
} http_req;

typedef struct {
    int status;
    char content_type[96];
    char disposition[512];                      /* Content-Disposition (descarcari) */
    bs_buf body;
    const uint8_t *static_body; size_t static_len;  /* raspuns din memoria programului (fisierele interfetei) */
    int cache;                                  /* fisierele interfetei: pot fi tinute in cache */
} http_res;

/* un camp dintr-un formular multipart */
typedef struct { char name[64], filename[512]; const uint8_t *data; size_t len; } http_part;
int http_multipart(const http_req *r, http_part *parts, int max);
const http_part *http_part_get(const http_part *parts, int n, const char *name);
char *http_part_str(const http_part *p);        /* text alocat (NULL daca lipseste) */
int http_query(const char *query, const char *key, char *out, size_t cap);   /* 0 daca exista */
void http_urldecode(const char *in, size_t n, char *out, size_t cap);

typedef void (*http_handler)(const http_req *req, http_res *res, void *ctx);
/* porneste serverul pe un port liber; intoarce portul sau -1 */
int http_start(http_handler h, void *ctx);
void http_stop(void);

void res_json(http_res *r, int status, const bj *v);
void res_error(http_res *r, int status, const char *detail);
void res_bytes(http_res *r, const char *ctype, const void *d, size_t n);

#endif
