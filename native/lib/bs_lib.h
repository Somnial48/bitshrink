/* Partea de nivel inalt a libbitshrink: detectare, recomandare, actiuni rapide, urma bit cu bit. */
#ifndef BS_LIB_H
#define BS_LIB_H

#include "bitshrink.h"

typedef void (*bs_progress_cb)(void *ctx, const char *text);

/* ------------------------------------------------------------ detectare (bs_advisor.c) */
typedef struct {
    char name[256]; int64_t size;
    char label[96], category[24];
    int compressed; double entropy;
    int64_t stride; char stride_source[48];
    char media_kind[8];
} bs_profile;
void bs_inspect_bytes(const uint8_t *head, size_t hn, const uint8_t *sample, size_t sn, const char *name, int64_t size, bs_profile *p);
int bs_inspect_file(const char *path, const char *name, bs_profile *p);
bj *bs_profile_json(const bs_profile *p);

/* ------------------------------------------------------------ recomandare (bs_advisor.c) */
int bs_objective_ok(const char *objective);              /* maxim | echilibrat | rapid */
int bs_byte_candidates(const bs_profile *p, bs_config *out); /* out: cel putin 16 locuri */
/* asistentul („mini AI”, k vecini, ca bitshrink/asistent.py): trasaturi, proba, decizia „doar stocare” */
void bs_asistent_trasaturi(const uint8_t *d, size_t n, int64_t size, int64_t stride, int *t);
int bs_asistent_proba(const char *path, int64_t size, bs_buf *out);
int bs_asistent_stocheaza(const int *t);
int bs_asistent_n(void);
const bj *bs_choose(const bj *rows, int64_t size, const char *objective);
/* acelasi JSON ca advisor.analyze din Python (modul octeti) */
bj *bs_analyze(const char *path, const char *name, const char *objective, double budget, bs_progress_cb say, void *ctx, char *err);

/* ------------------------------------------------------------ actiuni rapide (bs_quick.c) */
typedef struct {
    char action[16];                                      /* "comprimat" | "restaurat" | "testat" */
    char source[4096], out[4096], label[256];
    int64_t in_bytes, out_bytes;
    char line[600];
} bs_outcome;
int bs_pack(const char *path, const char *objective, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
/* ca bs_pack, dar cu metoda data (JSON de configuratie), fara masurarea candidatilor: programul „bshk” */
int bs_pack_with(const char *path, const char *cfg_json, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
/* mai multe fisiere/foldere intr-o SINGURA arhiva „Arhivă.tar.bshk” (n = 1: ca bs_pack / bs_pack_with);
 * cfg_json NULL = metoda aleasa prin masurare */
int bs_pack_many(const char *const *paths, int n, const char *objective, const char *cfg_json, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
/* actiunea rapida (clic dreapta): fara masurarea algoritmilor; SCA 3, la foldere / mai multe elemente cu
 * antetele tar separate; apoi aceeasi verificare si aceeasi pastrare a marimii originale */
int bs_pack_fast(const char *const *paths, int n, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
int bs_unpack(const char *path, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
/* ca WinRAR/7-Zip: extragere in folderul ales (dest NULL = langa arhiva), optional intr-un folder nou cu numele
 * arhivei, doar elementele alese (sel, cai cu „/”) relativ la folderul curent din arhiva (strip) */
int bs_unpack_ex(const char *path, const char *password, const char *dest, int subfolder, const char *const *sel, int nsel,
                 const char *strip, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
/* continutul unei arhive: {path, name, kind: folder|file, archive_bytes, total, algo, protected, entries: [{path, size, dir, mtime}]} */
bj *bs_archive_contents(const char *path, const char *password, char *err);
/* ca bs_pack_many cu masurare, dar cu numele arhivei ales (NULL = implicit) */
int bs_pack_named(const char *const *paths, int n, const char *objective, const char *outname, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
int bs_test(const char *path, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
/* daca arhiva r e mai mare decat originalul, o inlocuieste cu cea mai mica varianta verificata care pastreaza
 * marimea (folder: antete tar separate + SCA; apoi stocarea); cfg si label se actualizeaza */
void bs_keep_original_size(const bs_buf *data, const char *name, int folder, int64_t original, const char *password,
                           bs_config *cfg, char **label, bs_run_result *r, bs_progress_cb say, void *ctx);
int64_t bs_folder_files_total(const uint8_t *d, size_t n);   /* suma fisierelor dintr-un folder BitShrink (tar); -1 altfel */
int bs_handle(const char *path, const char *objective, const char *password, bs_progress_cb say, void *ctx, bs_outcome *o, char *err);
int bs_is_archive(const char *path);
void bs_human_size(double n, char *out, size_t cap);

/* ------------------------------------------------------------ urma bit cu bit (bs_trace.c) */
#define BS_TRACE_LIMIT 1024
#define BS_TRACE_MAX 4096
bj *bs_bittrace(const uint8_t *data, int64_t n, const char *name, int order, int64_t limit, char *err);

#endif
