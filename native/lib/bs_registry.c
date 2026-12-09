/* Registrul algoritmilor si transformarilor: aceleasi chei, parametri, valori implicite si limite
 * ca in versiunea Python (bitshrink/algorithms, bitshrink/transforms), ca arhivele sa circule in ambele sensuri.
 * Cheile sunt scrise in arhive: nu se redenumesc. */
#include "bs_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ parametri */
int bs_kind_bit(const char *kind) {
    return !kind ? 0 : !strcmp(kind, "file") ? 1 : !strcmp(kind, "image") ? 2 : !strcmp(kind, "video") ? 4 : 0;
}
static int pidx(const bs_param *spec, int np, const char *name) {
    for (int i = 0; i < np; i++) if (!strcmp(spec[i].name, name)) return i;
    return -1;
}
int bs_resolve(const bs_param *spec, int np, const bj *given, bs_vals *out, char *err) {
    memset(out, 0, sizeof(*out));
    if (given && given->t != BJ_OBJ) { snprintf(err, BS_ERRLEN, "Parametrii trebuie sa fie un obiect"); return -1; }
    for (size_t k = 0; given && k < given->n; k++)
        if (pidx(spec, np, given->keys[k]) < 0) { snprintf(err, BS_ERRLEN, "Parametri necunoscuti: ['%s']", given->keys[k]); return -1; }
    for (int i = 0; i < np; i++) {
        const bs_param *p = &spec[i];
        const bj *g = given ? bj_get(given, p->name) : NULL;
        if (p->sdef) {
            const char *s = g ? bj_str(g) : p->sdef;
            int ok = 0;
            for (int c = 0; s && p->schoices[c]; c++) if (!strcmp(s, p->schoices[c])) { out->s[i] = p->schoices[c]; out->v[i] = c; ok = 1; }
            if (!ok) { snprintf(err, BS_ERRLEN, "Valoare invalida pentru '%s'", p->label); return -1; }
            continue;
        }
        i64 v = p->def;
        if (g) {
            if (g->t != BJ_NUM) { snprintf(err, BS_ERRLEN, "Valoare invalida pentru '%s'", p->label); return -1; }
            if (g->isint) v = g->i;
            else if (g->num == floor(g->num) && fabs(g->num) < 9e15) v = (i64)g->num;
            else { snprintf(err, BS_ERRLEN, "Valoare invalida '%g' pentru '%s'", g->num, p->label); return -1; }
        }
        if (p->nich) {
            int ok = 0;
            for (int c = 0; c < p->nich; c++) if (p->ichoices[c] == v) ok = 1;
            if (!ok) { snprintf(err, BS_ERRLEN, "Valoare invalida '%lld' pentru '%s'", (long long)v, p->label); return -1; }
        } else {
            if (v < p->min) { snprintf(err, BS_ERRLEN, "'%s' trebuie >= %lld", p->label, (long long)p->min); return -1; }
            if (v > p->max) { snprintf(err, BS_ERRLEN, "'%s' trebuie <= %lld", p->label, (long long)p->max); return -1; }
        }
        out->v[i] = v;
    }
    return 0;
}
bj *bs_vals_json(const bs_param *spec, int np, const bs_vals *v) {
    bj *o = bj_obj();
    for (int i = 0; o && i < np; i++) bj_set(o, spec[i].name, spec[i].sdef ? bj_s(v->s[i]) : bj_i(v->v[i]));
    return o;
}

/* ------------------------------------------------------------ algoritmi: adaptoare spre nucleu */
#define P(i) ((int)p->v[i])
static int grow_run(const u8 *d, i64 n, bs_buf *out, bs_cres *r, int which, const bs_vals *p);
static i64 call_compress(int which, const u8 *d, i64 n, u8 *o, i64 cap, const bs_vals *p, bs_cres *r) {
    bs_seg *sg = r ? r->seg : NULL; i64 sc = r ? r->seg_cap : 0, *sn = r ? &r->seg_n : NULL, dummy = 0;
    i64 *st = r ? r->stats : NULL, stt[8];
    if (!sn) sn = &dummy;
    if (!st) st = stt;
    switch (which) {
        case 0: return bs_rle_compress(d, n, o, cap, sg, sc, sn, st);
        case 1: return bs_lzw_compress(d, n, o, cap, P(0), sg, sc, sn, st);
        case 2: return bs_lz77_compress(d, n, o, cap, P(0), P(1), P(2), sg, sc, sn, st);
        case 3: return bs_arith_compress(d, n, o, cap, P(0), P(1), P(2), P(3), sg, sc, sn);
        case 4: return bs_cm_compress(d, n, o, cap, P(0), P(1), sg, sc, sn);
        case 5: return bs_la_compress(d, n, o, cap, P(0), P(1), P(2), P(3), sg, sc, sn, st);
        case 6: if (P(5) >= 2) {                         /* SCA 2+: cu verificarea inclusa, daca se cere */
                    int vf = r && r->want_verify;
                    i64 k = bs_sca2_compress(d, n, o, cap, P(1), P(2), (int)p->v[0] | (P(5) == 3 ? 0x30 : P(5) == 4 ? 0x40 : 0) | (vf ? 0x100 : 0), P(3), P(4), sg, sc, sn, st);
                    if (r) r->verified = vf && k >= 0;
                    return k;
                }
                return bs_sca_compress(d, n, o, cap, P(1), P(2), (int)p->v[0], P(3), P(4), sg, sc, sn, st);
    }
    return -4;
}
static int grow_run(const u8 *d, i64 n, bs_buf *out, bs_cres *r, int which, const bs_vals *p) {
    i64 cap = 3 * n + 4096;
    for (;;) {
        out->n = 0;
        if (out->cap < (size_t)cap + 1) {
            u8 *q = realloc(out->p, (size_t)cap + 1);
            if (!q) return -3;
            out->p = q; out->cap = (size_t)cap + 1;
        }
        if (r) r->seg_n = 0;
        i64 k = call_compress(which, d, n, out->p, cap, p, r);
        if (k == -1) { cap *= 4; continue; }
        if (k < 0) return (int)k;
        out->n = (size_t)k;
        return 0;
    }
}
static int which_of(const bs_algo *a) {
    static const char *const keys[] = {"rle-opt", "lzw-fp", "lz77-opt", "arith", "cm-mix", "lz-arith", "sca"};
    for (int i = 0; i < 7; i++) if (!strcmp(a->key, keys[i])) return i;
    return -1;
}
static int a_compress(const bs_algo *a, const u8 *d, i64 n, const bs_vals *p, bs_buf *out, bs_cres *r) {
    int w = which_of(a);
    if (r) r->n_stats = !strcmp(a->key, "sca") ? (p->v[5] >= 2 ? 4 : 3) : !strcmp(a->key, "lz-arith") ? 3 :
                         !strcmp(a->key, "lz77-opt") ? 5 : !strcmp(a->key, "rle-opt") || !strcmp(a->key, "lzw-fp") ? 2 : 0;
    return grow_run(d, n, out, r, w, p);
}
static int a_decompress(const bs_algo *a, const u8 *c, i64 m, const bs_vals *p, u8 *out, i64 ol) {
    i64 k;
    switch (which_of(a)) {
        case 0: k = bs_rle_decompress(c, m, out, ol); break;
        case 1: k = bs_lzw_decompress(c, m, out, ol, P(0)); break;
        case 2: k = bs_lz77_decompress(c, m, out, ol, P(0)); break;
        case 3: k = bs_arith_decompress(c, m, out, ol, P(0), P(1), P(2), P(3)); break;
        case 4: k = bs_cm_decompress(c, m, out, ol, P(0), P(1)); break;
        case 5: k = bs_la_decompress(c, m, out, ol, P(0)); break;
        case 6: k = P(5) >= 2 ? bs_sca2_decompress(c, m, out, ol, P(1), P(2), (int)p->v[0] | (P(5) == 3 ? 0x30 : P(5) == 4 ? 0x40 : 0))
                              : bs_sca_decompress(c, m, out, ol, P(1), P(2), (int)p->v[0]); break;
        default: return -4;
    }
    if (k < 0) return (int)k;
    return k == ol ? 0 : -2;
}
static int store_compress(const bs_algo *a, const u8 *d, i64 n, const bs_vals *p, bs_buf *out, bs_cres *r) {
    (void)a; (void)p;
    out->n = 0;
    if (bs_buf_put(out, d, (size_t)n)) return -3;
    if (r) {
        r->n_stats = 0; r->seg_n = 0;
        for (i64 i = 0; r->seg && i < n && i < r->seg_cap; i++) { r->seg[i].start = (int32_t)i; r->seg[i].length = 1; r->seg[i].bits = 8; r->seg[i].kind = BS_K_BYTE; r->seg_n++; }
    }
    return 0;
}
static int store_decompress(const bs_algo *a, const u8 *c, i64 m, const bs_vals *p, u8 *out, i64 ol) {
    (void)a; (void)p;
    if (m != ol) return -2;
    if (ol) memcpy(out, c, (size_t)ol);
    return 0;
}
static i64 md_rle(i64 c, const bs_vals *p) { (void)p; return c * 65 + 129; }
static i64 md_lzw(i64 c, const bs_vals *p) {
    i64 k = c + 1, a = k * (k + 1) / 2, b = k << p->v[0];
    if (k > 3000000000LL) a = (i64)1 << 62;
    return (a < b ? a : b) + 1024;
}
static i64 md_lz77(i64 c, const bs_vals *p) { (void)p; return c * 90 + 258; }
static i64 md_arith(i64 c, const bs_vals *p) {
    double one = (double)((i64)1 << p->v[3]);
    double floor_bits = 8 * -log2(1 - (double)(((i64)1 << p->v[1]) - 1) / one);
    return (i64)((double)(c + 8) * 8 / floor_bits) + 1024;
}
static i64 md_cm(i64 c, const bs_vals *p) { (void)p; return (c + 8) * 3200 + 1024; }
static i64 md_la(i64 c, const bs_vals *p) { (void)p; return (c + 8) * 20000 + 1024; }
static i64 md_sca(i64 c, const bs_vals *p) { (void)p; return (c + 8) * 500000 + 1024; }
static i64 md_store(i64 c, const bs_vals *p) { (void)p; return c; }

static const i64 ORD[] = {0, 1, 2}, VER[] = {1, 2, 3, 4};
static const char *const MODES[] = {"maxim", "rapid", NULL};
static const bs_param P_ARITH[] = {
    {"order", "Ordinul modelului", "Cati octeti anteriori formeaza contextul.", 1, 0, 2, NULL, NULL, ORD, 3},
    {"shift", "Viteza de adaptare", "Mai mic = invata mai repede, mai zgomotos.", 5, 2, 8, NULL, NULL, NULL, 0},
    {"ctx_bits", "Biti context (ordin 2)", "Numarul de contexte pentru ordinul 2 = 2^ctx_bits.", 12, 8, 16, NULL, NULL, NULL, 0},
    {"prec_bits", "Precizie (biti)", "Rezolutia probabilitatilor.", 15, 11, 15, NULL, NULL, NULL, 0}};
static const bs_param P_CM[] = {
    {"mem_bits", "Memorie (biti)", "Intrari per tabel = 2^mem_bits (4 octeti fiecare).", 22, 16, 26, NULL, NULL, NULL, 0},
    {"stride", "Distanta 2D", "Latimea randului (imagini, tabele binare); 0 = date liniare.", 0, 0, 1 << 24, NULL, NULL, NULL, 0}};
static const bs_param P_LZ77[] = {
    {"window_bits", "Fereastra (biti)", "Distanta maxima = 2^window_bits octeti.", 16, 10, 20, NULL, NULL, NULL, 0},
    {"effort", "Efort de cautare", "Cati candidati se verifica pe pozitie.", 16, 1, 256, NULL, NULL, NULL, 0},
    {"nice_len", "Lungime 'suficienta'", "Peste ea nu se mai cauta in interiorul copierii (viteza).", 96, 16, 258, NULL, NULL, NULL, 0}};
static const bs_param P_LA[] = {
    {"window_bits", "Fereastra (biti)", "Distanta maxima = 2^window_bits octeti.", 24, 12, 30, NULL, NULL, NULL, 0},
    {"effort", "Efort de cautare", "Candidati verificati pe pozitie.", 48, 1, 1024, NULL, NULL, NULL, 0},
    {"nice_len", "Lungime 'suficienta'", "Peste ea se pastreaza un singur candidat lung (viteza).", 128, 8, 273, NULL, NULL, NULL, 0},
    {"passes", "Treceri", "De cate ori se recalculeaza drumul cu preturi noi.", 2, 1, 6, NULL, NULL, NULL, 0}};
static const bs_param P_LZW[] = {
    {"max_bits", "Biti maximi pe cod", "Dimensiunea maxima a dictionarului = 2^max_bits.", 16, 10, 20, NULL, NULL, NULL, 0}};
static const bs_param P_SCA[] = {
    {"mod", "Mod", "maxim: modelul invata si din copieri. rapid: sare peste copieri (decodare mai rapida).", 0, 0, 0, "maxim", MODES, NULL, 0},
    {"mem_bits", "Memorie (biti)", "Intrari per tabel al modelului = 2^mem_bits.", 22, 16, 26, NULL, NULL, NULL, 0},
    {"stride", "Distanta 2D", "Latimea randului (imagini, tabele binare); 0 = date liniare.", 0, 0, 1 << 24, NULL, NULL, NULL, 0},
    {"effort", "Efort de cautare", "Candidati de copiere verificati pe pozitie.", 64, 1, 4096, NULL, NULL, NULL, 0},
    {"passes", "Treceri", "De cate ori se recalculeaza drumul minim cu preturi noi.", 3, 1, 8, NULL, NULL, NULL, 0},
    {"versiune", "Versiune", "4: plus o retea neuronala mica (experimental, mai lent); 3: plus coloane de tabel si perechi de cuvinte; 2: model paralel; 1: fluxul initial.", 3, 1, 4, NULL, NULL, VER, 4}};

const bs_algo BS_ALGOS[] = {
    {"arith", "Aritmetic", "Statistic", "Codare aritmetica adaptiva cu model de context de ordin 0/1/2; fara parsing.",
     "Nu ia decizii de segmentare deloc: fiecare octet primeste exact costul dat de probabilitatea lui, deci nu exista nici greedy, nici Huffman.",
     P_ARITH, 4, NULL, a_compress, a_decompress, md_arith, NULL, 0},
    {"cm-mix", "Context mixing", "Statistic", "Modele de ordin 0-6, cuvinte, vecini 2D si potriviri, amestecate logistic; cel mai bun raport.",
     "Nu ia decizii de parsare: fiecare bit e prezis de toate modelele simultan, iar costul este -log2(p). Nu construieste niciun cod de tip Huffman.",
     P_CM, 2, NULL, a_compress, a_decompress, md_cm, NULL, 0},
    {"lz77-opt", "LZ77-optim", "Dictionar", "Copieri (lungime, distanta) din fereastra glisanta; parsing bit-optimal (drum minim in DAG).",
     "Greedy ia mereu cea mai lunga potrivire. Aici fiecare literal/copiere are costul ei in biti si se alege drumul cu cei mai putini biti pe tot fisierul.",
     P_LZ77, 3, NULL, a_compress, a_decompress, md_lz77, NULL, 0},
    {"lz-arith", "LZ-aritmetic", "Dictionar", "Copieri si repetari de distante, parsing prin drum minim iterat, codare aritmetica adaptiva.",
     "Nu ia cea mai lunga potrivire: toate alegerile sunt muchii intr-un graf, iar drumul de cost minim, recalculat cu preturi actualizate, decide parsarea.",
     P_LA, 4, NULL, a_compress, a_decompress, md_la, NULL, 0},
    {"lzw-fp", "LZW-FP", "Dictionar", "Dictionar de fraze construit din date; flexible parsing (lookahead de o fraza).",
     "LZW greedy ia mereu cea mai lunga fraza. Flexible parsing alege fraza dupa care URMATOAREA ajunge cel mai departe (lookahead de o fraza, nu un optim garantat).",
     P_LZW, 1, NULL, a_compress, a_decompress, md_lzw, NULL, 0},
    {"rle-opt", "RLE-optim", "Repetitii", "Blocuri de repetitie (2 octeti) si blocuri literale; segmentarea cu cost total minim.",
     "RLE greedy codeaza orice repetitie imediat si poate dubla fisierul. Aici programarea dinamica alege, pe tot fisierul, unde merita repetitie si unde bloc literal.",
     NULL, 0, NULL, a_compress, a_decompress, md_rle, NULL, 0},
    {"sca", "SCA", "Hibrid", "Sandu-Costea-Alex: predictie statistica si copieri, arbitrate prin drum minim cu costuri exacte in biti; totul codat aritmetic.",
     "Nicio potrivire nu e luata pentru ca e cea mai lunga. Fiecare octet are costul lui sub modelul statistic, fiecare copiere are pretul jetonului, iar drumul de cost minim pe tot blocul decide. Nu exista coduri Huffman: fiecare bit costa -log2(p).",
     P_SCA, 6, NULL, a_compress, a_decompress, md_sca, "versiune", 1},
    {"store", "Stocare (referinta)", "Referinta", "Copiaza datele neschimbate: linia de baza fata de care se compara ceilalti.",
     "Nu ia nicio decizie.", NULL, 0, NULL, store_compress, store_decompress, md_store, NULL, 0},
};
const int BS_NALGOS = (int)(sizeof(BS_ALGOS) / sizeof(BS_ALGOS[0]));
const bs_algo *bs_find_algo(const char *key) {
    for (int i = 0; key && i < BS_NALGOS; i++) if (!strcmp(BS_ALGOS[i].key, key)) return &BS_ALGOS[i];
    return NULL;
}

/* ------------------------------------------------------------ transformari */
static int need(bs_buf *o, i64 n) {
    o->n = 0;
    if (o->cap < (size_t)n + 1) { u8 *q = realloc(o->p, (size_t)n + 1); if (!q) return -1; o->p = q; o->cap = (size_t)n + 1; }
    o->n = (size_t)n;
    return 0;
}
static int hw(const i64 *shape, int nd, i64 n, i64 *h, i64 *w, char *err) {
    if (!shape || nd < 2) { snprintf(err, BS_ERRLEN, "Transformarea cere dimensiunile imaginii"); return -1; }
    *h = shape[nd - 2]; *w = shape[nd - 1];
    if (*h <= 0 || *w <= 0 || n % (*h * *w)) { snprintf(err, BS_ERRLEN, "Dimensiuni invalide"); return -1; }
    return 0;
}
static int f_delta(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) {
    (void)s; (void)nd; (void)p; (void)info; (void)err;
    if (need(o, n)) return -3;
    for (i64 i = 0; i < n; i++) o->p[i] = (u8)(d[i] - (i ? d[i - 1] : 0));
    return 0;
}
static int i_delta(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) {
    (void)s; (void)nd; (void)p; (void)info; (void)err;
    if (need(o, n)) return -3;
    u8 acc = 0;
    for (i64 i = 0; i < n; i++) o->p[i] = acc = (u8)(acc + d[i]);
    return 0;
}
static int f_dstride(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) {
    (void)s; (void)nd; (void)info; (void)err;
    i64 st = p->v[0];
    if (need(o, n)) return -3;
    for (i64 i = 0; i < n; i++) o->p[i] = (u8)(d[i] - (i >= st ? d[i - st] : 0));
    return 0;
}
static int i_dstride(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) {
    (void)s; (void)nd; (void)info; (void)err;
    i64 st = p->v[0];
    if (need(o, n)) return -3;
    for (i64 i = 0; i < n; i++) o->p[i] = (u8)(d[i] + (i >= st ? o->p[i - st] : 0));
    return 0;
}
static int f_mtf(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) {
    (void)s; (void)nd; (void)p; (void)info; (void)err;
    if (need(o, n)) return -3;
    bs_mtf_forward(d, n, o->p);
    return 0;
}
static int i_mtf(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) {
    (void)s; (void)nd; (void)p; (void)info; (void)err;
    if (need(o, n)) return -3;
    bs_mtf_inverse(d, n, o->p);
    return 0;
}
static int f_bwt(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) {
    (void)s; (void)nd;
    i64 bs = p->v[0] * 1024;
    if (need(o, n)) return -3;
    bj *prim = bj_set(info, "primaries", bj_arr());
    for (i64 st = 0; st < n; st += bs) {
        i64 len = n - st < bs ? n - st : bs, pr = 0;
        if (bs_bwt_forward(d + st, len, o->p + st, &pr) != len) { snprintf(err, BS_ERRLEN, "BWT a esuat"); return -1; }
        bj_push(prim, bj_i(pr));
    }
    return 0;
}
static int i_bwt(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) {
    (void)s; (void)nd;
    i64 bs = p->v[0] * 1024;
    const bj *prim = bj_get(info, "primaries");
    if (!prim || prim->t != BJ_ARR || (i64)prim->n != (n + bs - 1) / bs) { snprintf(err, BS_ERRLEN, "BWT: indecsi invalizi (date corupte)"); return -1; }
    if (need(o, n)) return -3;
    for (size_t k = 0; k < prim->n; k++) {
        i64 st = (i64)k * bs, len = n - st < bs ? n - st : bs, pr;
        if (bj_int(prim->items[k], &pr) || pr < 1 || pr > len) { snprintf(err, BS_ERRLEN, "BWT: index in afara blocului"); return -1; }
        if (bs_bwt_inverse(d + st, len, pr, o->p + st) != len) { snprintf(err, BS_ERRLEN, "BWT: date corupte"); return -1; }
    }
    return 0;
}
/* predictori pe ultimele doua axe; mod: 0 stanga, 1 sus, 2 gradient */
static int pred_fwd(const u8 *d, i64 n, const i64 *s, int nd, bs_buf *o, int mode, char *err) {
    i64 h, w;
    if (hw(s, nd, n, &h, &w, err)) return -1;
    if (need(o, n)) return -3;
    for (i64 pl = 0; pl < n; pl += h * w)
        for (i64 y = 0; y < h; y++) for (i64 x = 0; x < w; x++) {
            i64 i = pl + y * w + x;
            int L = x ? d[i - 1] : 0, U = y ? d[i - w] : 0, UL = x && y ? d[i - w - 1] : 0;
            int pr = mode == 0 ? L : mode == 1 ? U : L + U - UL;
            o->p[i] = (u8)(d[i] - pr);
        }
    return 0;
}
static int pred_inv(const u8 *d, i64 n, const i64 *s, int nd, bs_buf *o, int mode, char *err) {
    i64 h, w;
    if (hw(s, nd, n, &h, &w, err)) return -1;
    if (need(o, n)) return -3;
    memcpy(o->p, d, (size_t)n);
    u8 *a = o->p;
    for (i64 pl = 0; pl < n; pl += h * w) {
        if (mode == 0 || mode == 2) for (i64 y = 0; y < h; y++) for (i64 x = 1; x < w; x++) a[pl + y * w + x] = (u8)(a[pl + y * w + x] + a[pl + y * w + x - 1]);
        if (mode == 1 || mode == 2) for (i64 y = 1; y < h; y++) for (i64 x = 0; x < w; x++) a[pl + y * w + x] = (u8)(a[pl + y * w + x] + a[pl + (y - 1) * w + x]);
    }
    return 0;
}
#define PRED(NAME, MODE) \
    static int f_##NAME(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) { (void)p; (void)info; return pred_fwd(d, n, s, nd, o, MODE, err); } \
    static int i_##NAME(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) { (void)p; (void)info; return pred_inv(d, n, s, nd, o, MODE, err); }
PRED(psub, 0)
PRED(pup, 1)
PRED(pgrad, 2)
static int med_run(const u8 *d, i64 n, const i64 *s, int nd, bs_buf *o, int inv, char *err) {
    i64 h, w;
    if (hw(s, nd, n, &h, &w, err)) return -1;
    if (need(o, n)) return -3;
    if (bs_med(d, n, o->p, h, w, inv) < 0) { snprintf(err, BS_ERRLEN, "MED: dimensiuni invalide"); return -1; }
    return 0;
}
static int f_med(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) { (void)p; (void)info; return med_run(d, n, s, nd, o, 0, err); }
static int i_med(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) { (void)p; (void)info; return med_run(d, n, s, nd, o, 1, err); }
static int color_run(const u8 *d, i64 n, const i64 *s, int nd, bs_buf *o, int inv, char *err) {
    if (!s || nd < 3) { snprintf(err, BS_ERRLEN, "Decorelarea cere dimensiunile imaginii"); return -1; }
    int ax = nd - 3;
    i64 outer = 1, inner = 1, C = s[ax];
    for (int k = 0; k < ax; k++) outer *= s[k];
    for (int k = ax + 1; k < nd; k++) inner *= s[k];
    if (C < 3) { snprintf(err, BS_ERRLEN, "Decorelarea cere cel putin 3 canale"); return -1; }
    if (outer * C * inner != n) { snprintf(err, BS_ERRLEN, "Dimensiuni invalide"); return -1; }
    if (need(o, n)) return -3;
    memcpy(o->p, d, (size_t)n);
    for (i64 a = 0; a < outer; a++) {
        u8 *base = o->p + a * C * inner, *g = base + inner;
        for (i64 i = 0; i < inner; i++) {
            if (inv) { base[i] = (u8)(base[i] + g[i]); base[2 * inner + i] = (u8)(base[2 * inner + i] + g[i]); }
            else { base[i] = (u8)(base[i] - g[i]); base[2 * inner + i] = (u8)(base[2 * inner + i] - g[i]); }
        }
    }
    return 0;
}
static int f_color(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) { (void)p; (void)info; return color_run(d, n, s, nd, o, 0, err); }
static int i_color(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) { (void)p; (void)info; return color_run(d, n, s, nd, o, 1, err); }
static int vdelta_run(const u8 *d, i64 n, const i64 *s, int nd, bs_buf *o, int inv, char *err) {
    if (!s || nd < 2 || s[0] <= 0 || n % s[0]) { snprintf(err, BS_ERRLEN, "Dimensiuni video invalide"); return -1; }
    i64 fr = n / s[0];
    if (need(o, n)) return -3;
    memcpy(o->p, d, (size_t)(fr < n ? fr : n));
    for (i64 i = fr; i < n; i++) o->p[i] = inv ? (u8)(d[i] + o->p[i - fr]) : (u8)(d[i] - d[i - fr]);
    return 0;
}
static int f_vdelta(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) { (void)p; (void)info; return vdelta_run(d, n, s, nd, o, 0, err); }
static int i_vdelta(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) { (void)p; (void)info; return vdelta_run(d, n, s, nd, o, 1, err); }
static int f_mc(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) {
    if (!s || nd != 4 || s[0] * s[1] * s[2] * s[3] != n) { snprintf(err, BS_ERRLEN, "Compensare de miscare: dimensiuni invalide"); return -1; }
    i64 f = s[0], c = s[1], h = s[2], w = s[3], bs = p->v[0];
    i64 nb = ((h + bs - 1) / bs) * ((w + bs - 1) / bs), mv_n = 2 * nb * (f - 1);
    if (need(o, mv_n + n)) return -3;
    if (bs_mc_forward(d, f, c, h, w, (int)bs, (int)p->v[1], o->p + mv_n, (signed char *)o->p) < 0) { snprintf(err, BS_ERRLEN, "Compensare de miscare a esuat"); return -1; }
    bj_set(info, "mv_len", bj_i(mv_n));
    return 0;
}
static int i_mc(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) {
    i64 mv_len;
    if (!s || nd != 4 || bj_int(bj_get(info, "mv_len"), &mv_len) || mv_len < 0 || mv_len > n || n - mv_len != s[0] * s[1] * s[2] * s[3]) {
        snprintf(err, BS_ERRLEN, "Compensare de miscare: dimensiuni invalide"); return -1;
    }
    if (need(o, n - mv_len)) return -3;
    if (bs_mc_inverse(d + mv_len, s[0], s[1], s[2], s[3], (int)p->v[0], (const signed char *)d, mv_len, o->p) != n - mv_len) {
        snprintf(err, BS_ERRLEN, "Compensare de miscare: date corupte"); return -1;
    }
    return 0;
}

static const bs_param P_DSTRIDE[] = {{"stride", "Pas (octeti)", "Distanta dintre valorile comparate.", 1, 1, 1 << 24, NULL, NULL, NULL, 0}};
static const bs_param P_BWT[] = {{"block_kb", "Bloc (KB)", "Dimensiunea blocului sortat.", 1024, 16, 8192, NULL, NULL, NULL, 0}};
static const bs_param P_MC[] = {{"block", "Bloc (pixeli)", "Latura blocului.", 16, 4, 64, NULL, NULL, NULL, 0},
                                {"range", "Raza de cautare", "Deplasarea maxima pe fiecare axa.", 8, 0, 64, NULL, NULL, NULL, 0}};
/* tar-split (ca bitshrink/transforms/tar_split.py): antetele si completarile tar la inceput, continutul
 * fisierelor obisnuite lipit dupa ele; info = {meta: lungimea zonei de antete, tail: inceputul cozii}. */
#define TS_MAX ((i64)1 << 40)
static i64 ts_size(const u8 *h) {
    i64 v = 0;
    for (int i = 124; i < 136 && h[i]; i++)
        if (h[i] >= '0' && h[i] <= '7') { v = v * 8 + (h[i] - '0'); if (v > TS_MAX) return -1; }
    return v;
}
static int ts_reg(u8 t) { return t == '0' || t == 0 || t == '7'; }
static int f_tarsplit(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, bs_buf *o, bj *info, char *err) {
    (void)s; (void)nd; (void)p; (void)err;
    if (need(o, n)) return -3;
    /* prima trecere: lungimea zonei de antete; a doua: copierea */
    i64 pos = 0, zone = 0, zp = 0, bp;
    for (int pass = 0; pass < 2; pass++) {
        pos = 0; zp = 0; bp = zone;
        for (;;) {
            if (pos + 512 > n) break;
            const u8 *h = d + pos;
            int zero = 1; for (int i = 0; i < 512 && zero; i++) zero = h[i] == 0;
            if (zero || memcmp(h + 257, "ustar", 5)) break;
            i64 size = ts_size(h);
            if (size < 0) break;
            i64 pad = (512 - size % 512) % 512;
            if (pos + 512 + size + pad > n) break;
            if (ts_reg(h[156])) {
                if (pass) { memcpy(o->p + zp, h, 512); memcpy(o->p + bp, d + pos + 512, (size_t)size); memcpy(o->p + zp + 512, d + pos + 512 + size, (size_t)pad); }
                zp += 512 + pad; bp += size;
            } else {
                if (pass) memcpy(o->p + zp, h, (size_t)(512 + size + pad));
                zp += 512 + size + pad;
            }
            pos += 512 + size + pad;
        }
        i64 tail = zp;
        if (pass) { memcpy(o->p + zp, d + pos, (size_t)(n - pos)); bj_set(info, "meta", bj_i(zone)); bj_set(info, "tail", bj_i(tail)); }
        else zone = zp + (n - pos);
    }
    return 0;
}
static int i_tarsplit(const u8 *d, i64 n, const i64 *s, int nd, const bs_vals *p, const bj *info, bs_buf *o, char *err) {
    (void)s; (void)nd; (void)p;
    i64 m = -1, tail = -1;
    if (bj_int(bj_get(info, "meta"), &m) || bj_int(bj_get(info, "tail"), &tail) || tail < 0 || tail > m || m > n) {
        snprintf(err, BS_ERRLEN, "tar-split: informatii invalide (date corupte)"); return -1;
    }
    if (need(o, n)) return -3;
    const u8 *zone = d, *body = d + m; i64 blen = n - m, mp = 0, bp = 0, op = 0;
    while (mp < tail) {
        if (mp + 512 > tail) { snprintf(err, BS_ERRLEN, "tar-split: antet trunchiat (date corupte)"); return -1; }
        const u8 *h = zone + mp;
        i64 size = ts_size(h);
        if (size < 0) { snprintf(err, BS_ERRLEN, "tar-split: marime invalida (date corupte)"); return -1; }
        i64 pad = (512 - size % 512) % 512;
        if (ts_reg(h[156])) {
            if (size > blen - bp || mp + 512 + pad > tail) { snprintf(err, BS_ERRLEN, "tar-split: continut lipsa (date corupte)"); return -1; }
            memcpy(o->p + op, h, 512); memcpy(o->p + op + 512, body + bp, (size_t)size); memcpy(o->p + op + 512 + size, h + 512, (size_t)pad);
            op += 512 + size + pad; bp += size; mp += 512 + pad;
        } else {
            if (mp + 512 + size + pad > tail) { snprintf(err, BS_ERRLEN, "tar-split: date lipsa (date corupte)"); return -1; }
            memcpy(o->p + op, h, (size_t)(512 + size + pad));
            op += 512 + size + pad; mp += 512 + size + pad;
        }
    }
    if (bp != blen) { snprintf(err, BS_ERRLEN, "tar-split: continut in plus (date corupte)"); return -1; }
    memcpy(o->p + op, zone + tail, (size_t)(m - tail));
    return 0;
}
const bs_transform BS_TRANSFORMS[] = {
    {"delta-stride", "Delta cu pas", "Δ pas", "x[i] - x[i-pas] (mod 256): audio, tabele binare, inregistrari de lungime fixa.", 7, P_DSTRIDE, 1, f_dstride, i_dstride},
    {"color-sub", "Decorelare de culoare", "culoare", "Scade canalul verde din celelalte: canalele RGB sunt puternic corelate.", 6, NULL, 0, f_color, i_color},
    {"pred-med", "Predictie MED (LOCO-I)", "pred. MED", "Alege intre stanga, sus si gradient in functie de muchiile locale.", 6, NULL, 0, f_med, i_med},
    {"video-mc", "Compensare de miscare", "miscare", "Pentru fiecare bloc, cauta exhaustiv deplasarea cu eroare minima fata de cadrul anterior.", 4, P_MC, 2, f_mc, i_mc},
    {"bwt", "Burrows-Wheeler (BWT)", "BWT", "Grupeaza caracterele cu context similar; se combina cu MTF + codare aritmetica.", 7, P_BWT, 1, f_bwt, i_bwt},
    {"mtf", "Move-To-Front (MTF)", "MTF", "Inlocuieste fiecare octet cu pozitia lui intr-o lista recenta; dupa BWT apar multe valori mici.", 7, NULL, 0, f_mtf, i_mtf},
    {"delta-octeti", "Delta pe octeti", "Δ octeti", "x[i] - x[i-1] (mod 256): semnalele care variaza lent devin valori mici.", 7, NULL, 0, f_delta, i_delta},
    {"pred-sub", "Predictie stanga (sub)", "pred. stanga", "x - pixelul din stanga.", 6, NULL, 0, f_psub, i_psub},
    {"pred-up", "Predictie sus (up)", "pred. sus", "x - pixelul de deasupra.", 6, NULL, 0, f_pup, i_pup},
    {"pred-grad", "Predictie gradient", "pred. gradient", "x - (stanga + sus - stanga_sus); bun pe degradeuri.", 6, NULL, 0, f_pgrad, i_pgrad},
    {"video-delta", "Diferente intre cadre", "Δ cadre", "Cadrul de baza + diferenta fata de cadrul anterior; pe camera fixa apar multe zerouri.", 4, NULL, 0, f_vdelta, i_vdelta},
    {"tar-split", "Antete tar separate", "tar ⇄", "Muta antetele si completarile unui tar inaintea continutului fisierelor: la folderele cu fotografii sau video, arhiva ramane aproape exact cat fisierele.", 1, NULL, 0, f_tarsplit, i_tarsplit},
};
const int BS_NTRANSFORMS = (int)(sizeof(BS_TRANSFORMS) / sizeof(BS_TRANSFORMS[0]));
const bs_transform *bs_find_transform(const char *key) {
    for (int i = 0; key && i < BS_NTRANSFORMS; i++) if (!strcmp(BS_TRANSFORMS[i].key, key)) return &BS_TRANSFORMS[i];
    return NULL;
}
