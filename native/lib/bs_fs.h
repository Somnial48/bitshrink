/* Fisiere si foldere, portabil (UTF-8 peste tot). */
#ifndef BS_FS_H
#define BS_FS_H

#include <stdio.h>
#include "bitshrink.h"

#if defined(_WIN32)
#define BS_SEP "\\"
#else
#define BS_SEP "/"
#endif

typedef struct { int64_t size, mtime; int is_dir, is_link, hidden; } bs_statinfo;
typedef int (*bs_dir_cb)(void *ctx, const char *name, const bs_statinfo *st);   /* != 0: opreste */

FILE *bs_fopen(const char *path, const char *mode);
int bs_stat(const char *path, bs_statinfo *st);
int bs_exists(const char *path);
int bs_isdir(const char *path);
int64_t bs_filesize(const char *path);
int bs_mkdir(const char *path);
int bs_rmdir(const char *path);
int bs_remove(const char *path);
int bs_rename(const char *from, const char *to);
int bs_listdir(const char *path, bs_dir_cb cb, void *ctx);
int bs_read_file(const char *path, bs_buf *out, int64_t limit);   /* limit < 0: tot */
int bs_read_at(const char *path, int64_t off, size_t n, bs_buf *out);
int bs_write_new(const char *path, const void *d, size_t n);
void bs_path_join(char *out, size_t cap, const char *a, const char *b);
const char *bs_basename(const char *p);
void bs_dirname(const char *p, char *out, size_t cap);
void bs_free_path(const char *path, char *out, size_t cap);
const char *bs_tmpdir(void);
const char *bs_home(void);
void bs_abspath(const char *in, char *out, size_t cap);

#endif
