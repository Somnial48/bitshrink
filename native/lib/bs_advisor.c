/* Detectarea tipului real al unui fisier (dupa continut) si recomandarea MASURATA a metodei,
 * ca in bitshrink/detect.py si bitshrink/advisor.py. Versiunea C lucreaza pe octeti: fisierul restaurat
 * este identic octet cu octet (modul „pixeli” cere decodoare de imagine si video, deci ramane in Python). */
#include "bs_internal.h"
#include "bs_fs.h"
#include "bs_lib.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ------------------------------------------------------------ detectare */
typedef struct { const char *sig; int len; const char *label, *cat; int comp; } sigdef;
static const sigdef SIGS[] = {
    {"\x89PNG\r\n\x1a\n", 8, "Imagine PNG", "imagine", 1}, {"\xff\xd8\xff", 3, "Imagine JPEG", "imagine", 1},
    {"GIF87a", 6, "Imagine GIF", "imagine", 1}, {"GIF89a", 6, "Imagine GIF", "imagine", 1},
    {"BM", 2, "Imagine BMP", "imagine", 0}, {"II*\x00", 4, "Imagine TIFF", "imagine", 0}, {"MM\x00*", 4, "Imagine TIFF", "imagine", 0},
    {"P5\n", 3, "Imagine PGM", "imagine", 0}, {"P6\n", 3, "Imagine PPM", "imagine", 0},
    {"YUV4MPEG2", 9, "Video brut Y4M", "video", 0}, {"\x1a\x45\xdf\xa3", 4, "Video Matroska/WebM", "video", 1},
    {"OggS", 4, "Audio/video Ogg", "audio", 1}, {"ID3", 3, "Audio MP3", "audio", 1}, {"\xff\xfb", 2, "Audio MP3", "audio", 1},
    {"fLaC", 4, "Audio FLAC", "audio", 1}, {"%PDF-", 5, "Document PDF", "document", 1}, {"PK\x03\x04", 4, "Arhiva ZIP", "arhiva", 1},
    {"\x1f\x8b", 2, "Arhiva GZIP", "arhiva", 1}, {"BZh", 3, "Arhiva BZIP2", "arhiva", 1}, {"\xfd" "7zXZ\x00", 6, "Arhiva XZ", "arhiva", 1},
    {"7z\xbc\xaf\x27\x1c", 6, "Arhiva 7-Zip", "arhiva", 1}, {"Rar!\x1a\x07", 6, "Arhiva RAR", "arhiva", 1},
    {"\x28\xb5\x2f\xfd", 4, "Arhiva Zstandard", "arhiva", 1}, {"BSHK", 4, "Arhiva BitShrink", "arhiva", 1},
    {"SQLite format 3\x00", 16, "Baza de date SQLite", "baza de date", 0}, {"\x7f" "ELF", 4, "Executabil Linux (ELF)", "executabil", 0},
    {"MZ", 2, "Executabil Windows", "executabil", 0}, {"\xcf\xfa\xed\xfe", 4, "Executabil macOS", "executabil", 0},
    {"\xca\xfe\xba\xbe", 4, "Executabil macOS / Java", "executabil", 0}, {"wOF2", 4, "Font WOFF2", "font", 1}, {"wOFF", 4, "Font WOFF", "font", 1},
};
static const char *const ZIP_EXT[][2] = {{".docx", "Document Word"}, {".xlsx", "Foaie Excel"}, {".pptx", "Prezentare PowerPoint"},
    {".odt", "Document ODT"}, {".ods", "Foaie ODS"}, {".jar", "Arhiva Java"}, {".apk", "Aplicatie Android"}, {".epub", "Carte EPUB"}};
static const char *const TEXT_EXT[][2] = {{".py", "Cod Python"}, {".js", "Cod JavaScript"}, {".ts", "Cod TypeScript"}, {".c", "Cod C"},
    {".h", "Cod C"}, {".cpp", "Cod C++"}, {".java", "Cod Java"}, {".go", "Cod Go"}, {".rs", "Cod Rust"}, {".html", "Pagina HTML"},
    {".css", "Foaie CSS"}, {".md", "Text Markdown"}, {".log", "Jurnal (log)"}, {".sql", "Script SQL"}};

static double entropy(const u8 *b, size_t n) {
    if (!n) return 0;
    size_t f[256] = {0};
    for (size_t i = 0; i < n; i++) f[b[i]]++;
    double h = 0;
    for (int c = 0; c < 256; c++) if (f[c]) { double p = (double)f[c] / (double)n; h -= p * log2(p); }
    return round(h * 1000) / 1000 + 0.0;
}
static size_t utf8_valid_prefix(const u8 *s, size_t n) {       /* lungimea prefixului UTF-8 valid */
    size_t i = 0;
    while (i < n) {
        u8 c = s[i];
        size_t k = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 && c >= 0xC2 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 && c <= 0xF4 ? 4 : 0;
        if (!k || i + k > n) return i;
        for (size_t j = 1; j < k; j++) if ((s[i + j] & 0xC0) != 0x80) return i;
        if (k == 3 && ((c == 0xE0 && s[i + 1] < 0xA0) || (c == 0xED && s[i + 1] >= 0xA0))) return i;
        if (k == 4 && ((c == 0xF0 && s[i + 1] < 0x90) || (c == 0xF4 && s[i + 1] >= 0x90))) return i;
        i += k;
    }
    return n;
}
static int line_count(const char *s, size_t n, char sep, size_t *starts, size_t *ends, int maxl) {
    int L = 0; size_t st = 0;
    for (size_t i = 0; i <= n && L < maxl; i++) {
        if (i == n || s[i] == '\n' || s[i] == '\r') {
            if (i == n && st == n) break;
            starts[L] = st; ends[L] = i; L++;
            if (i < n && s[i] == '\r' && i + 1 < n && s[i + 1] == '\n') i++;
            st = i + 1;
        }
    }
    (void)sep;
    return L;
}
static const char *text_kind(const u8 *b, size_t n, const char *ext) {
    size_t lim = n < 8192 ? n : 8192;
    if (!n || memchr(b, 0, lim)) {
        if (n >= 2 && ((b[0] == 0xff && b[1] == 0xfe) || (b[0] == 0xfe && b[1] == 0xff))) return "Text UTF-16";
        return NULL;
    }
    size_t ok = utf8_valid_prefix(b, n);
    if (ok < n && ok + 4 < n) {                                   /* taiat la capat e normal */
        size_t ctrl = 0, high = 0;
        for (size_t i = 0; i < n; i++) { if (b[i] < 9 || (b[i] > 13 && b[i] < 32)) ctrl++; if (b[i] >= 128) high++; }
        return ctrl < n / 100.0 && high < n * 0.3 ? "Text (codare pe 8 biti)" : NULL;
    }
    n = ok;
    size_t ctrl = 0, chars = 0;
    for (size_t i = 0; i < n; i++) {
        if ((b[i] & 0xC0) != 0x80) chars++;
        if (b[i] < 32 && b[i] != '\n' && b[i] != '\r' && b[i] != '\t' && b[i] != '\f') ctrl++;
    }
    if (ctrl > chars / 100.0) return NULL;
    for (size_t k = 0; k < sizeof(TEXT_EXT) / sizeof(TEXT_EXT[0]); k++) if (!strcmp(ext, TEXT_EXT[k][0])) return TEXT_EXT[k][1];
    const char *s = (const char *)b;
    size_t i = 0;
    while (i < n && isspace((unsigned char)s[i])) i++;
    if (i < n && (s[i] == '{' || s[i] == '[') && strcmp(ext, ".txt")) return "Date JSON";
    if ((n - i >= 5 && !memcmp(s + i, "<?xml", 5)) || (n - i >= 4 && !memcmp(s + i, "<svg", 4))) return "Document XML";
    if (n - i >= 14) {
        char low[16]; for (int k = 0; k < 14; k++) low[k] = (char)tolower((unsigned char)s[i + k]); low[14] = 0;
        if (!memcmp(low, "<!doctype html", 14) || !memcmp(low, "<html>", 6)) return "Pagina HTML";
    }
    size_t st[41], en[41];
    int L = line_count(s, n, 0, st, en, 40);
    if (L >= 3) {
        const char seps[3] = {',', ';', '\t'};
        for (int k = 0; k < 3; k++) {
            int c0 = 0;
            for (size_t j = st[0]; j < en[0]; j++) c0 += s[j] == seps[k];
            if (!c0) continue;
            int all = 1;
            for (int l = 1; l < L - 1 && all; l++) { int c = 0; for (size_t j = st[l]; j < en[l]; j++) c += s[j] == seps[k]; all = c == c0; }
            if (all) return "Tabel CSV/TSV";
        }
    }
    return "Text";
}
static uint32_t rd16le(const u8 *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static int32_t rd32le(const u8 *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static int64_t structural(const u8 *b, size_t n, const char *label, char *why, size_t wcap) {
    if (!strcmp(label, "Imagine BMP") && n >= 30) {
        int64_t w = rd32le(b + 18); uint32_t bpp = rd16le(b + 28);
        snprintf(why, wcap, "antet BMP (rand)");
        return ((llabs(w) * bpp + 31) / 32) * 4;
    }
    if (!strcmp(label, "Imagine PGM") || !strcmp(label, "Imagine PPM")) {
        size_t k = n < 64 ? n : 64, i = 0;               /* cuvintele antetului: P6 latime inaltime ... */
        char tok[3][24]; int nt = 0;
        while (nt < 3 && i < k) {
            while (i < k && isspace(b[i])) i++;
            size_t s = i;
            while (i < k && !isspace(b[i])) i++;
            if (i > s && i - s < 24) { memcpy(tok[nt], b + s, i - s); tok[nt][i - s] = 0; nt++; }
            else if (i > s) break;
        }
        if (nt >= 3) {
            char *e; long w = strtol(tok[1], &e, 10);
            if (*e == 0 && w > 0) { snprintf(why, wcap, "antet PNM (rand)"); return (int64_t)w * (strcmp(label, "Imagine PPM") ? 1 : 3); }
        }
    }
    if (!strcmp(label, "Audio WAV")) {
        for (size_t i = 0; i + 22 <= n; i++) if (!memcmp(b + i, "fmt ", 4)) { snprintf(why, wcap, "antet WAV (cadru audio)"); return rd16le(b + i + 20); }
    }
    if (!strcmp(label, "Video brut Y4M")) {
        for (size_t i = 0; i < n && i < 128 && b[i] != '\n'; i++)
            if (b[i] == 'W' && (i == 0 || b[i - 1] == ' ')) { long w = strtol((const char *)b + i + 1, NULL, 10); if (w > 0) { snprintf(why, wcap, "antet Y4M (rand luma)"); return w; } }
    }
    if (!strcmp(label, "Baza de date SQLite") && n >= 18) {
        uint32_t ps = (uint32_t)b[16] << 8 | b[17];
        snprintf(why, wcap, "antet SQLite (pagina)");
        return ps == 1 ? 65536 : ps;
    }
    return 0;
}
static int64_t periodicity(const u8 *b, size_t n) {
    if (n < 4096) return 0;
    size_t m = n < (1 << 17) ? n : (1 << 17);
    size_t eq = 0;
    for (size_t i = 1; i < m; i++) eq += b[i] == b[i - 1];
    double base = (double)eq / (double)(m - 1), best = 0;
    int bs = 0;
    for (int s = 2; s <= 2048 && (size_t)s < m; s++) {
        size_t c = 0;
        for (size_t i = (size_t)s; i < m; i++) c += b[i] == b[i - s];
        double r = (double)c / (double)(m - s);
        if (r > best + 1e-9) { best = r; bs = s; }
    }
    return best > 0.35 && best > 1.5 * (base > 0.02 ? base : 0.02) ? bs : 0;
}
static void ext_of(const char *name, char *ext, size_t cap) {
    const char *b = bs_basename(name), *d = strrchr(b, '.');
    snprintf(ext, cap, "%s", d && d != b ? d : "");
    for (char *p = ext; *p; p++) *p = (char)tolower((unsigned char)*p);
}
void bs_inspect_bytes(const u8 *head, size_t hn, const u8 *sample, size_t sn, const char *name, int64_t size, bs_profile *p) {
    memset(p, 0, sizeof(*p));
    char ext[32]; ext_of(name, ext, sizeof(ext));
    snprintf(p->name, sizeof(p->name), "%s", bs_basename(name));
    p->size = size;
    const char *label = NULL, *cat = "binar"; int comp = 0;
    for (size_t k = 0; k < sizeof(SIGS) / sizeof(SIGS[0]); k++)
        if (hn >= (size_t)SIGS[k].len && !memcmp(head, SIGS[k].sig, (size_t)SIGS[k].len)) { label = SIGS[k].label; cat = SIGS[k].cat; comp = SIGS[k].comp; break; }
    if (hn >= 12 && !memcmp(head, "RIFF", 4)) {
        if (!memcmp(head + 8, "WAVE", 4)) { label = "Audio WAV"; cat = "audio"; comp = 0; }
        else if (!memcmp(head + 8, "AVI ", 4)) { label = "Video AVI"; cat = "video"; comp = 1; }
        else if (!memcmp(head + 8, "WEBP", 4)) { label = "Imagine WebP"; cat = "imagine"; comp = 1; }
    }
    if (hn >= 12 && !memcmp(head + 4, "ftyp", 4)) {
        const u8 *br = head + 8;
        if (!memcmp(br, "heic", 4) || !memcmp(br, "heix", 4) || !memcmp(br, "mif1", 4) || !memcmp(br, "msf1", 4)) { label = "Imagine HEIC"; cat = "imagine"; }
        else if (!memcmp(br, "avif", 4) || !memcmp(br, "avis", 4)) { label = "Imagine AVIF"; cat = "imagine"; }
        else if (!memcmp(br, "M4A", 3)) { label = "Audio M4A"; cat = "audio"; }
        else { label = "Video MP4/MOV"; cat = "video"; }
        comp = 1;
    }
    if (label && !strcmp(label, "Arhiva ZIP"))
        for (size_t k = 0; k < sizeof(ZIP_EXT) / sizeof(ZIP_EXT[0]); k++) if (!strcmp(ext, ZIP_EXT[k][0])) { label = ZIP_EXT[k][1]; cat = "document"; }
    if (!label) {
        const char *t = text_kind(head, hn, ext);
        if (t) { label = t; cat = "text"; } else label = "Date binare";
    }
    p->entropy = entropy(sample, sn);
    if (!strcmp(label, "Date binare") && p->entropy > 7.9) { comp = 1; label = "Date binare de entropie mare (criptate sau comprimate)"; }
    snprintf(p->label, sizeof(p->label), "%s", label);
    snprintf(p->category, sizeof(p->category), "%s", cat);
    p->compressed = comp;
    p->stride = structural(head, hn, label, p->stride_source, sizeof(p->stride_source));
    if (!p->stride && !comp && strcmp(cat, "text")) {
        p->stride = periodicity(sample, sn);
        snprintf(p->stride_source, sizeof(p->stride_source), "%s", p->stride ? "autocorelatie" : "");
    }
    if (p->stride > (1 << 24) || p->stride < 0) { p->stride = 0; p->stride_source[0] = 0; }
    p->media_kind[0] = 0;                  /* aplicatia C restaureaza octetii exacti; fara mod „pixeli” */
}
int bs_inspect_file(const char *path, const char *name, bs_profile *p) {
    int64_t size = bs_filesize(path);
    if (size < 0) return -1;
    bs_buf head = {0}, sample = {0};
    if (bs_read_at(path, 0, 1 << 16, &head)) { bs_buf_free(&head); return -1; }
    bs_buf_put(&sample, head.p, head.n);
    if (size > 3 << 16) bs_read_at(path, size / 2, 1 << 16, &sample);
    bs_inspect_bytes(head.p ? head.p : (const u8 *)"", head.n, sample.p ? sample.p : (const u8 *)"", sample.n, name ? name : path, size, p);
    bs_buf_free(&head); bs_buf_free(&sample);
    return 0;
}
bj *bs_profile_json(const bs_profile *p) {
    bj *o = bj_obj();
    bj_set(o, "name", bj_s(p->name)); bj_set(o, "size", bj_i(p->size)); bj_set(o, "label", bj_s(p->label));
    bj_set(o, "category", bj_s(p->category)); bj_set(o, "compressed", bj_bool(p->compressed)); bj_set(o, "entropy", bj_d(p->entropy));
    bj_set(o, "stride", bj_i(p->stride)); bj_set(o, "stride_source", bj_s(p->stride_source)); bj_set(o, "media_kind", bj_s(p->media_kind));
    return o;
}

/* ------------------------------------------------------------ asistentul („mini AI”), ca bitshrink/asistent.py
 * k vecini cei mai apropiati intr-un set de fisiere deja masurate (bs_asistent_date.h, GENERAT de
 * scripts/antreneaza_asistent.py): spune ce metode merita masurate si cand stocarea e suficienta.
 * Numai aritmetica pe intregi: aceleasi decizii ca in Python. */
#include "bs_asistent_date.h"
#define AS_PROBA (32 * 1024)
#define AS_MIC (256 * 1024)                                /* sub atat se masoara tot: e ieftin si exact */
#define AS_K 7
static int bitlen64(int64_t v) { int b = 0; while (v > 0) { b++; v >>= 1; } return b; }
void bs_asistent_trasaturi(const u8 *d, size_t n, int64_t size, int64_t stride, int *t) {
    t[7] = stride > 1 ? 1000 : 0; t[8] = bitlen64(size) * 100;
    if (!n) { for (int i = 0; i < 7; i++) t[i] = 0; return; }
    size_t f[256] = {0};
    for (size_t i = 0; i < n; i++) f[d[i]]++;
    int distinct = 0; size_t text = f[9] + f[10] + f[13], top[256];
    for (int c = 0; c < 256; c++) { distinct += f[c] != 0; if (c >= 32 && c < 127) text += f[c]; top[c] = f[c]; }
    size_t top16 = 0;                                     /* cele mai mari 16 frecvente */
    for (int k = 0; k < 16; k++) { int m = 0; for (int c = 1; c < 256; c++) if (top[c] > top[m]) m = c; top16 += top[m]; top[m] = 0; }
    u8 *seen = calloc(1 << 17, 1);                        /* 2^20 biti: putine coliziuni pe 64 KiB */
    int pred[256]; for (int c = 0; c < 256; c++) pred[c] = -1;
    size_t smooth = 0, rep = 0, hit = 0; uint32_t h = 0; int prev = 0;
    for (size_t i = 0; i < n; i++) {
        int b = d[i];
        if (i) { if (abs(b - prev) < 8) smooth++; if (pred[prev] == b) hit++; pred[prev] = b; }
        h = (h << 8) | (uint32_t)b;
        if (i >= 3 && seen) {
            uint32_t k = (h * 2654435761u) >> 12;
            if (seen[k >> 3] >> (k & 7) & 1) rep++;
            seen[k >> 3] |= (u8)(1u << (k & 7));
        }
        prev = b;
    }
    free(seen);
#define Q(v) (int)((int64_t)(v) * 1000 / (int64_t)n)
    t[0] = distinct; t[1] = Q(top16); t[2] = Q(f[0]); t[3] = Q(text); t[4] = Q(smooth); t[5] = Q(rep); t[6] = Q(hit);
#undef Q
}
int bs_asistent_proba(const char *path, int64_t size, bs_buf *out) {   /* inceputul + mijlocul, cate 32 KiB */
    if (size <= 2 * AS_PROBA) return bs_read_file(path, out, -1);
    bs_buf a = {0}, b = {0};
    int r = bs_read_at(path, 0, AS_PROBA, &a) || bs_read_at(path, size / 2, AS_PROBA, &b) ||
            bs_buf_put(out, a.p, a.n) || bs_buf_put(out, b.p, b.n);
    bs_buf_free(&a); bs_buf_free(&b);
    return r;
}
/* clasamentul candidatilor (indici in AS_CANDIDATI), dupa suma costurilor relative la cei k vecini */
static int as_clasament(const int *t, int *ord, int64_t *sc) {   /* sc: AS_NC locuri (scorurile) */
    if (AS_NR == 0) return 0;
    int64_t bd[AS_K]; int bi[AS_K], nb = 0;
    for (int r = 0; r < AS_NR; r++) {
        int64_t dist = 0;
        for (int i = 0; i < AS_NF; i++) dist += (int64_t)AS_PONDERI[i] * llabs((int64_t)t[i] - AS_DATE[r][i]);
        int pos = nb;                                         /* insertie stabila: la egalitate, indicele mai mic */
        while (pos > 0 && bd[pos - 1] > dist) pos--;
        if (pos >= AS_K) continue;
        if (nb < AS_K) nb++;
        for (int j = nb - 1; j > pos; j--) { bd[j] = bd[j - 1]; bi[j] = bi[j - 1]; }
        bd[pos] = dist; bi[pos] = r;
    }
    for (int c = 0; c < AS_NC; c++) { sc[c] = 0; for (int j = 0; j < nb; j++) sc[c] += AS_DATE[bi[j]][AS_NF + c]; ord[c] = c; }
    for (int a = 1; a < AS_NC; a++) {                         /* sortare dupa (scor, indice) */
        int x = ord[a], b = a;
        while (b > 0 && (sc[ord[b - 1]] > sc[x] || (sc[ord[b - 1]] == sc[x] && ord[b - 1] > x))) { ord[b] = ord[b - 1]; b--; }
        ord[b] = x;
    }
    return AS_NC;
}
int bs_asistent_stocheaza(const int *t) {                    /* stocarea la cel mult 0,5% de cea mai buna metoda */
    int ord[AS_NC > 0 ? AS_NC : 1]; int64_t sc[AS_NC > 0 ? AS_NC : 1];
    if (!as_clasament(t, ord, sc)) return 0;
    for (int c = 0; c < AS_NC; c++) if (!strcmp(AS_CANDIDATI[c], "store")) return sc[c] * 1000 <= sc[ord[0]] * 1005;
    return 0;
}
int bs_asistent_n(void) { return AS_NR; }
/* cheia de candidat a unei configuratii, ca in asistent: „bwt-mtf-arith” sau numele algoritmului */
static const char *as_cheie(const bs_config *c) {
    return c->nchain == 2 && !strcmp(c->chain[0].key, "bwt") && !strcmp(c->chain[1].key, "mtf") ? "bwt-mtf-arith" : c->algo;
}

/* ------------------------------------------------------------ recomandare */
#define WHOLE_LIMIT (2 << 20)
#define CHUNK (512 << 10)
#define HEADER_EST 320
static double tolerance(const char *obj) { return !strcmp(obj, "maxim") ? 1.002 : !strcmp(obj, "rapid") ? 1.30 : 1.05; }
int bs_objective_ok(const char *o) { return o && (!strcmp(o, "maxim") || !strcmp(o, "echilibrat") || !strcmp(o, "rapid")); }

static void cfg_add(bs_config *list, int *n, const char *algo, const char *pk, int64_t pv, const char *t1, const char *tpk, int64_t tpv, const char *t2) {
    bs_config *c = &list[(*n)++];
    bs_config_simple(c, algo);
    if (pk) { c->params = bj_obj(); bj_set(c->params, pk, bj_i(pv)); }
    if (t1) { snprintf(c->chain[0].key, sizeof(c->chain[0].key), "%s", t1); if (tpk) { c->chain[0].params = bj_obj(); bj_set(c->chain[0].params, tpk, bj_i(tpv)); } c->nchain = 1; }
    if (t2) { snprintf(c->chain[1].key, sizeof(c->chain[1].key), "%s", t2); c->nchain = 2; }
}
#define COMPRESSED_NOTE "Conținut deja comprimat: am măsurat doar stocarea și metodele care pot găsi repetări " \
                        "(LZ-aritmetic, SCA); celelalte doar ar fi mărit fișierul, mai încet."
int bs_byte_candidates(const bs_profile *p, bs_config *out) {
    int n = 0;
    size_t nl = strlen(p->name);
    int tar = nl > 4 && !strcmp(p->name + nl - 4, ".tar");
    if (p->compressed) {                                    /* JPEG, MP4, ZIP...: ca advisor.byte_candidates */
        cfg_add(out, &n, "store", NULL, 0, NULL, NULL, 0, NULL);
        cfg_add(out, &n, "lz-arith", NULL, 0, NULL, NULL, 0, NULL);
        cfg_add(out, &n, "sca", NULL, 0, NULL, NULL, 0, NULL);
        if (tar) cfg_add(out, &n, "sca", NULL, 0, "tar-split", NULL, 0, NULL);
        return n;
    }
    cfg_add(out, &n, "store", NULL, 0, NULL, NULL, 0, NULL);
    cfg_add(out, &n, "rle-opt", NULL, 0, NULL, NULL, 0, NULL);
    cfg_add(out, &n, "arith", NULL, 0, NULL, NULL, 0, NULL);
    cfg_add(out, &n, "lzw-fp", NULL, 0, NULL, NULL, 0, NULL);
    cfg_add(out, &n, "lz77-opt", NULL, 0, NULL, NULL, 0, NULL);
    cfg_add(out, &n, "arith", NULL, 0, "bwt", NULL, 0, "mtf");
    cfg_add(out, &n, "lz-arith", NULL, 0, NULL, NULL, 0, NULL);
    cfg_add(out, &n, "cm-mix", NULL, 0, NULL, NULL, 0, NULL);
    cfg_add(out, &n, "sca", NULL, 0, NULL, NULL, 0, NULL);
    if (tar) cfg_add(out, &n, "sca", NULL, 0, "tar-split", NULL, 0, NULL);
    if (p->stride > 1) {
        cfg_add(out, &n, "arith", NULL, 0, "delta-stride", "stride", p->stride, NULL);
        cfg_add(out, &n, "lz-arith", NULL, 0, "delta-stride", "stride", p->stride, NULL);
        cfg_add(out, &n, "cm-mix", "stride", p->stride, NULL, NULL, 0, NULL);
        cfg_add(out, &n, "sca", "stride", p->stride, NULL, NULL, 0, NULL);
        if (p->stride <= 16) cfg_add(out, &n, "cm-mix", NULL, 0, "delta-stride", "stride", p->stride, NULL);
    }
    return n;
}
static const char *key_of(const bj *row) { return bj_str(bj_get(bj_get(row, "config"), "algo")); }
static int64_t est_of(const bj *row) { int64_t v = INT64_MAX; bj_int(bj_get(row, "est_bytes"), &v); return v; }
static double num_of(const bj *row, const char *k) { const bj *v = bj_get(row, k); return v && v->t == BJ_NUM ? v->num : 1e300; }
const bj *bs_choose(const bj *rows, int64_t size, const char *objective) {
    const bj *best = NULL;
    for (size_t i = 0; i < rows->n; i++) {
        const bj *r = rows->items[i];
        if (bj_get(r, "error")) continue;
        if (!best || est_of(r) < est_of(best)) best = r;
    }
    if (!best) return NULL;
    int64_t b = est_of(best);
    if (size > 0 && b >= size * 0.99) {
        for (size_t i = 0; i < rows->n; i++) if (!bj_get(rows->items[i], "error") && !strcmp(key_of(rows->items[i]), "store")) return rows->items[i];
        return best;
    }
    const bj *pick = NULL;
    double tol = tolerance(objective);
    for (size_t i = 0; i < rows->n; i++) {
        const bj *r = rows->items[i];
        if (bj_get(r, "error") || !strcmp(key_of(r), "store") || (double)est_of(r) > b * tol) continue;
        if (!pick || num_of(r, "est_comp_s") < num_of(pick, "est_comp_s") ||
            (num_of(r, "est_comp_s") == num_of(pick, "est_comp_s") && est_of(r) < est_of(pick))) pick = r;
    }
    return pick ? pick : best;
}
static double r2(double v) { return round(v * 100) / 100; }
static bj *measure(bs_config *cfgs, int ncfg, bs_buf *chunks, int nch, int64_t total, double budget, bj *skipped, bs_progress_cb say, void *ctx) {
    double t0 = bs_now();
    bj *rows = bj_arr();
    int64_t sample = 0;
    for (int k = 0; k < nch; k++) sample += (int64_t)chunks[k].n;
    if (!sample) sample = 1;
    for (int c = 0; c < ncfg; c++) {
        char *label = bs_config_label(&cfgs[c]);
        if (bs_now() - t0 > budget && strcmp(cfgs[c].algo, "store")) { bj_push(skipped, bj_s(label)); free(label); continue; }
        if (say) { char msg[300]; snprintf(msg, sizeof(msg), "Măsor %s…", label); say(ctx, msg); }
        int64_t pay = 0; double tc = 0, td = 0; char err[300] = "";
        for (int k = 0; k < nch && !err[0]; k++) {
            bs_run_result r;
            bs_run(chunks[k].p ? chunks[k].p : (const u8 *)"", (int64_t)chunks[k].n, "esantion", &cfgs[c], NULL, 0, &r);
            if (r.err[0] || !r.verified) snprintf(err, sizeof(err), "%s", r.err[0] ? r.err : "verificare esuata");
            pay += r.payload_len; tc += r.t_compress + r.t_transform; td += r.t_decompress;
            bs_run_free(&r);
        }
        bj *row = bj_push(rows, bj_obj());
        bj_set(row, "label", bj_s(label));
        bj_set(row, "config", bs_config_json(&cfgs[c]));
        free(label);
        if (err[0]) { bj_set(row, "error", bj_s(err)); continue; }
        bj_set(row, "est_bytes", bj_i((int64_t)((double)pay / (double)sample * (double)total) + HEADER_EST));
        bj_set(row, "comp_mbs", bj_d(r2((double)sample / (tc > 1e-6 ? tc : 1e-6) / 1e6)));
        bj_set(row, "dec_mbs", bj_d(r2((double)sample / (td > 1e-6 ? td : 1e-6) / 1e6)));
        bj_set(row, "est_comp_s", bj_d(r2(tc / (double)sample * (double)total)));
        bj_set(row, "est_dec_s", bj_d(r2(td / (double)sample * (double)total)));
        bj_set(row, "verified", bj_bool(1));
    }
    return rows;
}
static int cmp_rows(const void *a, const void *b) {
    int64_t x = est_of(*(const bj *const *)a), y = est_of(*(const bj *const *)b);
    return x < y ? -1 : x > y;
}
bj *bs_analyze(const char *path, const char *name, const char *objective, double budget, bs_progress_cb say, void *ctx, char *err) {
    if (!bs_objective_ok(objective)) { snprintf(err, BS_ERRLEN, "Obiectiv necunoscut: %s", objective ? objective : ""); return NULL; }
    char safe[256]; bs_safe_name(name ? name : bs_basename(path), safe, sizeof(safe));
    bs_profile p;
    if (bs_inspect_file(path, safe, &p)) { snprintf(err, BS_ERRLEN, "Nu pot citi fisierul"); return NULL; }
    int64_t size = p.size;
    bs_config cfgs[16];
    int ncfg = bs_byte_candidates(&p, cfgs);
    /* „Arhivă cât mai mică”: si SCA 4 (cu reteaua neuronala), mai lent dar putin mai mic */
    if (!strcmp(objective, "maxim") && !p.compressed && ncfg < 16) cfg_add(cfgs, &ncfg, "sca", "versiune", 4, NULL, NULL, 0, NULL);
    /* asistentul: la fisierele mari se masoara doar metodele care castiga pe fisiere asemanatoare */
    bs_buf as_note = {0};
    if (!p.compressed && size > AS_MIC && AS_NR > 0) {
        bs_buf pr = {0}; int t[AS_NF > 0 ? AS_NF : 1], ord[AS_NC > 0 ? AS_NC : 1]; int64_t as_sc[AS_NC > 0 ? AS_NC : 1];
        if (!bs_asistent_proba(path, size, &pr) && as_clasament((bs_asistent_trasaturi(pr.p, pr.n, size, p.stride, t), t), ord, as_sc)) {
            int keepn = !strcmp(objective, "maxim") ? 3 : 2, m = 0;
            bs_buf_printf(&as_note, "Asistentul (învățat din %d fișiere măsurate) a ales să măsoare doar: ", AS_NR);
            for (int c = 0; c < ncfg; c++) {
                const char *k = as_cheie(&cfgs[c]); int keep = !strcmp(k, "store");
                for (int j = 0; j < keepn && !keep; j++) keep = !strcmp(k, AS_CANDIDATI[ord[j]]);
                if (!keep) { bs_config_free(&cfgs[c]); continue; }
                if (strcmp(k, "store")) { char *l = bs_config_label(&cfgs[c]); bs_buf_printf(&as_note, "%s%s", m > 1 ? ", " : "", l ? l : k); free(l); }
                cfgs[m++] = cfgs[c];
            }
            ncfg = m;
            bs_buf_printf(&as_note, "; celelalte metode nu câștigă pe fișiere asemănătoare.");
        }
        bs_buf_free(&pr);
    }
    /* esantionul masurat: tot fisierul pana la 2 MiB (estimari exacte), altfel 3 bucati de 512 KiB.
     * (Bucati mai mici ar grabi analiza, dar SCA si context mixing ar fi subestimate: am masurat.) */
    bs_buf chunks[3]; int nch;
    int64_t chunk = CHUNK;
    memset(chunks, 0, sizeof(chunks));
    if (size <= WHOLE_LIMIT) {
        nch = 1;
        if (bs_read_file(path, &chunks[0], -1)) { for (int c = 0; c < ncfg; c++) bs_config_free(&cfgs[c]); bs_buf_free(&as_note); snprintf(err, BS_ERRLEN, "Nu pot citi fisierul"); return NULL; }
    } else {
        nch = 3;
        int64_t offs[3] = {0, size / 2 - chunk / 2, size - chunk};
        for (int k = 0; k < 3; k++) bs_read_at(path, offs[k], (size_t)chunk, &chunks[k]);
    }
    bj *skipped = bj_arr();
    bj *rows = measure(cfgs, ncfg, chunks, nch, size, budget, skipped, say, ctx);
    int64_t sampled = 0;
    for (int k = 0; k < nch; k++) { sampled += (int64_t)chunks[k].n; bs_buf_free(&chunks[k]); }
    for (int c = 0; c < ncfg; c++) bs_config_free(&cfgs[c]);
    qsort(rows->items, rows->n, sizeof(bj *), cmp_rows);
    for (size_t i = 0; i < rows->n; i++) {
        bj *r = rows->items[i];
        if (!bj_get(r, "error")) bj_set(r, "percent", bj_d(r2(100.0 * (double)est_of(r) / (double)(size > 0 ? size : 1))));
    }
    const bj *pick = bs_choose(rows, size, objective);
    bj *out = bj_obj();
    bj_set(out, "profile", bs_profile_json(&p));
    bj_set(out, "objective", bj_s(objective));
    bj_set(out, "fidelity", bj_s("octeti"));
    bj_set(out, "exact", bj_bool(sampled >= size));
    bj_set(out, "raw_bytes", bj_i(size));
    bj *notes = bj_arr();
    if (p.compressed) bj_push(notes, bj_s(COMPRESSED_NOTE));
    if (as_note.n) bj_push(notes, bj_s((char *)as_note.p));
    bs_buf_free(&as_note);
    if (skipped->n) {
        bs_buf b = {0};
        bs_buf_printf(&b, "Nu au mai încăput în bugetul de analiză: ");
        for (size_t i = 0; i < skipped->n; i++) bs_buf_printf(&b, "%s%s", i ? ", " : "", skipped->items[i]->s);
        bs_buf_putc(&b, '.');
        bj_push(notes, bj_s((char *)b.p));
        bs_buf_free(&b);
    }
    bj_free(skipped);
    bs_buf reason = {0};
    if (!pick) bs_buf_printf(&reason, "Niciun algoritm nu a reușit.");
    else if (!strcmp(key_of(pick), "store"))
        bs_buf_printf(&reason, "%s: %s, iar niciun algoritm nu câștigă peste 1%%. Recomand stocarea cu verificare de integritate; o compresie suplimentară ar costa timp pe degeaba.",
                      p.label, p.compressed ? "formatul este deja comprimat" : "datele au entropie mare");
    else {
        double pct = 100.0 * (double)est_of(pick) / (double)(size > 0 ? size : 1);
        bs_buf_printf(&reason, "%s: %s a ieșit la ~%.1f%% din original, pentru obiectivul „%s”; se restaurează fișierul identic octet cu octet.",
                      p.label, bj_str(bj_get(pick, "label")), pct, objective);
        for (size_t i = 0; i < rows->n; i++) {
            const bj *r = rows->items[i];
            if (r == pick || bj_get(r, "error")) continue;
            bs_buf_printf(&reason, " Următorul candidat: %s (%.1f%%).", bj_str(bj_get(r, "label")), 100.0 * (double)est_of(r) / (double)(size > 0 ? size : 1));
            break;
        }
    }
    bj_set(out, "ranking", rows);
    bj_set(out, "recommended", pick ? bj_clone(pick) : bj_null());
    bj_set(out, "notes", notes);
    bj_set(out, "reason", bj_s((char *)reason.p));
    bj_set(out, "pixel_hint", bj_null());
    bs_buf_free(&reason);
    return out;
}
