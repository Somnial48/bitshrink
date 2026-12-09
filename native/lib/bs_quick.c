/* Actiuni rapide, ca intr-un arhivator obisnuit (ca bitshrink/quick.py):
 *   pack:   fisier sau folder -> <nume>.bshk langa el, cu metoda recomandata dupa masuratori
 *   pack_many: mai multe fisiere/foldere -> O SINGURA arhiva „Arhivă.tar.bshk” (ca un .zip), restaurata ca folder
 *   pack_fast: fara masurarea algoritmilor (clic dreapta): SCA 3 direct, plus antete tar separate la foldere
 *   unpack: arhiva .bshk -> fisierul (sau folderul) original, langa arhiva
 *   test:   decomprima in memorie si verifica, fara sa scrie nimic
 * Nimic nu este suprascris: rezultatul primeste „ (2)”, „ (3)”...
 * Folderele trec printr-un tar NECOMPRIMAT (format PAX), marcat cu comentariul „BitShrink folder”;
 * la extragere sunt refuzate caile absolute, „..” si legaturile. */
#include "bs_internal.h"
#include "bs_fs.h"
#include "bs_lib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FOLDER_MARK "BitShrink folder"
#define MAX_FOLDER ((int64_t)2 << 30)

void bs_human_size(double n, char *out, size_t cap) {
    const char *u[] = {"B", "KB", "MB"};
    for (int i = 0; i < 3; i++) {
        if (n < 1024) { if (i == 0) snprintf(out, cap, "%.0f B", n); else snprintf(out, cap, "%.1f %s", n, u[i]); return; }
        n /= 1024;
    }
    snprintf(out, cap, "%.2f GB", n);
}
static void outcome_line(bs_outcome *o) {
    char a[32], b[32];
    const char *name = bs_basename(o->out);
    bs_human_size((double)o->out_bytes, a, sizeof(a));
    if (!strcmp(o->action, "comprimat")) {
        bs_human_size((double)o->in_bytes, b, sizeof(b));
        char share[32] = "";
        if (o->in_bytes) snprintf(share, sizeof(share), " (%.1f%%)", 100.0 * (double)o->out_bytes / (double)o->in_bytes);
        snprintf(o->line, sizeof(o->line), "%s: %s din %s%s, %s, verificat", name, a, b, share, o->label);
    } else snprintf(o->line, sizeof(o->line), "%s: %s restaurați și verificați", name, a);
}
int bs_is_archive(const char *path) {
    bs_buf b = {0};
    int r = bs_read_at(path, 0, 4, &b) == 0 && b.n == 4 && !memcmp(b.p, BS_MAGIC, 4);
    bs_buf_free(&b);
    return r;
}

/* ------------------------------------------------------------ tar (scriere) */
static void octal(char *f, size_t w, uint64_t v) { snprintf(f, w, "%0*llo", (int)w - 1, (unsigned long long)v); }
static int tar_header(bs_buf *t, const char *name, char type, uint64_t size, uint64_t mtime) {
    u8 h[512];
    memset(h, 0, sizeof(h));
    size_t nl = strlen(name);
    memcpy(h, name, nl > 100 ? 100 : nl);
    octal((char *)h + 100, 8, type == '5' ? 0755 : 0644);
    octal((char *)h + 108, 8, 0); octal((char *)h + 116, 8, 0);
    octal((char *)h + 124, 12, size); octal((char *)h + 136, 12, mtime);
    memset(h + 148, ' ', 8);
    h[156] = (u8)type;
    memcpy(h + 257, "ustar\0" "00", 8);
    unsigned sum = 0;
    for (int i = 0; i < 512; i++) sum += h[i];
    snprintf((char *)h + 148, 8, "%06o", sum);
    h[155] = ' ';
    return bs_buf_put(t, h, 512);
}
static int tar_pad(bs_buf *t, uint64_t size) {
    static const u8 z[512] = {0};
    size_t pad = (size_t)((512 - size % 512) % 512);
    return bs_buf_put(t, z, pad);
}
static int pax_record(bs_buf *r, const char *key, const char *val) {
    size_t base = strlen(key) + strlen(val) + 3, len = base;
    for (;;) { char tmp[24]; size_t d = (size_t)snprintf(tmp, sizeof(tmp), "%zu", len); if (base + d == len) break; len = base + d; }
    return bs_buf_printf(r, "%zu %s=%s\n", len, key, val);
}
static int tar_pax(bs_buf *t, char type, const char *name, const bs_buf *rec) {
    char pn[160];
    snprintf(pn, sizeof(pn), type == 'g' ? "pax_global_header" : "././@PaxHeader");
    (void)name;
    return tar_header(t, pn, type, rec->n, 0) || bs_buf_put(t, rec->p, rec->n) || tar_pad(t, rec->n);
}
static int needs_pax(const char *name) {
    if (strlen(name) > 99) return 1;
    for (const u8 *p = (const u8 *)name; *p; p++) if (*p >= 0x80) return 1;
    return 0;
}
static int tar_entry(bs_buf *t, const char *arc, char type, uint64_t size, uint64_t mtime) {
    if (needs_pax(arc)) {
        bs_buf rec = {0};
        int r = pax_record(&rec, "path", arc) || tar_pax(t, 'x', arc, &rec);
        bs_buf_free(&rec);
        if (r) return -1;
    }
    return tar_header(t, arc, type, size, mtime);
}
typedef struct { char **names; int *isdir; int64_t *mtime; int n, cap; } entlist;
static int collect(void *ctx, const char *name, const bs_statinfo *st) {
    entlist *e = (entlist *)ctx;
    if (st->is_link) return 0;                             /* legaturi: sarite */
    if (e->n == e->cap) {
        int nc = e->cap ? e->cap * 2 : 32;
        char **a = realloc(e->names, (size_t)nc * sizeof(char *));
        int *b = realloc(e->isdir, (size_t)nc * sizeof(int));
        int64_t *c = realloc(e->mtime, (size_t)nc * sizeof(int64_t));
        if (!a || !b || !c) { free(a); free(b); free(c); return 1; }
        e->names = a; e->isdir = b; e->mtime = c; e->cap = nc;
    }
    e->names[e->n] = strdup(name); e->isdir[e->n] = st->is_dir; e->mtime[e->n] = st->mtime; e->n++;
    return 0;
}
static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static int walk(bs_buf *t, const char *dir, const char *arcbase, int64_t *total, char *err, int depth) {
    if (depth > 256) { snprintf(err, BS_ERRLEN, "Folder prea adanc"); return -1; }
    entlist e = {0};
    if (bs_listdir(dir, collect, &e)) { snprintf(err, BS_ERRLEN, "Nu pot citi folderul %s", dir); return -1; }
    /* ca os.walk + sorted(dirs) + sorted(files): intai intrarile acestui folder, apoi subfolderele */
    char **dirs = malloc((size_t)(e.n ? e.n : 1) * sizeof(char *)), **files = malloc((size_t)(e.n ? e.n : 1) * sizeof(char *));
    int nd = 0, nf = 0, rc = 0;
    for (int i = 0; i < e.n; i++) { if (e.isdir[i]) dirs[nd++] = e.names[i]; else files[nf++] = e.names[i]; }
    qsort(dirs, (size_t)nd, sizeof(char *), cmp_str);
    qsort(files, (size_t)nf, sizeof(char *), cmp_str);
    char full[4096], arc[4096];
    for (int i = 0; i < nd && !rc; i++) {
        bs_path_join(full, sizeof(full), dir, dirs[i]);
        snprintf(arc, sizeof(arc), "%s/%s/", arcbase, dirs[i]);
        bs_statinfo st; bs_stat(full, &st);
        rc = tar_entry(t, arc, '5', 0, (uint64_t)st.mtime);
    }
    for (int i = 0; i < nf && !rc; i++) {
        bs_path_join(full, sizeof(full), dir, files[i]);
        bs_statinfo st;
        if (bs_stat(full, &st) || st.is_dir) continue;
        *total += st.size;
        if (*total > MAX_FOLDER) { snprintf(err, BS_ERRLEN, "Folderul depășește 2 GB; comprimați-l pe bucăți."); rc = -1; break; }
        bs_buf data = {0};
        if (bs_read_file(full, &data, -1)) { snprintf(err, BS_ERRLEN, "Nu pot citi %s", files[i]); bs_buf_free(&data); rc = -1; break; }
        snprintf(arc, sizeof(arc), "%s/%s", arcbase, files[i]);
        rc = tar_entry(t, arc, '0', data.n, (uint64_t)st.mtime) || bs_buf_put(t, data.p, data.n) || tar_pad(t, data.n);
        bs_buf_free(&data);
    }
    for (int i = 0; i < nd && !rc; i++) {
        bs_path_join(full, sizeof(full), dir, dirs[i]);
        snprintf(arc, sizeof(arc), "%s/%s", arcbase, dirs[i]);
        rc = walk(t, full, arc, total, err, depth + 1);
    }
    for (int i = 0; i < e.n; i++) free(e.names[i]);
    free(e.names); free(e.isdir); free(e.mtime); free(dirs); free(files);
    return rc;
}
static int tar_folder(const char *folder, bs_buf *t, int64_t *files_total, char *err) {
    bs_buf rec = {0};
    if (pax_record(&rec, "comment", FOLDER_MARK) || tar_pax(t, 'g', NULL, &rec)) { bs_buf_free(&rec); return -1; }
    bs_buf_free(&rec);
    int64_t total = 0;
    if (walk(t, folder, bs_basename(folder), &total, err, 0)) return -1;
    if (files_total) *files_total = total;                 /* marimea reala a folderului: suma fisierelor */
    static const u8 z[1024] = {0};
    return bs_buf_put(t, z, 1024);
}

/* mai multe elemente in acelasi tar: fiecare fisier/folder sta in varf, cu numele lui; la restaurare intra
 * toate intr-un folder nou cu numele arhivei (ca la .zip). Un singur element = exact tar_folder. */
static int tar_items(const char *const *paths, int n, bs_buf *t, int64_t *files_total, char *err) {
    bs_buf rec = {0};
    if (pax_record(&rec, "comment", FOLDER_MARK) || tar_pax(t, 'g', NULL, &rec)) { bs_buf_free(&rec); return -1; }
    bs_buf_free(&rec);
    int64_t total = 0;
    for (int i = 0; i < n; i++) {
        const char *base = bs_basename(paths[i]);
        for (int k = 0; k < i; k++)
            if (!strcmp(bs_basename(paths[k]), base)) { snprintf(err, BS_ERRLEN, "Două elemente au același nume: %s", base); return -1; }
        bs_statinfo st;
        if (bs_stat(paths[i], &st)) { snprintf(err, BS_ERRLEN, "Nu pot citi %s", base); return -1; }
        char arc[4096];
        if (st.is_dir) {
            snprintf(arc, sizeof(arc), "%s/", base);
            if (tar_entry(t, arc, '5', 0, (uint64_t)st.mtime) || walk(t, paths[i], base, &total, err, 0)) return -1;
        } else {
            total += st.size;
            if (total > MAX_FOLDER) { snprintf(err, BS_ERRLEN, "Fișierele depășesc 2 GB; comprimați-le pe bucăți."); return -1; }
            bs_buf data = {0};
            if (bs_read_file(paths[i], &data, -1)) { snprintf(err, BS_ERRLEN, "Nu pot citi %s", base); bs_buf_free(&data); return -1; }
            int rc = tar_entry(t, base, '0', data.n, (uint64_t)st.mtime) || bs_buf_put(t, data.p, data.n) || tar_pad(t, data.n);
            bs_buf_free(&data);
            if (rc) return -1;
        }
    }
    if (files_total) *files_total = total;
    static const u8 z[1024] = {0};
    return bs_buf_put(t, z, 1024);
}

/* ------------------------------------------------------------ tar (citire sigura) */
static uint64_t num_field(const u8 *f, size_t w) {
    if (f[0] & 0x80) { uint64_t v = 0; for (size_t i = 1; i < w; i++) v = v << 8 | f[i]; return v; }   /* baza 256 */
    uint64_t v = 0;
    for (size_t i = 0; i < w && f[i]; i++) if (f[i] >= '0' && f[i] <= '7') v = v * 8 + (uint64_t)(f[i] - '0');
    return v;
}
static void pax_parse(const u8 *d, size_t n, char *path, size_t pcap, char *comment, size_t ccap, int64_t *size) {
    size_t i = 0;
    while (i < n) {
        size_t len = 0, j = i;
        while (j < n && d[j] >= '0' && d[j] <= '9') len = len * 10 + (size_t)(d[j++] - '0');
        if (!len || i + len > n || j >= n || d[j] != ' ') return;
        const u8 *kv = d + j + 1, *end = d + i + len - 1;
        const u8 *eq = memchr(kv, '=', (size_t)(end - kv));
        if (eq) {
            size_t kl = (size_t)(eq - kv), vl = (size_t)(end - eq - 1);
            if (kl == 4 && !memcmp(kv, "path", 4) && path && vl < pcap) { memcpy(path, eq + 1, vl); path[vl] = 0; }
            if (kl == 7 && !memcmp(kv, "comment", 7) && comment && vl < ccap) { memcpy(comment, eq + 1, vl); comment[vl] = 0; }
            if (kl == 4 && !memcmp(kv, "size", 4) && size) { char tmp[24]; size_t k = vl < 23 ? vl : 23; memcpy(tmp, eq + 1, k); tmp[k] = 0; *size = strtoll(tmp, NULL, 10); }
        }
        i += len;
    }
}
static int is_folder_tar(const u8 *d, size_t n) {
    if (n < 1024 || d[156] != 'g') return 0;
    uint64_t sz = num_field(d + 124, 12);
    if (512 + sz > n) return 0;
    char comment[64] = "";
    pax_parse(d + 512, (size_t)sz, NULL, 0, comment, sizeof(comment), NULL);
    return !strcmp(comment, FOLDER_MARK);
}
/* marimea reala a unui folder impachetat de BitShrink (suma fisierelor obisnuite din tar); -1 daca nu e unul */
static int safe_rel(const char *in, char *out, size_t cap);
/* continutul unui tar (doar citire): [{path, size, dir, mtime}], caile cu „/” ca in interfata */
static void tar_list(const u8 *d, size_t n, bj *arr) {
    size_t i = 0;
    char longpath[4096] = "";
    int64_t xsize = -1;
    while (i + 512 <= n) {
        const u8 *h = d + i;
        int zero = 1;
        for (int k = 0; k < 512 && zero; k++) zero = h[k] == 0;
        if (zero) break;
        uint64_t size = num_field(h + 124, 12), mtime = num_field(h + 136, 12);
        char type = (char)h[156];
        if (xsize >= 0 && (type == '0' || type == 0)) size = (uint64_t)xsize;
        if (i + 512 + size > n) break;
        const u8 *data = d + i + 512;
        if (type == 'x') pax_parse(data, (size_t)size, longpath, sizeof(longpath), NULL, 0, &xsize);
        else if (type == 'L') { size_t k = size < sizeof(longpath) - 1 ? (size_t)size : sizeof(longpath) - 1; memcpy(longpath, data, k); longpath[k] = 0; }
        else if (type == '0' || type == 0 || type == '5') {
            char name[4096], rel[4096];
            if (longpath[0]) snprintf(name, sizeof(name), "%s", longpath);
            else {
                char pre[156] = "", nm[101] = "";
                memcpy(nm, h, 100);
                if (!memcmp(h + 257, "ustar", 5)) memcpy(pre, h + 345, 155);
                snprintf(name, sizeof(name), "%s%s%s", pre, pre[0] ? "/" : "", nm);
            }
            if (safe_rel(name, rel, sizeof(rel)) == 0) {
                for (char *c = rel; *c; c++) if (*c == '\\') *c = '/';
                bj *e = bj_push(arr, bj_obj());
                bj_set(e, "path", bj_s(rel)); bj_set(e, "size", bj_i(type == '5' ? 0 : (int64_t)size));
                bj_set(e, "dir", bj_bool(type == '5')); bj_set(e, "mtime", bj_i((int64_t)mtime));
            }
            longpath[0] = 0; xsize = -1;
        } else { longpath[0] = 0; xsize = -1; }
        i += 512 + (size_t)((size + 511) / 512 * 512);
    }
}
int64_t bs_folder_files_total(const u8 *d, size_t n) {
    if (!is_folder_tar(d, n)) return -1;
    size_t i = 0; int64_t total = 0, xsize = -1;
    while (i + 512 <= n) {
        const u8 *h = d + i;
        int zero = 1;
        for (int k = 0; k < 512 && zero; k++) zero = h[k] == 0;
        if (zero) break;
        uint64_t size = num_field(h + 124, 12);
        char type = (char)h[156];
        if (xsize >= 0 && (type == '0' || type == 0)) size = (uint64_t)xsize;
        if (size > n || i + 512 + size > n) return -1;
        if (type == 'x') pax_parse(h + 512, (size_t)size, NULL, 0, NULL, 0, &xsize);
        else { if (type == '0' || type == 0 || type == '7') total += (int64_t)size; xsize = -1; }
        i += 512 + (size_t)((size + 511) / 512 * 512);
    }
    return total;
}
/* cale relativa sigura: fara „/” la inceput, fara litera de disc, fara „..”; separatoare native */
static int safe_rel(const char *in, char *out, size_t cap) {
    char tmp[4096]; size_t k = 0;
    while (in[0] == '.' && in[1] == '/') in += 2;
    if (!*in || in[0] == '/' || in[0] == '\\' || (in[0] && in[1] == ':')) return -1;
    for (const char *p = in; *p; ) {
        const char *q = p;
        while (*q && *q != '/' && *q != '\\') q++;
        size_t L = (size_t)(q - p);
        if ((L == 2 && p[0] == '.' && p[1] == '.') || L > 255) return -1;
        if (L && !(L == 1 && p[0] == '.')) {
            if (k && k + 1 < sizeof(tmp)) tmp[k++] = BS_SEP[0];
            if (k + L >= sizeof(tmp)) return -1;
            for (size_t i = 0; i < L; i++) { char c = p[i]; if ((unsigned char)c < 32 || c == ':') return -1; tmp[k++] = c; }
        }
        p = *q ? q + 1 : q;
    }
    tmp[k] = 0;
    if (!k || k >= cap) return -1;
    memcpy(out, tmp, k + 1);
    return 0;
}
static int mkdirs(const char *root, const char *rel) {
    char path[4200]; size_t rl = strlen(root);
    snprintf(path, sizeof(path), "%s", root);
    for (const char *p = rel; *p;) {
        const char *q = p;
        while (*q && *q != BS_SEP[0]) q++;
        if (strlen(path) + 1 + (size_t)(q - p) >= sizeof(path)) return -1;
        size_t L = strlen(path);
        path[L] = BS_SEP[0]; memcpy(path + L + 1, p, (size_t)(q - p)); path[L + 1 + (q - p)] = 0;
        if (!bs_isdir(path) && bs_mkdir(path)) return -1;
        p = *q ? q + 1 : q;
    }
    (void)rl;
    return 0;
}
/* selectia din arhiva (ca in WinRAR): o intrare e extrasa daca e chiar elementul ales sau e in interiorul lui;
 * strip = folderul din arhiva in care se afla utilizatorul (se scoate din cale, ca rezultatul sa nu-l repete) */
static int sel_match(const char *rel, const char *const *sel, int nsel) {
    if (nsel <= 0) return 1;
    for (int i = 0; i < nsel; i++) {
        size_t L = strlen(sel[i]);
        if (!L) return 1;
        if (!strncmp(rel, sel[i], L) && (rel[L] == 0 || rel[L] == BS_SEP[0])) return 1;
    }
    return 0;
}
static const char *strip_prefix(const char *rel, const char *strip) {
    size_t L = strip ? strlen(strip) : 0;
    if (!L) return rel;
    if (!strncmp(rel, strip, L) && rel[L] == BS_SEP[0] && rel[L + 1]) return rel + L + 1;
    return NULL;                                           /* in afara folderului curent: nu se extrage */
}
static void to_native(const char *in, char *out, size_t cap) {   /* caile din interfata au „/” */
    size_t k = 0;
    for (; *in && k + 1 < cap; in++) out[k++] = (*in == '/' || *in == '\\') ? BS_SEP[0] : *in;
    while (k && out[k - 1] == BS_SEP[0]) k--;
    out[k] = 0;
}
static int tar_extract_sel(const u8 *d, size_t n, const char *dest, const char *const *sel, int nsel, const char *strip, char *err);
static int tar_extract(const u8 *d, size_t n, const char *dest, char *err) { return tar_extract_sel(d, n, dest, NULL, 0, NULL, err); }
static int tar_extract_sel(const u8 *d, size_t n, const char *dest, const char *const *sel, int nsel, const char *strip, char *err) {
    size_t i = 0;
    char longpath[4096] = "";
    int64_t xsize = -1;
    while (i + 512 <= n) {
        const u8 *h = d + i;
        int zero = 1;
        for (int k = 0; k < 512 && zero; k++) zero = h[k] == 0;
        if (zero) break;
        uint64_t size = num_field(h + 124, 12);
        char type = (char)h[156];
        if (xsize >= 0 && (type == '0' || type == 0)) size = (uint64_t)xsize;
        if (i + 512 + size > n) { snprintf(err, BS_ERRLEN, "Arhiva tar trunchiata"); return -1; }
        const u8 *data = d + i + 512;
        if (type == 'x') { pax_parse(data, (size_t)size, longpath, sizeof(longpath), NULL, 0, &xsize); }
        else if (type == 'L') { size_t k = size < sizeof(longpath) - 1 ? (size_t)size : sizeof(longpath) - 1; memcpy(longpath, data, k); longpath[k] = 0; }
        else if (type == '0' || type == 0 || type == '5') {
            char name[4096];
            if (longpath[0]) snprintf(name, sizeof(name), "%s", longpath);
            else {
                char pre[156] = "", nm[101] = "";
                memcpy(nm, h, 100);
                if (!memcmp(h + 257, "ustar", 5)) memcpy(pre, h + 345, 155);
                snprintf(name, sizeof(name), "%s%s%s", pre, pre[0] ? "/" : "", nm);
            }
            char rel0[4096], *rel = rel0;
            const char *rs = NULL;
            if (safe_rel(name, rel0, sizeof(rel0)) == 0 && sel_match(rel0, sel, nsel) && (rs = strip_prefix(rel0, strip)) != NULL) {
                rel = (char *)rs;
                if (type == '5') { if (mkdirs(dest, rel)) { snprintf(err, BS_ERRLEN, "Nu pot crea folderul %s", rel); return -1; } }
                else {
                    char parent[4096];
                    bs_dirname(rel, parent, sizeof(parent));
                    if (strcmp(parent, ".") && mkdirs(dest, parent)) { snprintf(err, BS_ERRLEN, "Nu pot crea folderul %s", parent); return -1; }
                    char full[4200];
                    bs_path_join(full, sizeof(full), dest, rel);
                    FILE *f = bs_fopen(full, "wb");
                    if (!f || fwrite(data, 1, (size_t)size, f) != size) { if (f) fclose(f); snprintf(err, BS_ERRLEN, "Nu pot scrie %s", rel); return -1; }
                    fclose(f);
                }
            }
            longpath[0] = 0; xsize = -1;
        } else { longpath[0] = 0; xsize = -1; }            /* legaturi, dispozitive: sarite */
        i += 512 + (size_t)((size + 511) / 512 * 512);
    }
    return 0;
}

/* ------------------------------------------------------------ actiuni */
static void say0(bs_progress_cb say, void *ctx, const char *t) { if (say) say(ctx, t); }
static void abs_path(const char *in, char *out, size_t cap) {
    bs_abspath(in, out, cap);
    size_t k = strlen(out);
    while (k > 1 && (out[k - 1] == '/' || out[k - 1] == '\\') && !(k == 3 && out[1] == ':')) out[--k] = 0;
}
/* comprima si verifica (decomprimare + comparare); la eroare nu ramane nimic alocat in r */
static int compress_checked(const bs_buf *data, const char *name, bs_config *cfg, const char *password, bs_run_result *r, char *err) {
    memset(r, 0, sizeof(*r));                             /* verificarea completa; la SCA, decodarea merge in paralel */
    return bs_compress_verified(data->p, (int64_t)data->n, name, cfg, password, r, err);
}
/* Daca arhiva ar iesi mai mare decat originalul (fisierul, sau suma fisierelor din folder), se incearca
 * variantele care pastreaza marimea: antetele tar separate + SCA (foldere cu continut deja comprimat)
 * si stocarea. Ramane cea mai mica arhiva verificata. */
void bs_keep_original_size(const bs_buf *data, const char *name, int folder, int64_t original, const char *password,
                           bs_config *cfg, char **label, bs_run_result *r, bs_progress_cb say, void *ctx) {
    if ((int64_t)r->archive.n <= original || !data->n) return;
    say0(say, ctx, "Arhiva ar ieși mai mare decât originalul; încerc să păstrez dimensiunea...");
    const char *alts[2] = {folder && bs_find_algo("sca") ? "{\"algo\":\"sca\",\"params\":{},\"chain\":[[\"tar-split\",{}]]}" : NULL,
                           "{\"algo\":\"store\",\"params\":{},\"chain\":[]}"};
    for (int i = 0; i < 2; i++) {
        if (!alts[i]) continue;
        bj *j = bj_parse(alts[i], strlen(alts[i]));
        bs_config c2; char e3[BS_ERRLEN]; bs_run_result r2;
        int ok = j && bs_config_from_json(j, &c2, e3) == 0;
        bj_free(j);
        if (!ok) continue;
        char *l2 = bs_config_label(&c2);                    /* aceeasi metoda ca prima incercare: nu se repeta */
        int same = l2 && *label && !strcmp(l2, *label);
        free(l2);
        if (same) { bs_config_free(&c2); continue; }
        if (compress_checked(data, name, &c2, password, &r2, e3) == 0 && r2.archive.n < r->archive.n) {
            bs_run_free(r); *r = r2;
            bs_config_free(cfg); *cfg = c2;
            free(*label); *label = bs_config_label(cfg);
        } else {
            if (r2.archive.p) bs_run_free(&r2);
            bs_config_free(&c2);
        }
    }
}
/* metodele fixe ale actiunii rapide (clic dreapta): fara masurare, cea mai buna compresie fara sa incerce totul */
#define FAST_FILE "{\"algo\":\"sca\",\"params\":{},\"chain\":[]}"
#define FAST_FOLDER "{\"algo\":\"sca\",\"params\":{},\"chain\":[[\"tar-split\",{}]]}"
#define FAST "fast"
/* cfg_json: metoda impusa ({"algo":..,"params":..,"chain":..}); NULL = aleasa prin masurare (bs_analyze);
 * FAST = SCA direct (foldere: cu antetele tar separate). n > 1: toate elementele intr-o singura arhiva. */
static int pack_impl(const char *const *paths_in, int n, const char *objective, const char *cfg_json, const char *password, const char *outname, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    memset(o, 0, sizeof(*o));
    if (n < 1 || n > 4096) { snprintf(err, BS_ERRLEN, "Nimic de comprimat"); return -1; }
    char **abs = calloc((size_t)n, sizeof(char *));
    if (!abs) { snprintf(err, BS_ERRLEN, "Memorie insuficientă"); return -1; }
    int bad = 0;
    int m = 0;                                            /* aceeasi cale data de doua ori: o singura data */
    for (int i = 0; i < n && !bad; i++) {
        abs[m] = malloc(4096);
        if (!abs[m]) { snprintf(err, BS_ERRLEN, "Memorie insuficientă"); bad = 1; break; }
        abs_path(paths_in[i], abs[m], 4096);
        int dup = 0;
        for (int k = 0; k < m && !dup; k++) dup = !strcmp(abs[k], abs[m]);
        if (dup) { free(abs[m]); abs[m] = NULL; continue; }
        if (!bs_exists(abs[m])) { snprintf(err, BS_ERRLEN, "Nu există: %s", abs[m]); bad = 1; }
        m++;
    }
    if (!bad) n = m;
    char path[4096]; snprintf(path, sizeof(path), "%s", bad ? "" : abs[0]);
    char name[512], work[4200] = "", here[4096];
    bs_buf data = {0};
    int tmpfile = 0, folder = !bad && (n > 1 || bs_isdir(path));
    int64_t original = 0;
    if (!bad) {
        snprintf(name, sizeof(name), "%s", bs_basename(path));
        bs_dirname(path, here, sizeof(here));
    }
    if (!bad && folder) {
        say0(say, ctx, n > 1 ? "Adun fișierele într-o singură arhivă..." : "Adun fișierele din folder...");
        if (n > 1) snprintf(name, sizeof(name), "Arhivă.tar"); else snprintf(name, sizeof(name), "%s.tar", bs_basename(path));
        if ((n > 1 ? tar_items((const char *const *)abs, n, &data, &original, err) : tar_folder(path, &data, &original, err))) bad = 1;
        if (!bad && !cfg_json) {                              /* doar masurarea are nevoie de un fisier */
            u8 rnd[8]; char hx[17]; bs_random(rnd, 8); bs_hex(rnd, 8, hx);
            char tn[64]; snprintf(tn, sizeof(tn), "bitshrink-%s.tar", hx);
            bs_path_join(work, sizeof(work), bs_tmpdir(), tn);
            if (bs_write_new(work, data.p, data.n)) { snprintf(err, BS_ERRLEN, "Nu pot scrie in folderul temporar"); bad = 1; }
            else tmpfile = 1;
        }
    } else if (!bad) {
        snprintf(work, sizeof(work), "%s", path);
        if (bs_read_file(path, &data, -1)) { snprintf(err, BS_ERRLEN, "Nu pot citi %s", path); bad = 1; }
        original = (int64_t)data.n;
    }
    for (int i = 0; i < n; i++) free(abs[i]);             /* intrarile nefolosite sunt NULL (calloc) */
    free(abs);
    if (bad) { bs_buf_free(&data); return -1; }
    char fast_json[200];
    if (cfg_json && !strcmp(cfg_json, FAST)) {               /* actiunea rapida: decide asistentul, fara masurare */
        cfg_json = !bs_find_algo("sca") ? NULL : folder ? FAST_FOLDER : FAST_FILE;
        bs_profile pf; bs_buf pr = {0}; int t[16];
        if (cfg_json && !folder && data.n && !bs_inspect_file(path, name, &pf) && !bs_asistent_proba(path, original, &pr)) {
            bs_asistent_trasaturi(pr.p, pr.n, original, pf.stride, t);
            if (pf.compressed || bs_asistent_stocheaza(t)) cfg_json = "{\"algo\":\"store\",\"params\":{},\"chain\":[]}";
            else if (pf.stride > 1 && pf.stride <= (1 << 24)) {  /* randuri de lungime fixa: contextele 2D ale SCA */
                snprintf(fast_json, sizeof(fast_json), "{\"algo\":\"sca\",\"params\":{\"stride\":%lld},\"chain\":[]}", (long long)pf.stride);
                cfg_json = fast_json;
            }
        }
        bs_buf_free(&pr);
    }
    if (!cfg_json && !work[0]) {                              /* fara SCA: masurare, deci tot avem nevoie de fisier */
        u8 rnd[8]; char hx[17]; bs_random(rnd, 8); bs_hex(rnd, 8, hx);
        char tn[64]; snprintf(tn, sizeof(tn), "bitshrink-%s.tar", hx);
        bs_path_join(work, sizeof(work), bs_tmpdir(), tn);
        if (bs_write_new(work, data.p, data.n)) { snprintf(err, BS_ERRLEN, "Nu pot scrie in folderul temporar"); bs_buf_free(&data); return -1; }
        tmpfile = 1;
    }
    bs_config cfg;
    if (data.n == 0) bs_config_simple(&cfg, "store");
    else if (cfg_json) {
        bj *j = bj_parse(cfg_json, strlen(cfg_json));
        int bad = !j || bs_config_from_json(j, &cfg, err);
        bj_free(j);
        if (bad) { if (!err[0]) snprintf(err, BS_ERRLEN, "Metoda ceruta este invalida"); bs_buf_free(&data); if (tmpfile) bs_remove(work); return -1; }
    } else {
        say0(say, ctx, "Măsor algoritmii pe conținut...");
        bj *a = bs_analyze(work, name, objective ? objective : "echilibrat", 8.0, NULL, NULL, err);
        const bj *rec = a ? bj_get(a, "recommended") : NULL;
        if (!a || !rec || rec->t != BJ_OBJ || bs_config_from_json(bj_get(rec, "config"), &cfg, err)) {
            if (a && (!rec || rec->t != BJ_OBJ)) snprintf(err, BS_ERRLEN, "Niciun algoritm nu a reușit pe acest fișier.");
            bj_free(a); bs_buf_free(&data); if (tmpfile) bs_remove(work); return -1;
        }
        bj_free(a);
    }
    if (tmpfile) bs_remove(work);
    if (n > 1) snprintf(path, sizeof(path), "%s", here);      /* sursa: folderul in care stateau elementele */
    char *label = bs_config_label(&cfg), msg[400];
    snprintf(msg, sizeof(msg), "Comprim cu %s și verific...", label);
    say0(say, ctx, msg);
    bs_run_result r;
    if (compress_checked(&data, name, &cfg, password, &r, err)) { free(label); bs_config_free(&cfg); bs_buf_free(&data); return -1; }
    bs_keep_original_size(&data, name, folder, original, password, &cfg, &label, &r, say, ctx);
    char target[4200], out[4200];
    char fn[600]; snprintf(fn, sizeof(fn), "%s.bshk", name);
    if (outname && *outname) {                             /* numele ales in fereastra „Comprima” */
        char sn[512]; bs_safe_name(outname, sn, sizeof(sn));
        size_t sl = strlen(sn);
        if (sn[0]) snprintf(fn, sizeof(fn), "%s%s", sn, sl > 5 && !strcmp(sn + sl - 5, ".bshk") ? "" : ".bshk");
    }
    bs_path_join(target, sizeof(target), here, fn);
    bs_free_path(target, out, sizeof(out));
    if (bs_write_new(out, r.archive.p, r.archive.n)) {
        snprintf(err, BS_ERRLEN, "Nu pot scrie %s", out); bs_run_free(&r); free(label); bs_config_free(&cfg); bs_buf_free(&data); return -1;
    }
    snprintf(o->action, sizeof(o->action), "comprimat");
    snprintf(o->source, sizeof(o->source), "%s", path);
    snprintf(o->out, sizeof(o->out), "%s", out);
    snprintf(o->label, sizeof(o->label), "%s", label);
    o->in_bytes = original; o->out_bytes = (int64_t)r.archive.n;              /* folder: suma fisierelor, nu tar-ul */
    outcome_line(o);
    bs_run_free(&r); free(label); bs_config_free(&cfg); bs_buf_free(&data);
    return 0;
}
int bs_pack(const char *path, const char *objective, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    return pack_impl(&path, 1, objective, NULL, password, NULL, say, ctx, o, err);
}
int bs_pack_with(const char *path, const char *cfg_json, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    return pack_impl(&path, 1, NULL, cfg_json, password, NULL, say, ctx, o, err);
}
int bs_pack_many(const char *const *paths, int n, const char *objective, const char *cfg_json, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    return pack_impl(paths, n, objective, cfg_json, password, NULL, say, ctx, o, err);
}
int bs_pack_named(const char *const *paths, int n, const char *objective, const char *outname, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    return pack_impl(paths, n, objective, NULL, password, outname, say, ctx, o, err);
}
int bs_pack_fast(const char *const *paths, int n, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    return pack_impl(paths, n, NULL, FAST, password, NULL, say, ctx, o, err);
}
/* numele de baza al arhivei, fara „.bshk” si „.tar” (folderul nou primeste numele fisierului arhiva, ca la .zip) */
static void archive_stem_of(const char *path, char *out, size_t cap) {
    char stem[600]; snprintf(stem, sizeof(stem), "%s", bs_basename(path));
    size_t sl = strlen(stem);
    if (sl > 5 && !strcmp(stem + sl - 5, ".bshk")) stem[sl -= 5] = 0;
    if (sl > 4 && !strcmp(stem + sl - 4, ".tar")) stem[sl -= 4] = 0;
    bs_safe_name(stem, out, cap);
    if (!out[0]) snprintf(out, cap, "Arhivă");
}
/* restaurarea, ca in WinRAR:
 *   dest NULL = langa arhiva; altfel folderul ales (trebuie sa existe)
 *   subfolder = totul intr-un folder nou cu numele arhivei („Extrage in «nume»”)
 *   sel/nsel = doar elementele alese din arhiva (cai cu „/”), strip = folderul din arhiva in care se afla utilizatorul
 * Nimic nu se suprascrie: rezultatele primesc „ (2)”, „ (3)”... */
static int restore_ex(const char *path, const char *password, const char *dest, int subfolder, const char *const *sel_in, int nsel,
                      const char *strip_in, bs_progress_cb say, void *ctx, bs_outcome *o, char *err, int write) {
    memset(o, 0, sizeof(*o));
    char here[4096]; bs_dirname(path, here, sizeof(here));
    char base[4096]; snprintf(base, sizeof(base), "%s", dest && *dest ? dest : here);
    if (write && !bs_isdir(base)) { snprintf(err, BS_ERRLEN, "Folderul de destinație nu există: %s", base); return -1; }
    bs_buf blob = {0};
    if (bs_read_file(path, &blob, -1)) { snprintf(err, BS_ERRLEN, "Nu pot citi %s", path); return -1; }
    say0(say, ctx, write ? "Restaurez și verific..." : "Decomprim în memorie și verific eticheta SHA-256...");
    bs_restored r;
    if (bs_archive_decompress(blob.p, (int64_t)blob.n, password, BS_MAX_OUTPUT, &r, err)) { bs_buf_free(&blob); return -1; }
    o->in_bytes = (int64_t)blob.n;
    bs_buf_free(&blob);
    snprintf(o->source, sizeof(o->source), "%s", path);
    if (!write) {
        snprintf(o->action, sizeof(o->action), "testat");
        o->out_bytes = r.n;
        snprintf(o->out, sizeof(o->out), "%s", path);
        char sz[32]; bs_human_size((double)r.n, sz, sizeof(sz));
        snprintf(o->line, sizeof(o->line), "%s: corectă, %s verificați (%s)", bs_basename(path), sz, bj_str(bj_get(bj_get(r.header, "algo"), "key")));
        bs_restored_free(&r);
        return 0;
    }
    bs_buf file = {0}; char name[300];
    if (bs_restored_file(&r, &file, name, sizeof(name), err)) { bs_restored_free(&r); return -1; }
    char safe[300]; bs_safe_name(name, safe, sizeof(safe));
    size_t L = strlen(safe);
    int folder = !strcmp(r.kind, "file") && L > 4 && !strcmp(safe + L - 4, ".tar") && is_folder_tar(file.p, file.n);
    bs_restored_free(&r);
    char stem[600]; archive_stem_of(path, stem, sizeof(stem));
    char target[4200], out[4200];
    if (subfolder) {                                       /* „Extrage in «nume»”: un folder nou, gol */
        bs_path_join(target, sizeof(target), base, stem);
        bs_free_path(target, out, sizeof(out));
        if (bs_mkdir(out)) { snprintf(err, BS_ERRLEN, "Nu pot crea folderul %s", out); bs_buf_free(&file); return -1; }
        snprintf(base, sizeof(base), "%s", out);
    }
    if (folder) {
        char *selv[256]; int ns = 0;                       /* selectia, cu separatorul sistemului */
        for (int i = 0; i < nsel && ns < 256; i++) { selv[ns] = malloc(4096); if (selv[ns]) to_native(sel_in[i], selv[ns++], 4096); }
        char strip[4096] = ""; if (strip_in && *strip_in) to_native(strip_in, strip, sizeof(strip));
        u8 rnd[8]; char hx[17], sn[64], stage[4200];
        bs_random(rnd, 8); bs_hex(rnd, 8, hx);
        snprintf(sn, sizeof(sn), ".bitshrink-%s", hx);
        bs_path_join(stage, sizeof(stage), base, sn);
        int bad = bs_mkdir(stage) || tar_extract_sel(file.p, file.n, stage, (const char *const *)selv, ns, strip, err);
        for (int i = 0; i < ns; i++) free(selv[i]);
        if (bad) { if (!err[0]) snprintf(err, BS_ERRLEN, "Nu pot extrage folderul"); bs_rmdir(stage); bs_buf_free(&file); return -1; }
        entlist e = {0};
        bs_listdir(stage, collect, &e);
        int rc = 0;
        if (!e.n) { bs_rmdir(stage); snprintf(err, BS_ERRLEN, "Nimic de extras din selecție"); bs_buf_free(&file); return -1; }
        if (e.n == 1 || subfolder || nsel > 0) {           /* fiecare element in varf merge direct in destinatie */
            for (int i = 0; i < e.n && !rc; i++) {
                char src[4200], dst[4200];
                bs_path_join(src, sizeof(src), stage, e.names[i]); bs_path_join(target, sizeof(target), base, e.names[i]);
                bs_free_path(target, dst, sizeof(dst));
                rc = bs_rename(src, dst);
                if (i == 0) snprintf(out, sizeof(out), "%s", dst);
            }
            if (e.n > 1) snprintf(out, sizeof(out), "%s", base);
        } else {                                           /* toata arhiva, mai multe elemente: folder cu numele arhivei */
            bs_path_join(target, sizeof(target), base, stem);
            bs_free_path(target, out, sizeof(out));
            rc = bs_mkdir(out);
            for (int i = 0; i < e.n && !rc; i++) {
                char src[4200], dst[4200];
                bs_path_join(src, sizeof(src), stage, e.names[i]); bs_path_join(dst, sizeof(dst), out, e.names[i]);
                rc = bs_rename(src, dst);
            }
        }
        if (subfolder) snprintf(out, sizeof(out), "%s", base);
        for (int i = 0; i < e.n; i++) free(e.names[i]);
        free(e.names); free(e.isdir); free(e.mtime);
        bs_rmdir(stage);
        if (rc) { snprintf(err, BS_ERRLEN, "Nu pot muta folderul restaurat"); bs_buf_free(&file); return -1; }
    } else {
        bs_path_join(target, sizeof(target), base, safe);
        bs_free_path(target, out, sizeof(out));
        if (bs_write_new(out, file.p, file.n)) { snprintf(err, BS_ERRLEN, "Nu pot scrie %s", out); bs_buf_free(&file); return -1; }
    }
    snprintf(o->action, sizeof(o->action), "restaurat");
    snprintf(o->out, sizeof(o->out), "%s", out);
    o->out_bytes = (int64_t)file.n;
    outcome_line(o);
    bs_buf_free(&file);
    return 0;
}
static int restore_to(const char *path, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err, int write) {
    return restore_ex(path, password, NULL, 0, NULL, 0, NULL, say, ctx, o, err, write);
}
int bs_unpack_ex(const char *path, const char *password, const char *dest, int subfolder, const char *const *sel, int nsel,
                 const char *strip, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    char p[4096]; abs_path(path, p, sizeof(p));
    return restore_ex(p, password, dest, subfolder, sel, nsel, strip, say, ctx, o, err, 1);
}
/* ce contine o arhiva (ca fereastra WinRAR/7-Zip cand deschizi o arhiva): se decomprima in memorie si se verifica */
bj *bs_archive_contents(const char *path_in, const char *password, char *err) {
    char path[4096]; abs_path(path_in, path, sizeof(path));
    bs_buf blob = {0};
    if (bs_read_file(path, &blob, -1)) { snprintf(err, BS_ERRLEN, "Nu pot citi %s", path); return NULL; }
    bs_restored r;
    if (bs_archive_decompress(blob.p, (int64_t)blob.n, password, BS_MAX_OUTPUT, &r, err)) { bs_buf_free(&blob); return NULL; }
    bs_buf file = {0}; char name[300];
    if (bs_restored_file(&r, &file, name, sizeof(name), err)) { bs_restored_free(&r); bs_buf_free(&blob); return NULL; }
    char safe[300]; bs_safe_name(name, safe, sizeof(safe));
    size_t L = strlen(safe);
    int folder = !strcmp(r.kind, "file") && L > 4 && !strcmp(safe + L - 4, ".tar") && is_folder_tar(file.p, file.n);
    bj *o = bj_obj();
    bj_set(o, "path", bj_s(path)); bj_set(o, "name", bj_s(bs_basename(path)));
    bj_set(o, "kind", bj_s(folder ? "folder" : "file"));
    bj_set(o, "archive_bytes", bj_i((int64_t)blob.n));
    bj_set(o, "algo", bj_s(bj_str(bj_get(bj_get(r.header, "algo"), "key")) ? bj_str(bj_get(bj_get(r.header, "algo"), "key")) : ""));
    bj_set(o, "protected", bj_bool(bj_get(r.header, "auth") != NULL));
    bj *arr = bj_set(o, "entries", bj_arr());
    int64_t total = 0;
    if (folder) {
        tar_list(file.p, file.n, arr);
        for (size_t i = 0; i < arr->n; i++) { int64_t v = 0; bj_int(bj_get(arr->items[i], "size"), &v); total += v; }
    } else {
        bj *e = bj_push(arr, bj_obj());
        bj_set(e, "path", bj_s(safe)); bj_set(e, "size", bj_i((int64_t)file.n)); bj_set(e, "dir", bj_bool(0)); bj_set(e, "mtime", bj_i(0));
        total = (int64_t)file.n;
    }
    bj_set(o, "total", bj_i(total));
    bs_restored_free(&r); bs_buf_free(&file); bs_buf_free(&blob);
    return o;
}
int bs_unpack(const char *path, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    char p[4096]; abs_path(path, p, sizeof(p));
    return restore_to(p, password, say, ctx, o, err, 1);
}
int bs_test(const char *path, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    char p[4096]; abs_path(path, p, sizeof(p));
    return restore_to(p, password, say, ctx, o, err, 0);
}
int bs_handle(const char *path, const char *objective, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err) {
    if (!bs_isdir(path) && bs_is_archive(path)) return bs_unpack(path, password, say, ctx, o, err);
    return bs_pack(path, objective, password, say, ctx, o, err);
}
