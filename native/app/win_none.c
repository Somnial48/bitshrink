/* Fara fereastra nativa (teste, servere): win_run cere folosirea browserului. */
#include "app.h"
#include <stdlib.h>

int g_win_exit_code = 0;
int win_run(const win_app *spec, const char *const *paths, int n) { (void)spec; (void)paths; (void)n; return 1; }
void win_close_all(void) { exit(g_win_exit_code); }
