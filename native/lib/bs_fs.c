/* Fisiere si foldere, portabil. Toate caile sunt UTF-8; pe Windows se convertesc in UTF-16
 * (altfel numele cu diacritice nu s-ar putea deschide). */
#include "bs_fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc((size_t)n * sizeof(wchar_t)) : NULL;
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
static char *narrow(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = n > 0 ? malloc((size_t)n) : NULL;
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}
FILE *bs_fopen(const char *path, const char *mode) {
    wchar_t *p = wide(path), *m = wide(mode);
    FILE *f = p && m ? _wfopen(p, m) : NULL;
    free(p); free(m);
    return f;
}
int bs_stat(const char *path, bs_statinfo *st) {
    wchar_t *p = wide(path);
    struct _stat64 s;
    int r = p ? _wstat64(p, &s) : -1;
    free(p);
    if (r) return -1;
    st->size = s.st_size; st->mtime = (int64_t)s.st_mtime; st->is_dir = (s.st_mode & _S_IFDIR) != 0;
    st->is_link = 0;
    return 0;
}
int bs_mkdir(const char *path) { wchar_t *p = wide(path); int r = p ? _wmkdir(p) : -1; free(p); return r; }
int bs_rmdir(const char *path) { wchar_t *p = wide(path); int r = p ? _wrmdir(p) : -1; free(p); return r; }
int bs_remove(const char *path) { wchar_t *p = wide(path); int r = p ? _wremove(p) : -1; free(p); return r; }
int bs_rename(const char *from, const char *to) {
    wchar_t *a = wide(from), *b = wide(to);
    int r = a && b && MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
    free(a); free(b);
    return r;
}
int bs_listdir(const char *path, bs_dir_cb cb, void *ctx) {
    char pat[4096];
    snprintf(pat, sizeof(pat), "%s\\*", path);
    wchar_t *w = wide(pat);
    WIN32_FIND_DATAW fd;
    HANDLE h = w ? FindFirstFileW(w, &fd) : INVALID_HANDLE_VALUE;
    free(w);
    if (h == INVALID_HANDLE_VALUE) return -1;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        char *name = narrow(fd.cFileName);
        if (!name) continue;
        bs_statinfo st;
        st.is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        st.is_link = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        st.size = ((int64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        st.mtime = (int64_t)((((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime) / 10000000ULL - 11644473600ULL);
        st.hidden = (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0;
        int stop = cb(ctx, name, &st);
        free(name);
        if (stop) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return 0;
}
const char *bs_tmpdir(void) {
    static char t[1024];
    wchar_t w[MAX_PATH + 1];
    DWORD n = GetTempPathW(MAX_PATH, w);
    char *s = n ? narrow(w) : NULL;
    snprintf(t, sizeof(t), "%s", s ? s : ".");
    free(s);
    size_t k = strlen(t);
    if (k > 1 && (t[k - 1] == '\\' || t[k - 1] == '/')) t[k - 1] = 0;
    return t;
}
void bs_abspath(const char *in, char *out, size_t cap) {
    wchar_t *w = wide(in), full[4096];
    DWORD n = w ? GetFullPathNameW(w, 4096, full, NULL) : 0;
    free(w);
    char *s = n && n < 4096 ? narrow(full) : NULL;
    snprintf(out, cap, "%s", s ? s : in);
    free(s);
}
const char *bs_home(void) {
    static char h[1024];
    const char *up = getenv("USERPROFILE");
    snprintf(h, sizeof(h), "%s", up ? up : "C:\\");
    return h;
}
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
FILE *bs_fopen(const char *path, const char *mode) { return fopen(path, mode); }
int bs_stat(const char *path, bs_statinfo *st) {
    struct stat s, l;
    if (stat(path, &s)) return -1;
    st->size = (int64_t)s.st_size; st->mtime = (int64_t)s.st_mtime; st->is_dir = S_ISDIR(s.st_mode);
    st->is_link = lstat(path, &l) == 0 && S_ISLNK(l.st_mode);
    st->hidden = 0;
    return 0;
}
int bs_mkdir(const char *path) { return mkdir(path, 0755); }
int bs_rmdir(const char *path) { return rmdir(path); }
int bs_remove(const char *path) { return remove(path); }
int bs_rename(const char *from, const char *to) { return rename(from, to); }
int bs_listdir(const char *path, bs_dir_cb cb, void *ctx) {
    DIR *d = opendir(path);
    if (!d) return -1;
    struct dirent *e;
    char full[4096];
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(full, sizeof(full), "%s/%s", path, e->d_name);
        bs_statinfo st;
        if (bs_stat(full, &st)) continue;
        st.hidden = e->d_name[0] == '.';
        if (cb(ctx, e->d_name, &st)) break;
    }
    closedir(d);
    return 0;
}
const char *bs_tmpdir(void) {
    const char *t = getenv("TMPDIR");
    return t && *t ? t : "/tmp";
}
const char *bs_home(void) {
    const char *h = getenv("HOME");
    return h && *h ? h : "/";
}
void bs_abspath(const char *in, char *out, size_t cap) {
    char cwd[2048];
    if (in[0] == '/' || !getcwd(cwd, sizeof(cwd))) snprintf(out, cap, "%s", in);
    else snprintf(out, cap, "%s/%s", cwd, in);
}
#endif

int bs_exists(const char *path) { bs_statinfo st; return bs_stat(path, &st) == 0; }
int bs_isdir(const char *path) { bs_statinfo st; return bs_stat(path, &st) == 0 && st.is_dir; }
int64_t bs_filesize(const char *path) { bs_statinfo st; return bs_stat(path, &st) == 0 ? st.size : -1; }

int bs_read_file(const char *path, bs_buf *out, int64_t limit) {
    FILE *f = bs_fopen(path, "rb");
    if (!f) return -1;
    uint8_t tmp[1 << 16];
    size_t k;
    while ((k = fread(tmp, 1, sizeof(tmp), f)) > 0) {
        if (limit >= 0 && (int64_t)(out->n + k) > limit) k = (size_t)(limit - (int64_t)out->n);
        if (bs_buf_put(out, tmp, k)) { fclose(f); return -1; }
        if (limit >= 0 && (int64_t)out->n >= limit) break;
    }
    fclose(f);
    return 0;
}
int bs_read_at(const char *path, int64_t off, size_t n, bs_buf *out) {
    FILE *f = bs_fopen(path, "rb");
    if (!f) return -1;
#if defined(_WIN32)
    _fseeki64(f, off, SEEK_SET);
#else
    fseeko(f, (off_t)off, SEEK_SET);
#endif
    uint8_t *tmp = malloc(n ? n : 1);
    size_t k = tmp ? fread(tmp, 1, n, f) : 0;
    int r = tmp ? bs_buf_put(out, tmp, k) : -1;
    free(tmp);
    fclose(f);
    return r;
}
/* scriere sigura: fisier temporar, apoi redenumire (nimic pe jumatate) */
int bs_write_new(const char *path, const void *d, size_t n) {
    char part[4200];
    snprintf(part, sizeof(part), "%s.partial", path);
    FILE *f = bs_fopen(part, "wb");
    if (!f) return -1;
    int ok = fwrite(d, 1, n, f) == n;
    ok = fclose(f) == 0 && ok;
    if (!ok || bs_rename(part, path)) { bs_remove(part); return -1; }
    return 0;
}
void bs_path_join(char *out, size_t cap, const char *a, const char *b) {
    size_t k = strlen(a);
    int sep = k && (a[k - 1] == '/' || a[k - 1] == '\\');
    snprintf(out, cap, "%s%s%s", a, sep ? "" : BS_SEP, b);
}
const char *bs_basename(const char *p) {
    const char *b = p;
    for (const char *q = p; *q; q++) if ((*q == '/' || *q == '\\') && q[1]) b = q + 1;
    return b;
}
void bs_dirname(const char *p, char *out, size_t cap) {
    snprintf(out, cap, "%s", p);
    size_t k = strlen(out);
    while (k > 1 && (out[k - 1] == '/' || out[k - 1] == '\\')) out[--k] = 0;
    while (k > 0 && out[k - 1] != '/' && out[k - 1] != '\\') k--;
    if (k == 0) { snprintf(out, cap, "."); return; }
    if (k == 1 || (k == 3 && out[1] == ':')) { out[k] = 0; return; }   /* "/" sau "C:\" */
    out[k - 1] = 0;
}
/* prima cale libera: nume.ext, nume (2).ext, ... (".tar.bshk" ramane intreg) */
void bs_free_path(const char *path, char *out, size_t cap) {
    if (!bs_exists(path)) { snprintf(out, cap, "%s", path); return; }
    char stem[4096], ext[64] = "";
    snprintf(stem, sizeof(stem), "%s", path);
    const char *base = bs_basename(stem);
    char *dot = strrchr(stem, '.');
    if (dot && dot > base) {
        snprintf(ext, sizeof(ext), "%s", dot); *dot = 0;
        size_t L = strlen(stem);
        if (!strcmp(ext, ".bshk") && L > 4 && !strcmp(stem + L - 4, ".tar")) { stem[L - 4] = 0; snprintf(ext, sizeof(ext), ".tar.bshk"); }
    }
    for (int k = 2;; k++) {
        snprintf(out, cap, "%s (%d)%s", stem, k, ext);
        if (!bs_exists(out)) return;
    }
}
