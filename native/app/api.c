/* API-ul aplicatiei C: aceleasi rute si aceleasi raspunsuri JSON ca serviciul Python
 * (bitshrink/service/app.py si local.py), ca interfata HTML sa ruleze neschimbata.
 * Securitate: Host doar 127.0.0.1/localhost (contra „DNS rebinding”); orice cerere /api cere jetonul de
 * pornire, din antetul X-BitShrink-Token sau din cookie-ul bstok (SameSite=Strict, pus de boot.js). */
#include "app.h"
#include "bs_fs.h"
#include "bs_internal.h"
#include "bs_lib.h"
#include "plat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

int g_api_desktop = 1;
static char g_token[80], g_work[4096];
static plat_mutex g_mu;
static int g_running = 0;
#define MAX_RUNNING 2
#define TTL_SECONDS 300                                 /* fisierele incarcate si rezultatele: 5 minute, apoi se sterg */

/* ------------------------------------------------------------ fisierele trase peste fereastra */
static char *g_dropped[256];
static int g_ndropped = 0;
void api_dropped_add(const char *path) {
    plat_lock(&g_mu);
    if (g_ndropped == 256) { free(g_dropped[0]); memmove(g_dropped, g_dropped + 1, 255 * sizeof(char *)); g_ndropped--; }
    g_dropped[g_ndropped++] = strdup(path);
    plat_unlock(&g_mu);
}

/* ------------------------------------------------------------ incarcari si joburi */
typedef struct upload { char id[40], name[256], path[4200]; double t; struct upload *next; } upload;
typedef struct job {
    char id[40], kind[16];
    int status;                       /* 0 in asteptare, 1 ruleaza, 2 gata, 3 eroare */
    bj *result; char error[400];
    int pi, pn; char pname[300], ptext[400];
    char out[4200];                   /* rezultatul de descarcat */
    double t;
    /* argumente */
    char path[4200], name[256], objective[16], password[260], demo[96], mode[16];
    bj *config, *paths, *algos; int64_t sample;
    bj *opts;                         /* arhivator: name, dest, subfolder, entries, strip */
    struct job *next;
} job;
static upload *g_uploads;
static job *g_jobs;
static void rid(char *out) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    uint8_t r[24]; bs_random(r, sizeof(r));
    for (int i = 0; i < 24; i++) out[i] = T[r[i] & 63];
    out[24] = 0;
}
static upload *find_upload(const char *id) {
    for (upload *u = g_uploads; u; u = u->next) if (!strcmp(u->id, id)) { u->t = bs_now(); return u; }
    return NULL;
}
static job *find_job(const char *id) {
    for (job *j = g_jobs; j; j = j->next) if (!strcmp(j->id, id)) return j;
    return NULL;
}
static void progress(void *ctx, const char *text) {
    job *j = (job *)ctx;
    plat_lock(&g_mu);
    snprintf(j->ptext, sizeof(j->ptext), "%s", text);
    plat_unlock(&g_mu);
}
static void job_set_result(job *j, bj *res, const char *err) {
    plat_lock(&g_mu);
    if (res) { j->result = res; j->status = 2; }
    else { snprintf(j->error, sizeof(j->error), "%s", err && *err ? err : "Procesarea a esuat"); j->status = 3; }
    j->t = bs_now();
    plat_unlock(&g_mu);
}
static double r_(double v, int d) { double m = d == 2 ? 100 : d == 3 ? 1000 : 10; return (double)(int64_t)(v * m + (v >= 0 ? 0.5 : -0.5)) / m; }
static int is_tar_ext(const char *dot) {                 /* „.tar”, fara diferenta de majuscule */
    const char *t = ".tar";
    for (int i = 0; i < 5; i++) { char c = dot[i]; if (c >= 'A' && c <= 'Z') c = (char)(c + 32); if (c != t[i]) return 0; }
    return 1;
}
static void stem(const char *name, char *out, size_t cap) {
    snprintf(out, cap, "%s", name);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = 0;
}
static void archive_stem(const char *name, char *out, size_t cap) {   /* folder „X.tar” -> „X.tar.bshk”, ca la bs_pack */
    snprintf(out, cap, "%s", name);
    char *dot = strrchr(out, '.');
    if (dot && dot != out && !is_tar_ext(dot)) *dot = 0;
}
static void run_job(void *arg) {
    job *j = (job *)arg;
    for (;;) {                                            /* cel mult MAX_RUNNING joburi odata (fiecare are deja fire) */
        plat_lock(&g_mu);
        if (g_running < MAX_RUNNING) { g_running++; j->status = 1; plat_unlock(&g_mu); break; }
        plat_unlock(&g_mu);
        plat_sleep_ms(50);
    }
    char err[400] = "";
    bj *res = NULL;
    if (!strcmp(j->kind, "analyze")) {
        res = bs_analyze(j->path, j->name, j->objective, 15.0, progress, j, err);
    } else if (!strcmp(j->kind, "compress")) {
        bs_buf data = {0}; bs_config cfg;
        if (bs_read_file(j->path, &data, -1)) snprintf(err, sizeof(err), "Nu pot citi fisierul incarcat");
        else if (bs_config_from_json(j->config, &cfg, err)) {}
        else {
            bs_run_result r;
            double t0 = bs_now();
            char ev[BS_ERRLEN] = "";
            /* comprimare + verificare completa (la SCA, decodarea de verificare merge in paralel cu codarea) */
            if (bs_compress_verified(data.p, (int64_t)data.n, j->name, &cfg, j->password[0] ? j->password : NULL, &r, ev))
                snprintf(err, sizeof(err), "%s", ev[0] ? ev : "Verificarea a esuat; arhiva nu a fost livrata");
            else {
                {
                    /* arhiva nu trebuie sa iasa mai mare decat originalul (la folder: suma fisierelor) */
                    int64_t files = bs_folder_files_total(data.p ? data.p : (const uint8_t *)"", data.n);
                    int64_t original = files >= 0 ? files : (int64_t)data.n;
                    int64_t before = (int64_t)r.archive.n;
                    char *label = bs_config_label(&cfg);
                    bs_keep_original_size(&data, j->name, files >= 0, original, j->password[0] ? j->password : NULL, &cfg, &label, &r, NULL, NULL);
                    if (bs_write_new(j->out, r.archive.p, r.archive.n)) { snprintf(err, sizeof(err), "Nu pot scrie rezultatul"); free(label); }
                    else {
                    char st[256], fn[300]; archive_stem(j->name, st, sizeof(st)); snprintf(fn, sizeof(fn), "%s.bshk", st);
                    res = bj_obj();
                    bj_set(res, "filename", bj_s(fn)); bj_set(res, "archive_bytes", bj_i((int64_t)r.archive.n));
                    bj_set(res, "source_bytes", bj_i((int64_t)data.n)); bj_set(res, "raw_bytes", bj_i((int64_t)data.n));
                    bj_set(res, "label", bj_s(label)); bj_set(res, "verified", bj_bool(1)); bj_set(res, "fidelity", bj_s("octeti"));
                    bj_set(res, "percent", bj_d(r_(100.0 * (double)r.archive.n / (double)(original ? original : 1), 2)));
                    bj_set(res, "original_bytes", bj_i(original)); bj_set(res, "kept_size", bj_bool((int64_t)r.archive.n < before));
                    bj_set(res, "seconds", bj_d(r_(bs_now() - t0, 3))); bj_set(res, "protected", bj_bool(j->password[0] != 0));
                    char kept[400];
                    snprintf(kept, sizeof(kept), "Metoda aleasă ar fi mărit fișierul; am păstrat varianta care nu-l mărește: %s.", label);
                    bj_set(res, "note", (int64_t)r.archive.n < before ? bj_s(kept) : bj_null());
                    bj_set(res, "expires_s", bj_i(TTL_SECONDS));
                    free(label);
                    }
                }
                bs_run_free(&r);
            }
            bs_config_free(&cfg);
        }
        bs_buf_free(&data);
    } else if (!strcmp(j->kind, "decompress")) {
        bs_buf blob = {0};
        if (bs_read_file(j->path, &blob, -1)) snprintf(err, sizeof(err), "Nu pot citi fisierul incarcat");
        else {
            bs_restored r;
            if (!bs_archive_decompress(blob.p, (int64_t)blob.n, j->password[0] ? j->password : NULL, BS_MAX_OUTPUT, &r, err)) {
                bs_buf file = {0}; char name[300];
                if (bs_restored_file(&r, &file, name, sizeof(name), err) == 0 && bs_write_new(j->out, file.p, file.n) == 0) {
                    char safe[300]; bs_safe_name(name, safe, sizeof(safe));
                    res = bj_obj();
                    bj_set(res, "filename", bj_s(safe)); bj_set(res, "bytes", bj_i((int64_t)file.n)); bj_set(res, "expires_s", bj_i(TTL_SECONDS)); bj_set(res, "seconds", bj_d(r_(r.seconds, 3)));
                    bj_set(res, "algo", bj_s(bj_str(bj_get(bj_get(r.header, "algo"), "key"))));
                    bj *ch = bj_set(res, "chain", bj_arr());
                    const bj *hc = bj_get(r.header, "chain");
                    for (size_t i = 0; hc && i < hc->n; i++) bj_push(ch, bj_s(bj_str(bj_get(hc->items[i], "key"))));
                    bj_set(res, "fidelity", bj_s(r.fidelity)); bj_set(res, "verified", bj_bool(1));
                } else if (!err[0]) snprintf(err, sizeof(err), "Nu pot scrie rezultatul");
                bs_buf_free(&file);
                bs_restored_free(&r);
            }
        }
        bs_buf_free(&blob);
    } else if (!strcmp(j->kind, "lab")) {
        bs_buf data = {0}; bj *meta = NULL; char fname[256]; int64_t total = 0;
        if (j->demo[0]) {
            if (app_demo_load(j->demo, &data, &meta, fname, sizeof(fname))) snprintf(err, sizeof(err), "Set demonstrativ necunoscut");
            total = (int64_t)data.n;
            if (!meta && (int64_t)data.n > j->sample) data.n = (size_t)j->sample;
        } else {
            total = bs_filesize(j->path);
            snprintf(fname, sizeof(fname), "%s", j->name);
            if (bs_read_file(j->path, &data, j->sample)) snprintf(err, sizeof(err), "Nu pot citi fisierul");
        }
        if (!err[0] && !data.n) snprintf(err, sizeof(err), "Fisierul este gol");
        if (!err[0]) {
            const char *al[16]; int na = 0;
            for (size_t i = 0; j->algos && i < j->algos->n && na < 16; i++) al[na++] = j->algos->items[i]->s;
            res = app_lab(data.p, (int64_t)data.n, total, fname, meta, al, na);
        }
        bj_free(meta); bs_buf_free(&data);
    } else {                                              /* pack_local | packone_local | unpack_local | test_local */
        bj *items = bj_arr(); int failed = 0;
        int n = (int)j->paths->n;
        if (!strcmp(j->kind, "packone_local")) {          /* toate elementele selectate intr-o singura arhiva */
            const char **ps = malloc((size_t)(n ? n : 1) * sizeof(char *));
            for (int i = 0; ps && i < n; i++) ps[i] = j->paths->items[i]->s;
            plat_lock(&g_mu); j->pi = 0; j->pn = 1; snprintf(j->pname, sizeof(j->pname), "%d obiecte → o singură arhivă", n); snprintf(j->ptext, sizeof(j->ptext), "Pornesc..."); plat_unlock(&g_mu);
            bs_outcome o; char e2[300] = "";
            double t0 = bs_now();
            const char *nm = bj_str(bj_get(j->opts, "name"));
            int rc = ps ? bs_pack_named(ps, n, j->objective, nm, j->password[0] ? j->password : NULL, progress, j, &o, e2) : (snprintf(e2, sizeof(e2), "Memorie insuficientă"), -1);
            free(ps);
            bj *it = bj_push(items, bj_obj());
            bj_set(it, "ok", bj_bool(rc == 0));
            if (rc == 0) {
                bj_set(it, "path", bj_s(o.source)); bj_set(it, "action", bj_s(o.action)); bj_set(it, "line", bj_s(o.line)); bj_set(it, "out", bj_s(o.out));
                bj_set(it, "in_bytes", bj_i(o.in_bytes)); bj_set(it, "out_bytes", bj_i(o.out_bytes)); bj_set(it, "label", bj_s(o.label));
                bj_set(it, "seconds", bj_d(r_(bs_now() - t0, 3)));
            } else { char line[700]; snprintf(line, sizeof(line), "%d obiecte: %s", n, e2); bj_set(it, "line", bj_s(line)); failed++; }
            n = 0;
        }
        for (int i = 0; i < n; i++) {
            const char *p = j->paths->items[i]->s;
            plat_lock(&g_mu); j->pi = i; j->pn = n; snprintf(j->pname, sizeof(j->pname), "%s", bs_basename(p)); snprintf(j->ptext, sizeof(j->ptext), "Pornesc..."); plat_unlock(&g_mu);
            bs_outcome o; char e2[300] = "";
            double t0 = bs_now();
            const char *pw = j->password[0] ? j->password : NULL, *nm = n == 1 ? bj_str(bj_get(j->opts, "name")) : NULL;
            const char *dest = bj_str(bj_get(j->opts, "dest")), *strip = bj_str(bj_get(j->opts, "strip"));
            const bj *sf = bj_get(j->opts, "subfolder"); int sub_ = sf && sf->t == BJ_BOOL && sf->b;
            const bj *en = bj_get(j->opts, "entries");
            const char *selv[256]; int ns = 0;
            for (size_t k = 0; en && en->t == BJ_ARR && k < en->n && ns < 256; k++) if (bj_str(en->items[k])) selv[ns++] = bj_str(en->items[k]);
            int rc = !strcmp(j->kind, "pack_local") ? bs_pack_named(&p, 1, j->objective, nm, pw, progress, j, &o, e2)
                   : !strcmp(j->kind, "unpack_local") ? bs_unpack_ex(p, pw, dest && *dest ? dest : NULL, sub_, selv, ns, strip, progress, j, &o, e2)
                   : bs_test(p, pw, progress, j, &o, e2);
            bj *it = bj_push(items, bj_obj());
            bj_set(it, "path", bj_s(p)); bj_set(it, "ok", bj_bool(rc == 0));
            if (rc == 0) {
                bj_set(it, "action", bj_s(o.action)); bj_set(it, "line", bj_s(o.line));
                if (strcmp(o.action, "testat")) bj_set(it, "out", bj_s(o.out));
                bj_set(it, "in_bytes", bj_i(o.in_bytes)); bj_set(it, "out_bytes", bj_i(o.out_bytes)); bj_set(it, "label", bj_s(o.label));
                bj_set(it, "seconds", bj_d(r_(bs_now() - t0, 3)));
            } else {
                char line[700]; snprintf(line, sizeof(line), "%s: %s", bs_basename(p), e2);
                bj_set(it, "line", bj_s(line));
                if (strstr(e2, "parol") || strstr(e2, "Parol") || strstr(e2, "BitShrink") || strstr(e2, "Arhiva")) bj_set(it, "archive_error", bj_bool(1));
                failed++;
            }
        }
        res = bj_obj();
        bj_set(res, "items", items); bj_set(res, "failed", bj_i(failed));
        plat_lock(&g_mu); j->pi = n; snprintf(j->ptext, sizeof(j->ptext), "Gata"); plat_unlock(&g_mu);
    }
    job_set_result(j, res, err);
    plat_lock(&g_mu); g_running--; plat_unlock(&g_mu);
}
static job *new_job(const char *kind) {
    job *j = calloc(1, sizeof(job));
    if (!j) return NULL;
    rid(j->id);
    snprintf(j->kind, sizeof(j->kind), "%s", kind);
    snprintf(j->objective, sizeof(j->objective), "echilibrat");
    char d[4200]; bs_path_join(d, sizeof(d), g_work, j->id);
    snprintf(j->out, sizeof(j->out), "%s.out", d);
    j->t = bs_now();
    plat_lock(&g_mu); j->next = g_jobs; g_jobs = j; plat_unlock(&g_mu);
    return j;
}
static void submit(job *j, http_res *res) {
    if (plat_spawn(run_job, j)) { res_error(res, 429, "Coada de procesare este plina"); return; }
    bj *o = bj_obj(); bj_set(o, "job_id", bj_s(j->id)); res_json(res, 200, o); bj_free(o);
}
static upload *store_upload(const http_part *f) {
    upload *u = calloc(1, sizeof(upload));
    if (!u) return NULL;
    rid(u->id);
    bs_safe_name(f->filename, u->name, sizeof(u->name));
    char d[4200]; bs_path_join(d, sizeof(d), g_work, u->id);
    snprintf(u->path, sizeof(u->path), "%s.in", d);
    if (bs_write_new(u->path, f->data, f->len)) { free(u); return NULL; }
    u->t = bs_now();
    plat_lock(&g_mu); u->next = g_uploads; g_uploads = u; plat_unlock(&g_mu);
    return u;
}
static void cleanup_old(void) {                           /* rezultatele si incarcarile mai vechi de 5 minute */
    double now = bs_now();
    plat_lock(&g_mu);
    for (upload **pu = &g_uploads; *pu;) {
        upload *u = *pu;
        if (now - u->t > TTL_SECONDS) { bs_remove(u->path); *pu = u->next; free(u); } else pu = &u->next;
    }
    for (job **pj = &g_jobs; *pj;) {
        job *j = *pj;
        if (j->status >= 2 && now - j->t > TTL_SECONDS) { bs_remove(j->out); bj_free(j->result); bj_free(j->config); bj_free(j->paths); bj_free(j->algos); bj_free(j->opts); *pj = j->next; free(j); }
        else pj = &j->next;
    }
    plat_unlock(&g_mu);
}

/* ------------------------------------------------------------ autorizare */
static int host_ok(const char *h) {
    return !strncmp(h, "127.0.0.1", 9) || !strncmp(h, "localhost", 9);
}
static int token_ok(const http_req *r) {
    size_t tl = strlen(g_token);
    if (r->token[0]) return strlen(r->token) == tl && bs_ct_equal((const uint8_t *)r->token, (const uint8_t *)g_token, tl);
    const char *c = strstr(r->cookie, "bstok=");
    if (!c) return 0;
    c += 6;
    size_t k = strcspn(c, "; ");
    return k == tl && bs_ct_equal((const uint8_t *)c, (const uint8_t *)g_token, tl);
}

/* ------------------------------------------------------------ rute */
static bj *catalog(void) {
    bj *o = bj_obj(), *al = bj_set(o, "algorithms", bj_arr());
    for (int i = 0; i < BS_NALGOS; i++) {
        const bs_algo *a = &BS_ALGOS[i];
        bj *x = bj_push(al, bj_obj());
        bj_set(x, "key", bj_s(a->key)); bj_set(x, "name", bj_s(a->name)); bj_set(x, "family", bj_s(a->family));
        bj_set(x, "description", bj_s(a->description)); bj_set(x, "why_not_greedy", bj_s(a->why));
        bj *ps = bj_set(x, "params", bj_obj());
        for (int k = 0; k < a->np; k++) {
            const bs_param *p = &a->params[k];
            bj *q = bj_set(ps, p->name, bj_obj());
            bj_set(q, "default", p->sdef ? bj_s(p->sdef) : bj_i(p->def)); bj_set(q, "label", bj_s(p->label));
            bj *ch = NULL;
            if (p->sdef) { ch = bj_arr(); for (int c = 0; p->schoices[c]; c++) bj_push(ch, bj_s(p->schoices[c])); }
            else if (p->nich) { ch = bj_arr(); for (int c = 0; c < p->nich; c++) bj_push(ch, bj_i(p->ichoices[c])); }
            bj_set(q, "min", p->sdef || p->nich ? bj_null() : bj_i(p->min)); bj_set(q, "max", p->sdef || p->nich ? bj_null() : bj_i(p->max));
            bj_set(q, "choices", ch ? ch : bj_null());
        }
    }
    bj *tr = bj_set(o, "transforms", bj_arr());
    for (int i = 0; i < BS_NTRANSFORMS; i++) {
        bj *x = bj_push(tr, bj_obj()), *k = bj_arr();
        bj_set(x, "key", bj_s(BS_TRANSFORMS[i].key)); bj_set(x, "name", bj_s(BS_TRANSFORMS[i].name));
        if (BS_TRANSFORMS[i].kinds & 1) bj_push(k, bj_s("file"));
        if (BS_TRANSFORMS[i].kinds & 2) bj_push(k, bj_s("image"));
        if (BS_TRANSFORMS[i].kinds & 4) bj_push(k, bj_s("video"));
        bj_set(x, "kinds", k);
    }
    bj *ob = bj_set(o, "objectives", bj_obj());
    bj_set(ob, "maxim", bj_s("cea mai mica arhiva"));
    bj_set(ob, "echilibrat", bj_s("marime aproape de minim, timp mult mai mic"));
    bj_set(ob, "rapid", bj_s("cel mai scurt timp, cu o compresie decenta"));
    bj_set(o, "max_upload", bj_i((int64_t)2 << 30));
    bj *dm = bj_set(o, "demos", bj_arr());
    for (int i = 0; i < app_demo_count(); i++) bj_push(dm, bj_s(app_demo_name(i)));
    bj_set(o, "site", bj_bool(app_asset("/despre/index.html") != NULL));
    bj_set(o, "native", bj_bool(1)); bj_set(o, "native_stale", bj_bool(0));
    bj_set(o, "desktop", bj_bool(g_api_desktop));
    bj_set(o, "shell_menu", bj_bool(app_shell_menu_supported()));
    bj_set(o, "shell_note", bj_s(APP_MAC_NOTE));
    bj_set(o, "engine", bj_s("c"));
    return o;
}
static bj *body_json(const http_req *r) { return r->body ? bj_parse((const char *)r->body, r->body_len) : NULL; }
static int abs_ok(const char *p) {
    if (!p || !*p) return 0;
#if defined(_WIN32)
    return (isalpha((unsigned char)p[0]) && p[1] == ':') || (p[0] == '\\' && p[1] == '\\');
#else
    return p[0] == '/';
#endif
}
typedef struct { bj *items; int hidden; const char *dir; int count; } list_ctx;
static int list_cb(void *ctx, const char *name, const bs_statinfo *st) {
    list_ctx *c = (list_ctx *)ctx;
    if (!c->hidden && (st->hidden || name[0] == '.')) return 0;
    if (c->count >= 5000) return 1;
    char full[4200]; bs_path_join(full, sizeof(full), c->dir, name);
    bj *it = bj_push(c->items, bj_obj());
    bj_set(it, "name", bj_s(name)); bj_set(it, "path", bj_s(full)); bj_set(it, "dir", bj_bool(st->is_dir));
    bj_set(it, "size", st->is_dir ? bj_null() : bj_i(st->size)); bj_set(it, "mtime", bj_i(st->mtime));
    size_t L = strlen(name);
    int arch = !st->is_dir && L > 5 && (!strcmp(name + L - 5, ".bshk") || !strcmp(name + L - 5, ".BSHK"));
    bj_set(it, "archive", bj_bool(arch));
    c->count++;
    return 0;
}
static int cmp_items(const void *a, const void *b) {
    const bj *x = *(const bj *const *)a, *y = *(const bj *const *)b;
    int dx = bj_get(x, "dir")->b, dy = bj_get(y, "dir")->b;
    if (dx != dy) return dy - dx;
    const char *p = bj_str(bj_get(x, "name")), *q = bj_str(bj_get(y, "name"));
    for (; *p && *q; p++, q++) { int c = tolower((unsigned char)*p) - tolower((unsigned char)*q); if (c) return c; }
    return (unsigned char)*p - (unsigned char)*q;
}
static bj *archive_info(const char *path) {
    bs_buf pre = {0};
    if (bs_read_at(path, 0, 10, &pre) || pre.n < 9 || memcmp(pre.p, BS_MAGIC, 4)) { bs_buf_free(&pre); return NULL; }
    int ver = pre.p[4];
    int64_t start = ver == 3 ? 10 : 9, hlen = ver == 3 ? ((int64_t)pre.p[6] << 24 | pre.p[7] << 16 | pre.p[8] << 8 | pre.p[9])
                                                      : ((int64_t)pre.p[5] << 24 | pre.p[6] << 16 | pre.p[7] << 8 | pre.p[8]);
    int keyed = ver == 3 && (pre.p[5] & 1);
    bs_buf_free(&pre);
    if ((ver != 2 && ver != 3) || hlen > (1 << 20)) return NULL;
    bs_buf hb = {0};
    if (bs_read_at(path, start, (size_t)hlen, &hb)) { bs_buf_free(&hb); return NULL; }
    bj *h = bj_parse((const char *)hb.p, hb.n);
    bs_buf_free(&hb);
    bs_header_defaults(h);
    if (!h || !bj_get(h, "algo")) { bj_free(h); return NULL; }
    bj *o = bj_obj();
    char safe[256]; bs_safe_name(bj_str(bj_get(h, "name")) ? bj_str(bj_get(h, "name")) : "", safe, sizeof(safe));
    bj_set(o, "version", bj_i(ver)); bj_set(o, "protected", bj_bool(keyed)); bj_set(o, "name", bj_s(safe));
    const bj *raw = bj_get(h, "raw_len");
    bj_set(o, "raw_len", raw ? bj_clone(raw) : bj_null());
    bj_set(o, "algo", bj_s(bj_str(bj_get(bj_get(h, "algo"), "key")) ? bj_str(bj_get(bj_get(h, "algo"), "key")) : "?"));
    const bj *pa = bj_get(bj_get(h, "algo"), "params");
    bj_set(o, "params", pa ? bj_clone(pa) : bj_obj());
    bj *ch = bj_set(o, "chain", bj_arr());
    const bj *hc = bj_get(h, "chain");
    for (size_t i = 0; hc && hc->t == BJ_ARR && i < hc->n; i++) bj_push(ch, bj_s(bj_str(bj_get(hc->items[i], "key")) ? bj_str(bj_get(hc->items[i], "key")) : "?"));
    bj_set(o, "kind", bj_s(bj_str(bj_get(h, "kind")) ? bj_str(bj_get(h, "kind")) : "file"));
    bj_set(o, "fidelity", bj_s(bj_str(bj_get(h, "fidelity")) ? bj_str(bj_get(h, "fidelity")) : "octeti"));
    bj_set(o, "sha256", bj_s(bj_str(bj_get(h, "sha256")) ? bj_str(bj_get(h, "sha256")) : ""));
    bj_free(h);
    return o;
}
/* ------------------------------------------------------------ actiuni rapide (fereastra de progres) */
static job *g_quick;
static char g_quick_title[64] = "BitShrink";
void api_quick_set(void *j, const char *title) { g_quick = (job *)j; snprintf(g_quick_title, sizeof(g_quick_title), "%s", title); }
/* o cale, cu actiunea ceruta din meniu: „comprima” comprima orice (si o arhiva), „dezarhiveaza” accepta doar arhive */
int app_quick_one(const char *path, const char *mode, const char *objective, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    if (mode && !strcmp(mode, "comprima")) return bs_pack_fast(&path, 1, password, say, ctx, o, err);   /* clic dreapta: rapid */
    if (mode && !strcmp(mode, "dezarhiveaza")) {
        if (bs_isdir(path) || !bs_is_archive(path)) { memset(o, 0, sizeof(*o)); snprintf(err, BS_ERRLEN, "Nu este o arhivă BitShrink (.bshk)"); return -1; }
        return bs_unpack(path, password, say, ctx, o, err);
    }
    return bs_handle(path, objective, password, say, ctx, o, err);
}
void *api_quick_start(const char *const *paths, int n, const char *objective, const char *password, const char *title, const char *mode) {
    job *j = new_job("pack_local");
    if (!j) return NULL;
    snprintf(j->kind, sizeof(j->kind), "quick");
    j->paths = bj_arr();
    for (int i = 0; i < n; i++) bj_push(j->paths, bj_s(paths[i]));
    snprintf(j->objective, sizeof(j->objective), "%s", objective ? objective : "echilibrat");
    if (password) snprintf(j->password, sizeof(j->password), "%s", password);
    snprintf(j->mode, sizeof(j->mode), "%s", mode ? mode : "auto");
    api_quick_set(j, title);
    return j;
}
static void run_quick(void *arg) {
    job *j = (job *)arg;
    bj *items = bj_arr(); int failed = 0, n = (int)j->paths->n;
    if (!strcmp(j->mode, "comprima") && n > 1) {          /* clic dreapta pe mai multe elemente: o singura arhiva */
        const char **ps = malloc((size_t)n * sizeof(char *));
        for (int i = 0; ps && i < n; i++) ps[i] = j->paths->items[i]->s;
        plat_lock(&g_mu); j->pi = 0; j->pn = 1; j->status = 1; snprintf(j->pname, sizeof(j->pname), "%d obiecte → o singură arhivă", n); snprintf(j->ptext, sizeof(j->ptext), "Pornesc…"); plat_unlock(&g_mu);
        bs_outcome o; char e2[300] = "";
        int rc = ps ? bs_pack_fast(ps, n, j->password[0] ? j->password : NULL, progress, j, &o, e2) : (snprintf(e2, sizeof(e2), "Memorie insuficientă"), -1);
        free(ps);
        bj *it = bj_push(items, bj_obj());
        bj_set(it, "ok", bj_bool(rc == 0));
        if (rc == 0) { bj_set(it, "line", bj_s(o.line)); bj_set(it, "out", bj_s(o.out)); }
        else { char line[800]; snprintf(line, sizeof(line), "%d obiecte: %s", n, e2); bj_set(it, "line", bj_s(line)); fprintf(stderr, "BitShrink: %s\n", line); failed++; }
        n = 0;
    }
    for (int i = 0; i < n; i++) {
        const char *p = j->paths->items[i]->s;
        plat_lock(&g_mu); j->pi = i; j->pn = n; j->status = 1; snprintf(j->pname, sizeof(j->pname), "%s", bs_basename(p)); snprintf(j->ptext, sizeof(j->ptext), "Pornesc…"); plat_unlock(&g_mu);
        bs_outcome o; char e2[300] = "";
        int rc = app_quick_one(p, j->mode, j->objective, j->password[0] ? j->password : NULL, progress, j, &o, e2);
        bj *it = bj_push(items, bj_obj());
        bj_set(it, "ok", bj_bool(rc == 0));
        if (rc == 0) { bj_set(it, "line", bj_s(o.line)); bj_set(it, "out", bj_s(o.out)); }
        else {
            char line[800];
            snprintf(line, sizeof(line), "%s: %s%s", bs_basename(p), e2, (!j->password[0] && strstr(e2, "parol")) ? " (deschideți BitShrink și folosiți câmpul Parolă)" : "");
            bj_set(it, "line", bj_s(line)); failed++;
        }
    }
    bj *res = bj_obj();
    bj_set(res, "items", items); bj_set(res, "failed", bj_i(failed));
    job_set_result(j, res, NULL);
}
int api_quick_run(void *j) { return plat_spawn(run_quick, j); }
int api_quick_failed(void *jv) {
    job *j = (job *)jv; int64_t f = 0;
    plat_lock(&g_mu);
    int done = j->status >= 2;
    if (done) bj_int(bj_get(j->result, "failed"), &f);
    plat_unlock(&g_mu);
    return done ? (int)f : -1;
}
static volatile int g_quick_closed = 0;
int api_quick_closed(void) { return g_quick_closed; }

void app_reveal(const char *path);
void app_open(const char *path);
static void route(const http_req *req, http_res *res) {
    const char *p = req->path;
    int post = !strcmp(req->method, "POST"), get = !strcmp(req->method, "GET") || !strcmp(req->method, "HEAD");
    char tmp[4200];
    if (!strcmp(p, "/api/health")) { bj *o = bj_obj(); bj_set(o, "status", bj_s("ok")); bj_set(o, "algorithms", bj_i(BS_NALGOS)); res_json(res, 200, o); bj_free(o); return; }
    if (!strcmp(p, "/api/catalog") && get) { bj *o = catalog(); res_json(res, 200, o); bj_free(o); return; }
    if (!strncmp(p, "/api/jobs/", 10) && get) {
        char id[64]; snprintf(id, sizeof(id), "%s", p + 10);
        char *sl = strchr(id, '/');
        int download = sl && !strcmp(sl, "/download");
        if (sl) *sl = 0;
        plat_lock(&g_mu);
        job *j = find_job(id);
        if (!j) { plat_unlock(&g_mu); res_error(res, 404, "Job inexistent sau expirat"); return; }
        if (download) {
            char out[4200], fn[300] = "rezultat";
            int ok = j->status == 2 && bs_now() - j->t <= TTL_SECONDS && bs_exists(j->out);   /* 5 minute */
            snprintf(out, sizeof(out), "%s", j->out);
            if (ok) bs_safe_name(bj_str(bj_get(j->result, "filename")), fn, sizeof(fn));
            plat_unlock(&g_mu);
            if (!ok) { res_error(res, 404, "Rezultatul a expirat (se păstrează 5 minute); comprimați din nou"); return; }
            bs_buf b = {0};
            bs_read_file(out, &b, -1);
            res->status = 200; snprintf(res->content_type, sizeof(res->content_type), "application/octet-stream");
            snprintf(res->disposition, sizeof(res->disposition), "attachment; filename=\"rezultat\"; filename*=UTF-8''");
            size_t L = strlen(res->disposition);
            for (const unsigned char *c = (const unsigned char *)fn; *c && L + 4 < sizeof(res->disposition); c++)
                L += (size_t)(isalnum(*c) || strchr("-._", *c) ? snprintf(res->disposition + L, 4, "%c", *c) : snprintf(res->disposition + L, 4, "%%%02X", *c));
            res->body = b;
            return;
        }
        bj *o = bj_obj();
        bj_set(o, "id", bj_s(j->id)); bj_set(o, "kind", bj_s(j->kind));
        bj_set(o, "status", bj_s(j->status == 0 ? "queued" : j->status == 1 ? "running" : j->status == 2 ? "done" : "error"));
        bj_set(o, "result", j->result ? bj_clone(j->result) : bj_null());
        bj_set(o, "error", j->status == 3 ? bj_s(j->error) : bj_null());
        if (j->status == 1) {
            bj *pr = bj_set(o, "progress", bj_obj());
            bj_set(pr, "i", bj_i(j->pi)); bj_set(pr, "n", bj_i(j->pn)); bj_set(pr, "name", bj_s(j->pname)); bj_set(pr, "text", bj_s(j->ptext));
        } else bj_set(o, "progress", bj_null());
        plat_unlock(&g_mu);
        res_json(res, 200, o); bj_free(o);
        return;
    }
    if (!strcmp(p, "/api/uploads") && post) {
        http_part parts[8]; int np = http_multipart(req, parts, 8);
        const http_part *f = http_part_get(parts, np, "file");
        char *obj = http_part_str(http_part_get(parts, np, "objective"));
        if (!f) { free(obj); res_error(res, 400, "Lipseste fisierul"); return; }
        if (obj && !bs_objective_ok(obj)) { free(obj); res_error(res, 400, "Obiectiv invalid"); return; }
        upload *u = store_upload(f);
        if (!u) { free(obj); res_error(res, 503, "Nu pot salva fisierul"); return; }
        job *j = new_job("analyze");
        snprintf(j->path, sizeof(j->path), "%s", u->path); snprintf(j->name, sizeof(j->name), "%s", u->name);
        if (obj) snprintf(j->objective, sizeof(j->objective), "%s", obj);
        free(obj);
        plat_spawn(run_job, j);
        bj *o = bj_obj(); bj_set(o, "upload_id", bj_s(u->id)); bj_set(o, "job_id", bj_s(j->id)); bj_set(o, "name", bj_s(u->name));
        res_json(res, 200, o); bj_free(o);
        return;
    }
    if (!strncmp(p, "/api/uploads/", 13)) {
        char id[64]; snprintf(id, sizeof(id), "%s", p + 13);
        char *sl = strchr(id, '/'); const char *op = sl ? sl + 1 : "";
        if (sl) *sl = 0;
        plat_lock(&g_mu); upload *u = find_upload(id); plat_unlock(&g_mu);
        if (!strcmp(req->method, "DELETE")) {
            int had = u != NULL;
            if (u) { plat_lock(&g_mu); bs_remove(u->path); u->t = -1e18; plat_unlock(&g_mu); }
            bj *o = bj_obj(); bj_set(o, "deleted", bj_bool(had)); res_json(res, 200, o); bj_free(o);
            return;
        }
        if (!u) { res_error(res, 404, "Fisier inexistent sau expirat"); return; }
        if (!strcmp(op, "analyze") && post) {
            http_part parts[8]; int np = http_multipart(req, parts, 8);
            char *obj = http_part_str(http_part_get(parts, np, "objective"));
            if (obj && !bs_objective_ok(obj)) { free(obj); res_error(res, 400, "Obiectiv invalid"); return; }
            job *j = new_job("analyze");
            snprintf(j->path, sizeof(j->path), "%s", u->path); snprintf(j->name, sizeof(j->name), "%s", u->name);
            if (obj) snprintf(j->objective, sizeof(j->objective), "%s", obj);
            free(obj);
            submit(j, res);
            return;
        }
        if (!strcmp(op, "compress") && post) {
            bj *b = body_json(req);
            const bj *cfg = bj_get(b, "config"), *pw = bj_get(b, "password");
            bs_config test; char err[256];
            if (!cfg || bs_config_from_json(cfg, &test, err)) { bj_free(b); res_error(res, 400, "Configuratie invalida"); return; }
            bs_config_free(&test);
            if (pw && bj_str(pw) && strlen(bj_str(pw)) > 256) { bj_free(b); res_error(res, 400, "Parola este prea lunga"); return; }
            job *j = new_job("compress");
            snprintf(j->path, sizeof(j->path), "%s", u->path); snprintf(j->name, sizeof(j->name), "%s", u->name);
            j->config = bj_clone(cfg);
            if (bj_str(pw)) snprintf(j->password, sizeof(j->password), "%s", bj_str(pw));
            bj_free(b);
            submit(j, res);
            return;
        }
        res_error(res, 404, "Ruta necunoscuta");
        return;
    }
    if (!strcmp(p, "/api/decompress") && post) {
        http_part parts[8]; int np = http_multipart(req, parts, 8);
        const http_part *f = http_part_get(parts, np, "file");
        char *pw = http_part_str(http_part_get(parts, np, "password"));
        if (!f) { free(pw); res_error(res, 400, "Lipseste fisierul"); return; }
        upload *u = store_upload(f);
        if (!u) { free(pw); res_error(res, 503, "Nu pot salva fisierul"); return; }
        job *j = new_job("decompress");
        snprintf(j->path, sizeof(j->path), "%s", u->path); snprintf(j->name, sizeof(j->name), "%s", u->name);
        if (pw) snprintf(j->password, sizeof(j->password), "%s", pw);
        free(pw);
        plat_spawn(run_job, j);
        bj *o = bj_obj(); bj_set(o, "upload_id", bj_s(u->id)); bj_set(o, "job_id", bj_s(j->id)); res_json(res, 200, o); bj_free(o);
        return;
    }
    if (!strcmp(p, "/api/lab") && post) {
        http_part parts[8]; int np = http_multipart(req, parts, 8);
        const http_part *f = http_part_get(parts, np, "file");
        char *demo = http_part_str(http_part_get(parts, np, "demo")), *sk = http_part_str(http_part_get(parts, np, "sample_kb")), *al = http_part_str(http_part_get(parts, np, "algos"));
        int64_t kb = sk ? strtoll(sk, NULL, 10) : 256;
        job *j = NULL;
        if (kb != 64 && kb != 256 && kb != 1024) res_error(res, 400, "Esantion invalid");
        else if (f && f->filename[0]) {
            upload *u = store_upload(f);
            if (!u) res_error(res, 503, "Nu pot salva fisierul");
            else { j = new_job("lab"); snprintf(j->path, sizeof(j->path), "%s", u->path); snprintf(j->name, sizeof(j->name), "%s", u->name); }
        } else if (demo && *demo) {
            int ok = 0;
            for (int i = 0; i < app_demo_count(); i++) if (!strcmp(app_demo_name(i), demo)) ok = 1;
            if (!ok) res_error(res, 400, "Set demonstrativ invalid");
            else { j = new_job("lab"); snprintf(j->demo, sizeof(j->demo), "%s", demo); }
        } else res_error(res, 400, "Trimiteti un fisier sau alegeti un set demonstrativ");
        if (j) {
            j->sample = kb * 1024;
            j->algos = bj_arr();
            for (char *s = al; s && *s;) {
                char *c = strchr(s, ',');
                if (c) *c = 0;
                if (*s && bs_find_algo(s)) bj_push(j->algos, bj_s(s));
                s = c ? c + 1 : NULL;
            }
            submit(j, res);
        }
        free(demo); free(sk); free(al);
        return;
    }
    if (!strcmp(p, "/api/bittrace") && post) {
        http_part parts[8]; int np = http_multipart(req, parts, 8);
        const http_part *f = http_part_get(parts, np, "file");
        char *demo = http_part_str(http_part_get(parts, np, "demo")), *ord = http_part_str(http_part_get(parts, np, "order")), *lim = http_part_str(http_part_get(parts, np, "limit"));
        int order = ord ? atoi(ord) : 1; int64_t limit = lim ? strtoll(lim, NULL, 10) : BS_TRACE_LIMIT;
        bs_buf d = {0}; bj *meta = NULL; char name[256] = "date", err[256] = "";
        if (order < 0 || order > 2) snprintf(err, sizeof(err), "Ordin invalid");
        else if (f && f->filename[0]) { bs_buf_put(&d, f->data, f->len); bs_safe_name(f->filename, name, sizeof(name)); }
        else if (demo && *demo) { if (app_demo_load(demo, &d, &meta, name, sizeof(name))) snprintf(err, sizeof(err), "Set demonstrativ invalid"); else snprintf(name, sizeof(name), "%s", demo); }
        else snprintf(err, sizeof(err), "Trimiteti un fisier sau alegeti un set demonstrativ");
        bj *t = err[0] ? NULL : bs_bittrace(d.p, (int64_t)d.n, name, order, limit, err);
        if (t) { res_json(res, 200, t); bj_free(t); } else res_error(res, 400, err);
        bj_free(meta); bs_buf_free(&d); free(demo); free(ord); free(lim);
        return;
    }
    if (!strcmp(p, "/api/bundle") && get) {
        char ids[8192] = "";
        http_query(req->query, "jobs", ids, sizeof(ids));
        bs_zip z; memset(&z, 0, sizeof(z));
        char used[200][300]; int nu = 0;
        for (char *s = ids; *s && nu < 200;) {
            char *c = strchr(s, ',');
            if (c) *c = 0;
            plat_lock(&g_mu);
            job *j = find_job(s);
            char out[4200] = "", fn[300] = "";
            if (j && j->status == 2 && bj_str(bj_get(j->result, "filename"))) { snprintf(out, sizeof(out), "%s", j->out); bs_safe_name(bj_str(bj_get(j->result, "filename")), fn, sizeof(fn)); }
            plat_unlock(&g_mu);
            if (out[0] && bs_exists(out)) {
                char name[300]; snprintf(name, sizeof(name), "%s", fn);
                for (int k = 1;; k++) {
                    int dup = 0;
                    for (int q = 0; q < nu; q++) if (!strcmp(used[q], name)) dup = 1;
                    if (!dup) break;
                    char st[256]; stem(fn, st, sizeof(st)); const char *ext = strrchr(fn, '.');
                    snprintf(name, sizeof(name), "%s_%d%s", st, k, ext && ext != fn ? ext : "");
                }
                snprintf(used[nu++], 300, "%s", name);
                bs_buf b = {0}; bs_read_file(out, &b, -1);
                bs_zip_add(&z, name, b.p ? b.p : (const uint8_t *)"", b.n);
                bs_buf_free(&b);
            }
            s = c ? c + 1 : s + strlen(s);
        }
        if (!z.count) { bs_buf_free(&z.out); bs_buf_free(&z.central); res_error(res, 404, "Niciun rezultat disponibil"); return; }
        bs_zip_finish(&z);
        res->status = 200; snprintf(res->content_type, sizeof(res->content_type), "application/zip");
        snprintf(res->disposition, sizeof(res->disposition), "attachment; filename=\"bitshrink.zip\"");
        res->body = z.out;
        return;
    }
    if (!strcmp(p, "/api/integrare") && post) {
        if (!g_api_desktop || strcmp(req->custom, "1")) { res_error(res, 404, "Indisponibil"); return; }
        bj *b = body_json(req);
        const bj *on = bj_get(b, "on");
        char msg[600];
        int rc = app_integrate(on && on->t == BJ_BOOL && on->b, msg, sizeof(msg));
        bj_free(b);
        if (rc) { snprintf(tmp, sizeof(tmp), "Nu am putut modifica meniul: %s", msg); res_error(res, 500, tmp); return; }
        bj *o = bj_obj(); bj_set(o, "message", bj_s(msg)); res_json(res, 200, o); bj_free(o);
        return;
    }
    if (!strcmp(p, "/api/quick") && get) {
        bj *o = bj_obj();
        plat_lock(&g_mu);
        job *j = g_quick;
        bj_set(o, "title", bj_s(g_quick_title));
        if (j) {
            bj_set(o, "i", bj_i(j->pi)); bj_set(o, "n", bj_i(j->pn)); bj_set(o, "name", bj_s(j->pname)); bj_set(o, "text", bj_s(j->ptext));
            bj_set(o, "done", bj_bool(j->status >= 2));
            if (j->status >= 2 && j->result) { bj_set(o, "items", bj_clone(bj_get(j->result, "items"))); bj_set(o, "failed", bj_clone(bj_get(j->result, "failed"))); }
        }
#if defined(__APPLE__)
        bj_set(o, "reveal_label", bj_s("Arată în Finder"));
#elif defined(_WIN32)
        bj_set(o, "reveal_label", bj_s("Arată în Explorer"));
#else
        bj_set(o, "reveal_label", bj_s("Arată"));
#endif
        plat_unlock(&g_mu);
        res_json(res, 200, o); bj_free(o);
        return;
    }
    if (!strcmp(p, "/api/quick/close") && post) { g_quick_closed = 1; win_close_all(); res_json(res, 200, NULL); return; }
    /* ---------------- arhivatorul local (doar in fereastra aplicatiei) */
    if (!strncmp(p, "/api/local/", 11)) {
        const char *op = p + 11;
        if (!g_api_desktop) { res_error(res, 404, "Indisponibil"); return; }
        if (!strcmp(op, "places") && get) {
            bj *o = bj_obj(), *pl = bj_set(o, "places", bj_arr());
            const char *home = bs_home();
            bj_set(o, "home", bj_s(home));
            bj *x = bj_push(pl, bj_obj()); bj_set(x, "name", bj_s("Acasă")); bj_set(x, "path", bj_s(home));
            const char *subs[3][2] = {{"Desktop", "Desktop"}, {"Documente", "Documents"}, {"Descărcări", "Downloads"}};
            for (int i = 0; i < 3; i++) {
                bs_path_join(tmp, sizeof(tmp), home, subs[i][1]);
                if (bs_isdir(tmp)) { x = bj_push(pl, bj_obj()); bj_set(x, "name", bj_s(subs[i][0])); bj_set(x, "path", bj_s(tmp)); }
            }
#if defined(_WIN32)
            for (char d = 'A'; d <= 'Z'; d++) { char dr[4] = {d, ':', '\\', 0}; if (bs_isdir(dr)) { char nm[3] = {d, ':', 0}; x = bj_push(pl, bj_obj()); bj_set(x, "name", bj_s(nm)); bj_set(x, "path", bj_s(dr)); } }
            bj_set(o, "sep", bj_s("\\"));
#else
            x = bj_push(pl, bj_obj()); bj_set(x, "name", bj_s("Disc")); bj_set(x, "path", bj_s("/"));
            bj_set(o, "sep", bj_s("/"));
#endif
            res_json(res, 200, o); bj_free(o);
            return;
        }
        if (!strcmp(op, "list") && get) {
            char path[4096] = "", hid[8] = "";
            http_query(req->query, "path", path, sizeof(path));
            http_query(req->query, "hidden", hid, sizeof(hid));
            if (!path[0]) snprintf(path, sizeof(path), "%s", bs_home());
            if (!abs_ok(path)) { res_error(res, 400, "Calea trebuie sa fie absoluta"); return; }
            if (!bs_isdir(path)) { res_error(res, 404, "Folderul nu există"); return; }
            list_ctx c = {bj_arr(), !strcmp(hid, "true") || !strcmp(hid, "1"), path, 0};
            if (bs_listdir(path, list_cb, &c)) { bj_free(c.items); res_error(res, 403, "Acces refuzat la acest folder"); return; }
            qsort(c.items->items, c.items->n, sizeof(bj *), cmp_items);
            char parent[4096]; bs_dirname(path, parent, sizeof(parent));
            bj *o = bj_obj();
            bj_set(o, "path", bj_s(path));
            bj_set(o, "parent", strcmp(parent, path) && strcmp(parent, ".") ? bj_s(parent) : bj_null());
            bj_set(o, "items", c.items);
            bj_set(o, "truncated", bj_bool(c.count >= 5000));
            res_json(res, 200, o); bj_free(o);
            return;
        }
        if (!strcmp(op, "info") && get) {
            char path[4096] = "";
            http_query(req->query, "path", path, sizeof(path));
            bs_statinfo st;
            if (!abs_ok(path) || bs_stat(path, &st)) { res_error(res, 404, "Nu există"); return; }
            bj *o = bj_obj();
            bj_set(o, "path", bj_s(path)); bj_set(o, "name", bj_s(bs_basename(path))); bj_set(o, "dir", bj_bool(st.is_dir));
            bj_set(o, "size", bj_i(st.size)); bj_set(o, "mtime", bj_i(st.mtime));
            bj *ai = st.is_dir ? NULL : archive_info(path);
            bj_set(o, "archive", ai ? ai : bj_null());
            res_json(res, 200, o); bj_free(o);
            return;
        }
        if (!strcmp(op, "run") && post) {
            bj *b = body_json(req);
            const char *action = bj_str(bj_get(b, "action")), *obj = bj_str(bj_get(b, "objective")), *pw = bj_str(bj_get(b, "password"));
            const bj *paths = bj_get(b, "paths");
            const char *kind = action && !strcmp(action, "pack") ? "pack_local" : action && !strcmp(action, "pack_one") ? "packone_local"
                             : action && !strcmp(action, "unpack") ? "unpack_local" : action && !strcmp(action, "test") ? "test_local" : NULL;
            if (!kind) { bj_free(b); res_error(res, 400, "Acțiune necunoscută"); return; }
            if (obj && !bs_objective_ok(obj)) { bj_free(b); res_error(res, 400, "Obiectiv invalid"); return; }
            if (!paths || paths->t != BJ_ARR || !paths->n || paths->n > 500) { bj_free(b); res_error(res, 400, "Cai invalide"); return; }
            for (size_t i = 0; i < paths->n; i++) {
                const char *q = bj_str(paths->items[i]);
                if (!abs_ok(q)) { bj_free(b); res_error(res, 400, "Calea trebuie sa fie absoluta"); return; }
                int packing = !strncmp(kind, "pack", 4);
                if (packing ? !bs_exists(q) : (bs_isdir(q) || !bs_exists(q))) {
                    snprintf(tmp, sizeof(tmp), "%s: %s", packing ? "Nu există" : "Nu este un fișier", q);
                    bj_free(b); res_error(res, 400, tmp); return;
                }
            }
            const char *dest = bj_str(bj_get(b, "dest"));
            if (dest && *dest && (!abs_ok(dest) || !bs_isdir(dest))) { bj_free(b); res_error(res, 400, "Folderul de destinație nu există"); return; }
            job *j = new_job(kind);
            j->paths = bj_clone(paths);
            j->opts = bj_clone(b);
            if (obj) snprintf(j->objective, sizeof(j->objective), "%s", obj);
            if (pw) snprintf(j->password, sizeof(j->password), "%s", pw);
            bj_free(b);
            submit(j, res);
            return;
        }
        if (!strcmp(op, "contents") && post) {             /* ce contine o arhiva (ca la deschiderea ei in WinRAR) */
            bj *b = body_json(req);
            const char *q = bj_str(bj_get(b, "path")), *pw = bj_str(bj_get(b, "password"));
            if (!abs_ok(q) || bs_isdir(q) || !bs_is_archive(q)) { bj_free(b); res_error(res, 400, "Nu este o arhivă BitShrink (.bshk)"); return; }
            char e2[BS_ERRLEN] = "";
            bj *o = bs_archive_contents(q, pw && *pw ? pw : NULL, e2);
            bj_free(b);
            if (!o) { res_error(res, 400, e2[0] ? e2 : "Arhiva nu poate fi citită"); return; }
            res_json(res, 200, o); bj_free(o);
            return;
        }
        if (!strcmp(op, "open") && post) {                 /* deschide un fisier din arhiva cu programul lui */
            bj *b = body_json(req);
            const char *q = bj_str(bj_get(b, "path")), *pw = bj_str(bj_get(b, "password")), *ent = bj_str(bj_get(b, "entry"));
            const char *strip = bj_str(bj_get(b, "strip"));
            if (!abs_ok(q) || bs_isdir(q) || !bs_is_archive(q) || !ent || !*ent) { bj_free(b); res_error(res, 400, "Cerere invalidă"); return; }
            u8 rnd[8]; char hx[17], dn[64], dir[4200], e2[BS_ERRLEN] = "";
            bs_random(rnd, 8); bs_hex(rnd, 8, hx);
            snprintf(dn, sizeof(dn), "BitShrink-deschis-%s", hx);
            bs_path_join(dir, sizeof(dir), bs_tmpdir(), dn);
            bs_outcome o;
            const char *sel[1] = {ent};
            int rc = bs_mkdir(dir) ? -1 : bs_unpack_ex(q, pw && *pw ? pw : NULL, dir, 0, sel, 1, strip, NULL, NULL, &o, e2);
            bj_free(b);
            if (rc) { res_error(res, 400, e2[0] ? e2 : "Nu pot deschide fișierul"); return; }
            app_open(o.out);
            bj *r = bj_obj(); bj_set(r, "ok", bj_bool(1)); bj_set(r, "out", bj_s(o.out)); res_json(res, 200, r); bj_free(r);
            return;
        }
        if (!strcmp(op, "reveal") && post) {
            bj *b = body_json(req);
            const char *q = bj_str(bj_get(b, "path"));
            if (!abs_ok(q) || !bs_exists(q)) { bj_free(b); res_error(res, 404, "Nu există"); return; }
            app_reveal(q);
            bj_free(b);
            bj *o = bj_obj(); bj_set(o, "ok", bj_bool(1)); res_json(res, 200, o); bj_free(o);
            return;
        }
        if (!strcmp(op, "trace") && get) {
            char path[4096] = "", ord[8] = "1", lim[16] = "";
            http_query(req->query, "path", path, sizeof(path));
            http_query(req->query, "order", ord, sizeof(ord));
            http_query(req->query, "limit", lim, sizeof(lim));
            int64_t limit = lim[0] ? strtoll(lim, NULL, 10) : BS_TRACE_LIMIT;
            if (limit < 1) limit = 1;
            if (limit > BS_TRACE_MAX) limit = BS_TRACE_MAX;
            if (!abs_ok(path) || bs_isdir(path) || !bs_exists(path)) { res_error(res, 400, "Alegeți un fișier"); return; }
            bs_buf d = {0}; char err[256] = "";
            bs_read_file(path, &d, limit);
            bj *t = bs_bittrace(d.p, (int64_t)d.n, bs_basename(path), atoi(ord), limit, err);
            bs_buf_free(&d);
            if (t) { res_json(res, 200, t); bj_free(t); } else res_error(res, 400, err);
            return;
        }
        if (!strcmp(op, "dropped") && post) {
            bj *b = body_json(req);
            const bj *names = bj_get(b, "names");
            bj *o = bj_obj(), *out = bj_set(o, "paths", bj_arr());
            for (int tries = 0; tries < 20 && names && names->t == BJ_ARR; tries++) {
                plat_lock(&g_mu);
                for (size_t i = 0; i < names->n; i++) {
                    const char *nm = bj_str(names->items[i]);
                    for (int k = 0; nm && k < g_ndropped; k++)
                        if (!strcmp(bs_basename(g_dropped[k]), nm)) {
                            if (bs_exists(g_dropped[k])) bj_push(out, bj_s(g_dropped[k]));
                            free(g_dropped[k]); memmove(g_dropped + k, g_dropped + k + 1, (size_t)(g_ndropped - k - 1) * sizeof(char *)); g_ndropped--;
                            break;
                        }
                }
                plat_unlock(&g_mu);
                if (out->n >= names->n) break;
                plat_sleep_ms(25);
            }
            bj_free(b);
            res_json(res, 200, o); bj_free(o);
            return;
        }
        res_error(res, 404, "Ruta necunoscuta");
        return;
    }
    res_error(res, 404, "Ruta necunoscuta");
}

void api_internal_get(const char *pq, http_res *res) {
    http_req rq; memset(&rq, 0, sizeof(rq));
    snprintf(rq.method, sizeof(rq.method), "GET");
    const char *q = strchr(pq, '?');
    size_t pl = q ? (size_t)(q - pq) : strlen(pq);
    http_urldecode(pq, pl, rq.path, sizeof(rq.path));
    if (q) snprintf(rq.query, sizeof(rq.query), "%s", q + 1);
    snprintf(rq.host, sizeof(rq.host), "127.0.0.1");
    snprintf(rq.token, sizeof(rq.token), "%s", g_token);
    api_handle(&rq, res, NULL);
}
const bs_asset *app_asset(const char *path) {
    for (int i = 0; i < BS_NASSETS; i++) if (!strcmp(BS_ASSETS[i].path, path)) return &BS_ASSETS[i];
    return NULL;
}
void api_handle(const http_req *req, http_res *res, void *ctx) {
    (void)ctx;
    if (!host_ok(req->host)) { res_error(res, 403, "Gazda nepermisa"); return; }
    int unsafe = strcmp(req->method, "GET") && strcmp(req->method, "HEAD") && strcmp(req->method, "OPTIONS");
    if (unsafe && req->origin[0] && strcmp(req->origin, "null")) {
        const char *o = strstr(req->origin, "://");
        if (!o || strcmp(o + 3, req->host)) { res_error(res, 403, "Origine nepermisa"); return; }
    }
    if (!strncmp(req->path, "/api/", 5)) {
        if (strcmp(req->path, "/api/health") && !token_ok(req)) { res_error(res, 403, "Jeton lipsa sau gresit"); return; }
        static double last = 0;
        if (bs_now() - last > 15) { last = bs_now(); cleanup_old(); }
        route(req, res);
        return;
    }
    char path[2100];
    snprintf(path, sizeof(path), "%s", req->path);
    if (!strcmp(path, "/")) snprintf(path, sizeof(path), "/index.html");
    if (!strcmp(path, "/despre") || !strcmp(path, "/despre/")) snprintf(path, sizeof(path), "/despre/index.html");
    const bs_asset *a = app_asset(path);
    if (!a) { res_error(res, 404, "Nu exista"); return; }
    res->status = 200;
    snprintf(res->content_type, sizeof(res->content_type), "%s", a->ctype);
    res->static_body = a->data; res->static_len = a->len;
}
void api_init(const char *token) {
    if (bs_assets_init()) { fprintf(stderr, "BitShrink: interfata incorporata nu a trecut verificarea SHA-256.\n"); exit(1); }
    plat_mutex_init(&g_mu);
    snprintf(g_token, sizeof(g_token), "%s", token);
    uint8_t r[6]; char hx[13]; bs_random(r, 6); bs_hex(r, 6, hx);
    char dn[64]; snprintf(dn, sizeof(dn), "bitshrink-%s", hx);
    bs_path_join(g_work, sizeof(g_work), bs_tmpdir(), dn);
    bs_mkdir(g_work);
}
void api_shutdown(void) {
    plat_lock(&g_mu);
    for (upload *u = g_uploads; u; u = u->next) bs_remove(u->path);
    for (job *j = g_jobs; j; j = j->next) bs_remove(j->out);
    plat_unlock(&g_mu);
    bs_rmdir(g_work);
}
