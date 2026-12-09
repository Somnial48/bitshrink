/* Tipuri interne ale libbitshrink: nucleul de algoritmi, registrul, arhiva. */
#ifndef BS_INTERNAL_H
#define BS_INTERNAL_H

#include "bitshrink.h"

typedef int64_t i64;
typedef uint8_t u8;

/* ------------------------------------------------------------ nucleul (../bitshrink_core.c) */
typedef struct { int32_t start, length; float bits; int32_t kind; } bs_seg;
enum { BS_K_LITERAL, BS_K_COPY, BS_K_RUN, BS_K_PHRASE, BS_K_BYTE };
i64 bs_rle_compress(const u8 *d, i64 n, u8 *out, i64 cap, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats);
i64 bs_rle_decompress(const u8 *c, i64 m, u8 *out, i64 out_len);
i64 bs_lzw_compress(const u8 *d, i64 n, u8 *out, i64 cap, int max_bits, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats);
i64 bs_lzw_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int max_bits);
i64 bs_lz77_compress(const u8 *d, i64 n, u8 *out, i64 cap, int window_bits, int effort, int nice, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats);
i64 bs_lz77_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int window_bits);
i64 bs_arith_compress(const u8 *d, i64 n, u8 *out, i64 cap, int order, int shift, int ctx_bits, int B, bs_seg *seg, i64 seg_cap, i64 *seg_n);
i64 bs_arith_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int order, int shift, int ctx_bits, int B);
void bs_mtf_forward(const u8 *d, i64 n, u8 *out);
void bs_mtf_inverse(const u8 *d, i64 n, u8 *out);
i64 bs_bwt_forward(const u8 *d, i64 n, u8 *out, i64 *primary);
i64 bs_bwt_inverse(const u8 *l, i64 n, i64 primary, u8 *out);
i64 bs_med(const u8 *d, i64 n, u8 *out, i64 h, i64 w, int inverse);
i64 bs_mc_forward(const u8 *d, i64 f, i64 c, i64 h, i64 w, int bs, int range, u8 *res, signed char *mv);
i64 bs_mc_inverse(const u8 *res, i64 f, i64 c, i64 h, i64 w, int bs, const signed char *mv, i64 mv_n, u8 *out);
i64 bs_cm_compress(const u8 *d, i64 n, u8 *out, i64 cap, int mem_bits, int stride, bs_seg *seg, i64 seg_cap, i64 *seg_n);
i64 bs_cm_decompress(const u8 *c, i64 m_len, u8 *out, i64 out_len, int mem_bits, int stride);
i64 bs_la_compress(const u8 *d, i64 n, u8 *out, i64 cap, int window_bits, int effort, int nice, int passes, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats);
i64 bs_la_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int window_bits);
i64 bs_sca_compress(const u8 *d, i64 n, u8 *out, i64 cap, int mem_bits, int stride, int mode, int effort, int passes, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats);
i64 bs_sca_decompress(const u8 *c, i64 m_len, u8 *out, i64 out_len, int mem_bits, int stride, int mode);
i64 bs_sca2_compress(const u8 *d, i64 n, u8 *out, i64 cap, int mem_bits, int stride, int mode, int effort, int passes, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats);
i64 bs_sca2_decompress(const u8 *c, i64 m_len, u8 *out, i64 out_len, int mem_bits, int stride, int mode);
void bs_set_threads(int n);

/* ------------------------------------------------------------ parametri */
#define BS_MAXP 8
typedef struct {
    const char *name, *label, *help;
    i64 def, min, max;             /* parametri intregi */
    const char *sdef;              /* != NULL: parametru text cu alegeri */
    const char *const *schoices;   /* alegeri text (terminate cu NULL) */
    const i64 *ichoices; int nich; /* alegeri intregi */
} bs_param;
typedef struct { i64 v[BS_MAXP]; const char *s[BS_MAXP]; } bs_vals;

/* ------------------------------------------------------------ algoritmi */
typedef struct {
    i64 n_stats; i64 stats[8];
    bs_seg *seg; i64 seg_cap, seg_n;
    int want_verify, verified;      /* SCA 2+: verificarea inclusa (decodare in paralel, octet cu octet) */
} bs_cres;
typedef struct bs_algo {
    const char *key, *name, *family, *description, *why;
    const bs_param *params; int np;
    const char *const *stat_names;  /* numele statisticilor, in ordinea din nucleu */
    int (*compress)(const struct bs_algo *a, const u8 *d, i64 n, const bs_vals *p, bs_buf *out, bs_cres *r);
    int (*decompress)(const struct bs_algo *a, const u8 *c, i64 m, const bs_vals *p, u8 *out, i64 out_len);
    i64 (*max_decoded)(i64 comp_len, const bs_vals *p);
    const char *legacy_key; i64 legacy_val;      /* parametru adaugat ulterior: valoarea pentru arhivele vechi */
} bs_algo;

typedef struct bs_transform {
    const char *key, *name, *shortname, *description;
    unsigned kinds;                 /* 1 = file, 2 = image, 4 = video */
    const bs_param *params; int np;
    /* shape: dimensiunile din meta (sau NULL); info: iesire (forward) / intrare (inverse) */
    int (*forward)(const u8 *d, i64 n, const i64 *shape, int nd, const bs_vals *p, bs_buf *out, bj *info, char *err);
    int (*inverse)(const u8 *d, i64 n, const i64 *shape, int nd, const bs_vals *p, const bj *info, bs_buf *out, char *err);
} bs_transform;

extern const bs_algo BS_ALGOS[];
extern const int BS_NALGOS;
extern const bs_transform BS_TRANSFORMS[];
extern const int BS_NTRANSFORMS;
const bs_algo *bs_find_algo(const char *key);
const bs_transform *bs_find_transform(const char *key);
/* given (obiect JSON sau NULL) peste valorile implicite; err primeste mesajul (ca in Python) */
int bs_resolve(const bs_param *spec, int np, const bj *given, bs_vals *out, char *err);
bj *bs_vals_json(const bs_param *spec, int np, const bs_vals *v);
int bs_kind_bit(const char *kind);

#define BS_ERRLEN 256
#define BS_ERR_VERIFY (-6)
#endif
