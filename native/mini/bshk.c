/* bshk: programul BitShrink cel mai mic. Doar comprimare si decomprimare, din linia de comanda (sau prin
 * tragerea fisierelor peste executabil), fara fereastra, fara server, fara interfata incorporata.
 * Foloseste aceeasi biblioteca (native/lib) ca aplicatia: arhivele .bshk sunt identice ca format.
 *
 *   bshk c [-1|-9] [-p PAROLA] fisier|folder ...   comprima langa original (implicit SCA 3, fara masuratori)
 *   bshk x [-p PAROLA] arhiva.bshk ...              dezarhiveaza langa arhiva (fisierul sau folderul)
 *   bshk t [-p PAROLA] arhiva.bshk ...              verifica arhiva (SHA-256), fara sa scrie nimic
 *   bshk l arhiva.bshk ...                          arata ce contine arhiva
 *   bshk cale ...                                   automat: arhivele se dezarhiveaza, restul se comprima
 *   bshk c - < date > date.bshk                     din stdin in stdout (si: bshk x - < date.bshk > date)
 *
 * Nimic nu este suprascris: rezultatul primeste „ (2)”, „ (3)”... Fara greedy si fara Huffman, ca in aplicatie.
 * Nicio arhiva nu iese mai mare decat originalul decat cu antetul (~200 de octeti). */
#include "bitshrink.h"
#include "bs_fs.h"
#include "bs_lib.h"

#ifndef BS_ERRLEN
#define BS_ERRLEN 300                                     /* ca in bs_internal.h: marimea mesajelor de eroare */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#include <fcntl.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

static const char *USAGE =
    "bshk " BS_VERSION " - comprimare fara pierderi BitShrink (fara greedy, fara Huffman)\n\n"
    "  bshk c [-1|-9] [-p PAROLA] fisier|folder ...   comprima langa original (fiecare separat)\n"
    "  bshk c -j fisier fisier folder ...             toate intr-o singura arhiva, Arhivă.tar.bshk (ca .zip)\n"
    "  bshk x [-p PAROLA] arhiva.bshk ...              dezarhiveaza langa arhiva\n"
    "  bshk t [-p PAROLA] arhiva.bshk ...              verifica arhiva, fara sa scrie nimic\n"
    "  bshk l arhiva.bshk ...                          ce contine arhiva\n"
    "  bshk cale ...                                   automat: arhivele se dezarhiveaza, restul se comprima\n"
    "  bshk c - < date > date.bshk   |   bshk x - < date.bshk > date\n\n"
    "  -1   rapid (SCA, mod rapid)\n"
    "       implicit: SCA 3, mod maxim, fara masurarea celorlalti algoritmi\n"
    "  -9   masoara toti algoritmii si pastreaza arhiva cea mai mica (mai lent)\n"
    "  -j   impreuna: o singura arhiva pentru toate fisierele si folderele date\n"
    "  -p   parola (arhiva protejata cu scrypt + HMAC)\n"
    "  -q   fara mesaje de progres\n";

static int g_quiet = 0;
static void say(void *ctx, const char *t) { (void)ctx; if (!g_quiet) { fprintf(stderr, "  %s\n", t); fflush(stderr); } }

static const char *method_json_folder(int level) {     /* -1 pe foldere: SCA rapid + antete tar separate */
    (void)level;
    return "{\"algo\":\"sca\",\"params\":{\"mod\":\"rapid\"},\"chain\":[[\"tar-split\",{}]]}";
}
static const char *method_json(int level) {
    return level == 1 ? "{\"algo\":\"sca\",\"params\":{\"mod\":\"rapid\"},\"chain\":[]}"
                      : "{\"algo\":\"sca\",\"params\":{\"mod\":\"maxim\"},\"chain\":[]}";
}

/* ------------------------------------------------------------ stdin / stdout */
static int read_all(FILE *f, bs_buf *b) {
    static uint8_t tmp[1 << 16]; size_t k;
    while ((k = fread(tmp, 1, sizeof(tmp), f)) > 0) {
        if ((int64_t)(b->n + k) > BS_MAX_OUTPUT || bs_buf_put(b, tmp, k)) return -1;
    }
    return ferror(f) ? -1 : 0;
}
static int stream_pack(int level, const char *password) {
    bs_buf in = {0};
    if (read_all(stdin, &in)) { fprintf(stderr, "bshk: nu pot citi intrarea\n"); bs_buf_free(&in); return 1; }
    bs_config cfg; char err[BS_ERRLEN] = "";
    bj *j = bj_parse(method_json(level), strlen(method_json(level)));
    if (!j || bs_config_from_json(j, &cfg, err)) { bj_free(j); bs_buf_free(&in); fprintf(stderr, "bshk: %s\n", err); return 1; }
    bj_free(j);
    bs_run_result r; memset(&r, 0, sizeof(r));
    if (bs_archive_compress(in.p ? in.p : (const uint8_t *)"", (int64_t)in.n, "file", NULL, "stdin", &cfg, password, 0, &r)) {
        fprintf(stderr, "bshk: %s\n", r.err); bs_run_free(&r); bs_config_free(&cfg); bs_buf_free(&in); return 1;
    }
    char *label = bs_config_label(&cfg);
    bs_keep_original_size(&in, "stdin", 0, (int64_t)in.n, password, &cfg, &label, &r, say, NULL);
    bs_restored back; memset(&back, 0, sizeof(back));                  /* verificare inainte de a scrie */
    int bad = bs_archive_decompress(r.archive.p, (int64_t)r.archive.n, password, BS_MAX_OUTPUT, &back, err) ||
              back.n != (int64_t)in.n || (in.n && memcmp(back.data, in.p, in.n));
    if (back.data) bs_restored_free(&back);
    int rc = 0;
    if (bad) { fprintf(stderr, "bshk: verificarea dupa comprimare a esuat\n"); rc = 1; }
    else if (fwrite(r.archive.p, 1, r.archive.n, stdout) != r.archive.n || fflush(stdout)) { fprintf(stderr, "bshk: nu pot scrie iesirea\n"); rc = 1; }
    else if (!g_quiet) fprintf(stderr, "bshk: %lld -> %lld octeti, %s, verificat\n", (long long)in.n, (long long)r.archive.n, label);
    free(label); bs_run_free(&r); bs_config_free(&cfg); bs_buf_free(&in);
    return rc;
}
static int stream_unpack(const char *password) {
    bs_buf in = {0};
    if (read_all(stdin, &in)) { fprintf(stderr, "bshk: nu pot citi intrarea\n"); bs_buf_free(&in); return 1; }
    bs_restored r; memset(&r, 0, sizeof(r)); char err[BS_ERRLEN] = "";
    int rc = 0;
    if (bs_archive_decompress(in.p ? in.p : (const uint8_t *)"", (int64_t)in.n, password, BS_MAX_OUTPUT, &r, err)) { fprintf(stderr, "bshk: %s\n", err); rc = 1; }
    else if (r.n && fwrite(r.data, 1, (size_t)r.n, stdout) != (size_t)r.n) { fprintf(stderr, "bshk: nu pot scrie iesirea\n"); rc = 1; }
    fflush(stdout);
    if (r.data) bs_restored_free(&r);
    bs_buf_free(&in);
    return rc;
}

/* ------------------------------------------------------------ informatii */
static int list_one(const char *path) {
    bs_buf pre = {0};
    if (bs_read_at(path, 0, 10, &pre) || pre.n < 10 || memcmp(pre.p, BS_MAGIC, 4)) { bs_buf_free(&pre); printf("%s: nu este o arhiva BitShrink\n", path); return 1; }
    int ver = pre.p[4];
    int64_t start = ver == 3 ? 10 : 9;
    int64_t hlen = ver == 3 ? ((int64_t)pre.p[6] << 24 | pre.p[7] << 16 | pre.p[8] << 8 | pre.p[9]) : ((int64_t)pre.p[5] << 24 | pre.p[6] << 16 | pre.p[7] << 8 | pre.p[8]);
    int keyed = ver == 3 && (pre.p[5] & 1);
    bs_buf_free(&pre);
    bs_buf hb = {0};
    bj *h = NULL;
    if (hlen > 0 && hlen < (1 << 20) && !bs_read_at(path, start, (size_t)hlen, &hb)) h = bj_parse((const char *)hb.p, hb.n);
    bs_buf_free(&hb);
    if (!h) { printf("%s: antet invalid\n", path); return 1; }
    bs_header_defaults(h);
    int64_t raw = 0; bj_int(bj_get(h, "raw_len"), &raw);
    const char *name = bj_str(bj_get(h, "name")), *algo = bj_str(bj_get(bj_get(h, "algo"), "key"));
    char a[32]; bs_human_size((double)raw, a, sizeof(a));
    printf("%s\n  continut: %s (%s)%s\n  metoda: %s", path, name ? name : "?", a,
           name && strlen(name) > 4 && !strcmp(name + strlen(name) - 4, ".tar") ? ", folder" : "", algo ? algo : "?");
    const bj *ch = bj_get(h, "chain");
    for (size_t i = 0; ch && i < ch->n; i++) printf(" <- %s", bj_str(bj_get(ch->items[i], "key")) ? bj_str(bj_get(ch->items[i], "key")) : "?");
    const bj *ver_p = bj_get(bj_get(bj_get(h, "algo"), "params"), "versiune");
    int64_t v = 0;
    if (ver_p && !bj_int(ver_p, &v)) printf(" (versiunea %lld)", (long long)v);
    printf("\n  protejata cu parola: %s\n  sha256: %s\n", keyed ? "da" : "nu", bj_str(bj_get(h, "sha256")) ? bj_str(bj_get(h, "sha256")) : "?");
    bj_free(h);
    return 0;
}

/* ------------------------------------------------------------ program */
static int run(int argc, char **argv) {
    char cmd = 0; int level = 0, i = 1, joined = 0;
    const char *password = NULL;
    const char *paths[1024]; int np = 0;
    for (; i < argc; i++) {
        const char *a = argv[i];
        /* comanda (c, x, t, l) e primul cuvant care nu e optiune, oriunde ar fi optiunile */
        if (!cmd && !np && strlen(a) == 1 && strchr("cxtl", a[0])) cmd = a[0];
        else if (!strcmp(a, "-1")) level = 1;
        else if (!strcmp(a, "-9")) level = 9;
        else if (!strcmp(a, "-q")) g_quiet = 1;
        else if (!strcmp(a, "-j")) joined = 1;
        else if (!strcmp(a, "-p")) { if (++i >= argc) { fprintf(stderr, "bshk: lipseste parola dupa -p\n"); return 2; } password = argv[i]; }
        else if (!strcmp(a, "-h") || !strcmp(a, "--help")) { printf("%s", USAGE); return 0; }
        else if (!strcmp(a, "-V") || !strcmp(a, "--version")) { printf("bshk %s\n", BS_VERSION); return 0; }
        else if (!strcmp(a, "--")) { for (i++; i < argc && np < 1024; i++) paths[np++] = argv[i]; }
        else if (a[0] == '-' && a[1]) { fprintf(stderr, "bshk: optiune necunoscuta %s\n\n%s", a, USAGE); return 2; }
        else if (np < 1024) paths[np++] = a;
    }
    if (!np) { printf("%s", USAGE); return 2; }
    if (np == 1 && !strcmp(paths[0], "-")) {
#if defined(_WIN32)
        _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);
#endif
        if (cmd == 'c') return stream_pack(level, password);
        if (cmd == 'x') return stream_unpack(password);
        fprintf(stderr, "bshk: „-” merge doar cu c sau x\n"); return 2;
    }
    int failed = 0;
    if (joined) {                                         /* -j: o singura arhiva pentru toate */
        if (cmd && cmd != 'c') { fprintf(stderr, "bshk: -j merge doar la comprimare (c)\n"); return 2; }
        if (!g_quiet) fprintf(stderr, "%d obiecte -> o singura arhiva\n", np);
        bs_outcome o; char err[BS_ERRLEN] = "";
        int rc = level == 9 ? bs_pack_many(paths, np, "maxim", NULL, password, say, NULL, &o, err)
               : level == 1 ? bs_pack_many(paths, np, NULL, np > 1 || bs_isdir(paths[0]) ? method_json_folder(1) : method_json(1), password, say, NULL, &o, err)
               : bs_pack_fast(paths, np, password, say, NULL, &o, err);
        if (rc == 0) printf("  -> %s\n", o.line); else printf("  EROARE: %s\n", err);
        return rc ? 1 : 0;
    }
    for (int k = 0; k < np; k++) {
        const char *p = paths[k];
        if (cmd == 'l') { failed += list_one(p); continue; }
        if (!g_quiet) fprintf(stderr, "%s\n", bs_basename(p));
        bs_outcome o; char err[BS_ERRLEN] = "";
        int rc;
        int archive = !bs_isdir(p) && bs_is_archive(p);
        if (cmd == 'x' || (!cmd && archive)) {
            if (!archive) { snprintf(err, sizeof(err), "nu este o arhiva BitShrink (.bshk)"); rc = -1; }
            else rc = bs_unpack(p, password, say, NULL, &o, err);
        } else if (cmd == 't') rc = bs_test(p, password, say, NULL, &o, err);
        else if (level == 9) rc = bs_pack(p, "maxim", password, say, NULL, &o, err);
        else if (level == 1) rc = bs_pack_with(p, bs_isdir(p) ? method_json_folder(1) : method_json(1), password, say, NULL, &o, err);
        else rc = bs_pack_fast(&p, 1, password, say, NULL, &o, err);     /* SCA 3 maxim; foldere: + antete tar separate */
        if (rc == 0) printf("  -> %s\n", o.line);
        else { failed++; printf("  EROARE %s: %s%s\n", bs_basename(p), err, (!password && strstr(err, "parol")) ? " (folositi -p PAROLA)" : ""); }
        fflush(stdout);
    }
    return failed ? 1 : 0;
}

#if defined(_WIN32)
int main(void) {
    SetConsoleOutputCP(CP_UTF8);
    int wargc; wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);      /* argumente UTF-8, cu diacritice */
    static char *uargv[1100];
    int argc = wargc < 1100 ? wargc : 1100;
    for (int i = 0; i < argc; i++) {
        int k = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        uargv[i] = malloc((size_t)k); WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, uargv[i], k, NULL, NULL);
    }
    int rc = run(argc, uargv);
    DWORD pl[2];                                         /* pornit cu dublu-clic sau prin tragere: fereastra nu dispare imediat */
    if (GetConsoleProcessList(pl, 2) == 1) { printf("\nApasati Enter pentru a inchide."); fflush(stdout); getchar(); }
    return rc;
}
#else
int main(int argc, char **argv) { return run(argc, argv); }
#endif
