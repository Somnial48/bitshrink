/* libbitshrink: tot ce face aplicatia BitShrink, in C, fara Python si fara biblioteci externe.
 *
 *   bs_crypto.c   SHA-256, HMAC-SHA-256, scrypt, octeti aleatori
 *   bs_json.c     JSON (antetul arhivelor, API-ul aplicatiei)
 *   bs_registry.c algoritmii si transformarile, cu parametrii lor (aceleasi chei ca in Python)
 *   bs_archive.c  formatul .bshk v3 (citeste si v2): comprimare, decomprimare, verificare
 *   bs_detect.c   tipul real al unui fisier, dupa continut
 *   bs_advisor.c  recomandarea masurata a metodei
 *   bs_quick.c    actiunile „ca un arhivator”: fisier/folder -> .bshk langa el si invers
 *   bs_trace.c    urma „bit cu bit” a codorului aritmetic, pentru animatie
 * Algoritmii insisi sunt in ../bitshrink_core.c (acelasi nucleu folosit si de versiunea Python).
 *
 * Fara Huffman si fara Deflate nicaieri: exporturile PNG/ZIP folosesc doar blocuri necomprimate. */
#ifndef BITSHRINK_H
#define BITSHRINK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BS_VERSION "3.0.0"

/* ------------------------------------------------------------ tampon care creste */
typedef struct { uint8_t *p; size_t n, cap; } bs_buf;
int bs_buf_put(bs_buf *b, const void *d, size_t n);
int bs_buf_putc(bs_buf *b, int c);
int bs_buf_printf(bs_buf *b, const char *fmt, ...);
void bs_buf_free(bs_buf *b);

/* ------------------------------------------------------------ criptografie */
typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t fill; } bs_sha256;
typedef struct { bs_sha256 in, out; } bs_hmac;
void bs_sha256_init(bs_sha256 *s);
void bs_sha256_update(bs_sha256 *s, const void *data, size_t n);
void bs_sha256_final(bs_sha256 *s, uint8_t out[32]);
void bs_sha256_buf(const void *data, size_t n, uint8_t out[32]);
void bs_hmac_init(bs_hmac *h, const uint8_t *key, size_t klen);
void bs_hmac_update(bs_hmac *h, const void *d, size_t n);
void bs_hmac_final(bs_hmac *h, uint8_t out[32]);
void bs_hmac_buf(const uint8_t *key, size_t klen, const void *d, size_t n, uint8_t out[32]);
int bs_scrypt(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint8_t out[32]);
int bs_random(void *out, size_t n);
int bs_ct_equal(const uint8_t *a, const uint8_t *b, size_t n);
void bs_hex(const uint8_t *d, size_t n, char *out);          /* out: 2n+1 caractere */

/* ------------------------------------------------------------ JSON */
typedef enum { BJ_NULL, BJ_BOOL, BJ_NUM, BJ_STR, BJ_ARR, BJ_OBJ } bj_type;
typedef struct bj {
    bj_type t;
    int b;                 /* BJ_BOOL */
    int isint;             /* BJ_NUM: numar intreg exact */
    int64_t i; double num; /* BJ_NUM */
    char *s; size_t slen;  /* BJ_STR (UTF-8, terminat cu 0) */
    struct bj **items; char **keys; size_t n, cap;     /* BJ_ARR, BJ_OBJ */
} bj;
void bs_header_defaults(bj *h);                          /* campurile omise din antetul .bshk -> valorile implicite */
bj *bj_parse(const char *s, size_t n);                   /* NULL daca e invalid; adancime si marime limitate */
void bj_free(bj *v);
bj *bj_get(const bj *obj, const char *key);              /* NULL daca lipseste sau nu e obiect */
const char *bj_str(const bj *v);                          /* NULL daca nu e text */
int bj_int(const bj *v, int64_t *out);                    /* 0 daca e intreg exact */
bj *bj_obj(void);
bj *bj_arr(void);
bj *bj_s(const char *s);
bj *bj_sn(const char *s, size_t n);
bj *bj_i(int64_t v);
bj *bj_d(double v);
bj *bj_bool(int v);
bj *bj_null(void);
bj *bj_set(bj *obj, const char *key, bj *v);              /* inlocuieste cheia existenta; intoarce v */
bj *bj_push(bj *arr, bj *v);
bj *bj_clone(const bj *v);
int bj_dump(const bj *v, bs_buf *out);                    /* compact, UTF-8 */
char *bj_dumps(const bj *v);                              /* sir alocat, terminat cu 0 */

/* ------------------------------------------------------------ configuratie si arhive */
#define BS_MAX_CHAIN 16
typedef struct {
    char algo[32];
    bj *params;                                           /* obiect sau NULL */
    int nchain;
    struct { char key[32]; bj *params; } chain[BS_MAX_CHAIN];
} bs_config;
int bs_config_from_json(const bj *d, bs_config *c, char *err);   /* {"algo","params","chain":[[cheie,{...}],...]} */
bj *bs_config_json(const bs_config *c);
void bs_config_simple(bs_config *c, const char *algo);
void bs_config_free(bs_config *c);
char *bs_config_label(const bs_config *c);                /* ca Config.label din Python */

typedef struct bs_seg_pub { int32_t start, length; float bits; int32_t kind; } bs_seg_pub;
typedef struct {
    bs_buf archive;                                       /* arhiva completa (.bshk) */
    int64_t raw_len, payload_len;
    double t_transform, t_compress, t_decompress;
    int verified;
    int64_t stats[8]; int nstats;
    bs_seg_pub *seg; int64_t seg_n;                       /* deciziile pe primii trace_limit octeti */
    char err[256];
    int inner_ok;                                         /* fluxul algoritmului a fost deja decodat si comparat */
    bs_buf inner;                                         /* intrarea algoritmului (dupa transformari), daca difera de date */
} bs_run_result;
typedef struct {
    uint8_t *data; int64_t n;
    char kind[8], name[256], fidelity[8];
    bj *meta, *header;
    double seconds;
} bs_restored;
/* kind: "file" (meta poate fi NULL); password poate fi NULL; trace_limit = 0 fara urma */
int bs_archive_compress(const uint8_t *data, int64_t n, const char *kind, const bj *meta, const char *name,
                        const bs_config *cfg, const char *password, int64_t trace_limit, bs_run_result *r);
int bs_archive_decompress(const uint8_t *blob, int64_t len, const char *password, int64_t max_output,
                          bs_restored *out, char *err);
/* ca bs_archive_compress, dar cu verificarea inclusa (SCA 2+: fluxul e decodat in paralel cu codarea si comparat
 * octet cu octet); daca r->inner_ok, verificarea finala se face cu bs_archive_verify_known (fara a doua decodare) */
int bs_archive_compress_ex(const uint8_t *data, int64_t n, const char *kind, const bj *meta, const char *name,
                           const bs_config *cfg, const char *password, int64_t trace_limit, int inner, bs_run_result *r);
/* verificarea completa a unei arhive (antet, eticheta SHA-256/HMAC, limite, transformari inverse, SHA-256 al
 * originalului), cu fluxul algoritmului deja decodat si verificat: payload = intrarea algoritmului */
int bs_archive_verify_known(const uint8_t *blob, int64_t len, const char *password, const uint8_t *payload, int64_t pn,
                            bs_restored *out, char *err);
/* comprimare + verificare completa, cu verificarea inclusa unde se poate (mai rapid, acelasi rezultat) */
int bs_compress_verified(const uint8_t *data, int64_t n, const char *name, const bs_config *cfg, const char *password,
                         bs_run_result *r, char *err);
/* comprimare + decomprimare + verificare; nu esueaza: eroarea ajunge in r->err */
void bs_run(const uint8_t *data, int64_t n, const char *name, const bs_config *cfg, const char *password,
            int64_t trace_limit, bs_run_result *r);
void bs_run_free(bs_run_result *r);
void bs_restored_free(bs_restored *r);
/* fisierul restaurat: octetii originali, PNG necomprimat (imagine) sau ZIP necomprimat cu cadre BMP (video) */
int bs_restored_file(const bs_restored *r, bs_buf *out, char *name, size_t name_cap, char *err);
int bs_read_header(const uint8_t *blob, int64_t len, bj **header, int *version, int *keyed, char *err);
void bs_safe_name(const char *in, char *out, size_t cap);
double bs_now(void);
uint32_t bs_crc32(uint32_t crc, const void *d, size_t n);
/* ZIP cu metoda STORED (fara Deflate/Huffman) */
typedef struct { bs_buf out; bs_buf central; int count; } bs_zip;
int bs_zip_add(bs_zip *z, const char *name, const void *data, size_t n);
int bs_zip_finish(bs_zip *z);                            /* rezultatul in z->out */
#define BS_MAGIC "BSHK"
#define BS_MAX_OUTPUT ((int64_t)2 << 30)

#ifdef __cplusplus
}
#endif
#endif
