/* BitShrink ca aplicatie de calculator, in C (ca desktop.py):
 *
 *     BitShrink                       deschide fereastra aplicatiei (ruleaza doar pe acest calculator)
 *     BitShrink fisier [folder ...]   comprima fiecare langa original, cu metoda recomandata
 *     BitShrink arhiva.bshk           restaureaza langa arhiva
 *     BitShrink --integreaza          adauga „Comprimă cu BitShrink” la clic dreapta si asociaza .bshk
 *     BitShrink --dezintegreaza       le scoate
 *     --maxim / --rapid               obiectivul actiunilor rapide (implicit: echilibrat)
 *     --parola X                      parola arhivelor
 *     --consola                       actiunile rapide in terminal, fara fereastra
 *     --browser                       interfata in browserul sistemului, fara fereastra proprie
 *
 * Nimic nu este suprascris. Totul ruleaza local: serverul asculta doar pe 127.0.0.1, cu un jeton aleator. */
#include "app.h"
#include "bs_fs.h"
#include "bs_lib.h"
#include "plat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

static const char *USAGE =
    "BitShrink: compresie fara pierderi, verificata SHA-256.\n\n"
    "  BitShrink                       deschide fereastra aplicatiei\n"
    "  BitShrink fisier [folder ...]   comprima fiecare langa original\n"
    "  BitShrink arhiva.bshk           restaureaza langa arhiva\n"
    "  --comprima | --dezarhiveaza     actiunea ceruta (meniul de clic dreapta); implicit: dupa tipul fisierului\n"
    "  BitShrink --integreaza          clic dreapta: „Comprimă cu BitShrink” si „Dezarhivează cu BitShrink”\n"
    "                                  (macOS: Quick Actions in Finder; Windows: meniul Explorer)\n"
    "  BitShrink --dezintegreaza       le scoate\n"
    "  --maxim | --rapid               obiectivul (implicit: echilibrat)\n"
    "  --parola X                      parola arhivelor\n"
    "  --consola                       fara fereastra, in terminal\n"
    "  --browser                       interfata in browserul sistemului\n";

/* ------------------------------------------------------------ sistem */
void app_exe_path(char *out, size_t cap) {
#if defined(_WIN32)
    wchar_t w[4096];
    DWORD n = GetModuleFileNameW(NULL, w, 4096);
    w[n < 4096 ? n : 4095] = 0;
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL);
#elif defined(__APPLE__)
    uint32_t sz = (uint32_t)cap;
    if (_NSGetExecutablePath(out, &sz)) snprintf(out, cap, "BitShrink");
#else
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    out[n > 0 ? n : 0] = 0;
#endif
}
#if !defined(_WIN32)
static void run_detached(const char *const argv[]) {
    pid_t pid;
    if (posix_spawnp(&pid, argv[0], NULL, NULL, (char *const *)argv, environ) == 0) { int st; waitpid(pid, &st, WNOHANG); }
}
#endif
/* deschide un fisier cu programul lui implicit (un fisier extras din arhiva, ca in WinRAR) */
void app_open(const char *path) {
#if defined(_WIN32)
    wchar_t w[4200];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 4200);
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    const char *argv[] = {"open", path, NULL};
    run_detached(argv);
#else
    const char *argv[] = {"xdg-open", path, NULL};
    run_detached(argv);
#endif
}
void app_reveal(const char *path) {
#if defined(_WIN32)
    wchar_t w[4200], args[4300];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 4200);
    _snwprintf(args, 4300, L"/select,\"%ls\"", w);
    ShellExecuteW(NULL, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    const char *argv[] = {"open", "-R", path, NULL};
    run_detached(argv);
#else
    char dir[4096];
    if (bs_isdir(path)) snprintf(dir, sizeof(dir), "%s", path); else bs_dirname(path, dir, sizeof(dir));
    const char *argv[] = {"xdg-open", dir, NULL};
    run_detached(argv);
#endif
}
static void open_browser(const char *url) {
#if defined(_WIN32)
    wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, url, -1, w, 1024);
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    const char *argv[] = {"open", url, NULL};
    run_detached(argv);
#else
    const char *argv[] = {"xdg-open", url, NULL};
    run_detached(argv);
#endif
}
static void notify(const char *title, const char *text) {          /* anunt discret; lipsa lui nu e o eroare */
#if defined(__APPLE__)
    char script[1400];
    char t2[400], x2[800];
    size_t k = 0;
    for (const char *p = title; *p && k < sizeof(t2) - 2; p++) { if (*p == '"' || *p == '\\') t2[k++] = '\\'; t2[k++] = *p; } t2[k] = 0;
    k = 0;
    for (const char *p = text; *p && k < sizeof(x2) - 2; p++) { if (*p == '"' || *p == '\\') x2[k++] = '\\'; x2[k++] = *p; } x2[k] = 0;
    snprintf(script, sizeof(script), "display notification \"%s\" with title \"%s\"", x2, t2);
    const char *argv[] = {"osascript", "-e", script, NULL};
    run_detached(argv);
#elif !defined(_WIN32)
    const char *argv[] = {"notify-send", title, text, NULL};
    run_detached(argv);
#else
    (void)title; (void)text;
#endif
}
static void make_token(char *out) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    uint8_t r[32]; bs_random(r, sizeof(r));
    for (int i = 0; i < 32; i++) out[i] = T[r[i] & 63];
    out[32] = 0;
}

/* ------------------------------------------------------------ actiuni rapide */
static void say_console(void *ctx, const char *t) { (void)ctx; printf("  %s\n", t); fflush(stdout); }
static char g_mode[16] = "auto";                       /* --comprima / --dezarhiveaza: actiunea ceruta din meniul de clic dreapta */
static int quick_console(const char *const *paths, int n, const char *objective, const char *password) {
    int failed = 0;
    char first[700] = "";
    if (!strcmp(g_mode, "comprima") && n > 1) {          /* clic dreapta pe mai multe elemente: o singura arhiva */
        printf("\n%d obiecte → o singură arhivă\n", n);
        bs_outcome o; char err[300] = "";
        if (bs_pack_fast(paths, n, password, say_console, NULL, &o, err) == 0) { printf("  → %s\n", o.line); notify("BitShrink: gata", o.line); return 0; }
        printf("  EROARE: %s\n", err);
        notify("BitShrink: comprimarea nu a reușit", err);
        return 1;
    }
    for (int i = 0; i < n; i++) {
        printf("\n%s\n", bs_basename(paths[i]));
        bs_outcome o; char err[300] = "";
        if (app_quick_one(paths[i], g_mode, objective, password, say_console, NULL, &o, err) == 0) {
            printf("  → %s\n", o.line);
            if (!first[0]) snprintf(first, sizeof(first), "%s", o.line);
        } else {
            failed++;
            printf("  EROARE: %s%s\n", err, (!password && strstr(err, "parol")) ? "  (dacă arhiva are parolă: BitShrink arhiva.bshk --parola PAROLA)" : "");
            if (!first[0]) snprintf(first, sizeof(first), "%s: %s", bs_basename(paths[i]), err);
        }
    }
    char title[120], text[200];
    if (failed) snprintf(title, sizeof(title), "BitShrink: %d din %d nu au reușit", failed, n); else snprintf(title, sizeof(title), "BitShrink: gata");
    if (n == 1) snprintf(text, sizeof(text), "%.190s", first); else snprintf(text, sizeof(text), "%d din %d fișiere procesate", n - failed, n);
    notify(title, text);
    printf("\n%s\n", title);
    return failed ? 1 : 0;
}
static char g_url_base[128], g_token[40], g_objective[16] = "echilibrat", *g_password = NULL;
static void *g_qjob;
static void quick_watch(void *arg) {                     /* la succes, fereastra se inchide singura dupa 2,5 s */
    (void)arg;
    for (;;) {
        int f = api_quick_failed(g_qjob);
        if (f >= 0) {
            g_win_exit_code = f ? 1 : 0;
            if (!f) { plat_sleep_ms(2500); win_close_all(); }
            return;
        }
        plat_sleep_ms(100);
    }
}
static int start_quick(const char *const *paths, int n, char *url, size_t cap) {
    int archives = 0;
    for (int i = 0; i < n; i++) archives += !bs_isdir(paths[i]) && bs_is_archive(paths[i]);
    const char *title = !strcmp(g_mode, "comprima") ? "Comprimare" : !strcmp(g_mode, "dezarhiveaza") ? "Restaurare"
                      : archives == n ? "Restaurare" : archives ? "Comprimare și restaurare" : "Comprimare";
    g_qjob = api_quick_start(paths, n, g_objective, g_password, title, g_mode);
    if (!g_qjob || api_quick_run(g_qjob)) return -1;
    plat_spawn(quick_watch, NULL);
    snprintf(url, cap, "%s/progress.html#t=%s", g_url_base, g_token);
    return 0;
}

int main(int argc, char **argv) {
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
    int wargc; wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);       /* argumente UTF-8, cu diacritice */
    static char *uargv[512];
    for (int i = 0; i < wargc && i < 512; i++) {
        int k = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        uargv[i] = malloc((size_t)k); WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, uargv[i], k, NULL, NULL);
    }
    argc = wargc < 512 ? wargc : 512; argv = uargv;
#endif
    const char *paths[256]; int np = 0;
    int consola = 0, browser = 0, integ = -1, server_only = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--parola")) { if (i + 1 >= argc) { printf("Lipsește parola după --parola.\n"); return 2; } g_password = argv[++i]; }
        else if (!strcmp(a, "--maxim")) snprintf(g_objective, sizeof(g_objective), "maxim");
        else if (!strcmp(a, "--rapid")) snprintf(g_objective, sizeof(g_objective), "rapid");
        else if (!strcmp(a, "--consola")) consola = 1;
        else if (!strcmp(a, "--comprima")) snprintf(g_mode, sizeof(g_mode), "comprima");
        else if (!strcmp(a, "--dezarhiveaza")) snprintf(g_mode, sizeof(g_mode), "dezarhiveaza");
        else if (!strcmp(a, "--browser") || !strcmp(a, "--no-browser")) browser = 1;
        else if (!strcmp(a, "--server")) server_only = 1;                 /* teste: doar serverul */
        else if (!strcmp(a, "--integreaza")) integ = 1;
        else if (!strcmp(a, "--dezintegreaza")) integ = 0;
        else if (!strcmp(a, "--help") || !strcmp(a, "-h")) { printf("%s", USAGE); return 0; }
        else if (!strcmp(a, "--version")) { printf("BitShrink %s\n", BS_VERSION); return 0; }
        else if (!strncmp(a, "-psn_", 5)) continue;                       /* argument adaugat de macOS */
        else if (!strncmp(a, "--", 2)) { printf("%s", USAGE); return 2; }
        else if (np < 256) paths[np++] = a;
    }
    if (integ >= 0) {
        char msg[700];
        int r = app_integrate(integ, msg, sizeof(msg));
        printf("%s\n", msg);
        return r ? 1 : 0;
    }
    int tty = isatty(fileno(stdin));
    if (np && (consola || tty)) return quick_console(paths, np, g_objective, g_password);
    make_token(g_token);
    api_init(g_token);
    atexit(api_shutdown);
    int port = http_start(api_handle, NULL);
    if (port < 0) { fprintf(stderr, "Nu pot porni serverul local.\n"); return np ? quick_console(paths, np, g_objective, g_password) : 1; }
    snprintf(g_url_base, sizeof(g_url_base), "http://127.0.0.1:%d", port);
    char main_url[256];
    snprintf(main_url, sizeof(main_url), "%s/#t=%s", g_url_base, g_token);
    if (server_only) { printf("%d %s\n", port, g_token); fflush(stdout); for (;;) plat_sleep_ms(1000); }
    if (!browser) {
        win_app spec = {main_url, start_quick};
        if (win_run(&spec, paths, np) == 0) return g_win_exit_code;
    }
    if (np) return quick_console(paths, np, g_objective, g_password);
    open_browser(main_url);
    printf("BitShrink rulează la %s  (închideți această fereastră pentru a opri)\n", g_url_base);
    fflush(stdout);
    for (;;) plat_sleep_ms(1000);
}
