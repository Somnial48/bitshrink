/* Fire de executie si mutexuri, portabil (POSIX / Windows), pentru aplicatie. */
#ifndef BS_PLAT_H
#define BS_PLAT_H

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
/* WebAssembly fara fire (site): totul ruleaza pe loc, in Web Worker-ul care gazduieste modulul */
#include <stdlib.h>
typedef int plat_mutex;
static inline void plat_mutex_init(plat_mutex *m) { (void)m; }
static inline void plat_lock(plat_mutex *m) { (void)m; }
static inline void plat_unlock(plat_mutex *m) { (void)m; }
static inline int plat_spawn(void (*f)(void *), void *a) { f(a); return 0; }
static inline void plat_sleep_ms(int ms) { (void)ms; }
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
typedef CRITICAL_SECTION plat_mutex;
static inline void plat_mutex_init(plat_mutex *m) { InitializeCriticalSection(m); }
static inline void plat_lock(plat_mutex *m) { EnterCriticalSection(m); }
static inline void plat_unlock(plat_mutex *m) { LeaveCriticalSection(m); }
typedef struct { void (*f)(void *); void *a; } plat_thr_arg;
static DWORD WINAPI plat_tramp(LPVOID p) { plat_thr_arg t = *(plat_thr_arg *)p; free(p); t.f(t.a); return 0; }
static inline int plat_spawn(void (*f)(void *), void *a) {       /* fir detasat */
    plat_thr_arg *t = (plat_thr_arg *)malloc(sizeof(*t));
    if (!t) return -1;
    t->f = f; t->a = a;
    HANDLE h = CreateThread(NULL, 0, plat_tramp, t, 0, NULL);
    if (!h) { free(t); return -1; }
    CloseHandle(h);
    return 0;
}
static inline void plat_sleep_ms(int ms) { Sleep((DWORD)ms); }
#else
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
typedef pthread_mutex_t plat_mutex;
static inline void plat_mutex_init(plat_mutex *m) { pthread_mutex_init(m, NULL); }
static inline void plat_lock(plat_mutex *m) { pthread_mutex_lock(m); }
static inline void plat_unlock(plat_mutex *m) { pthread_mutex_unlock(m); }
typedef struct { void (*f)(void *); void *a; } plat_thr_arg;
static void *plat_tramp(void *p) { plat_thr_arg t = *(plat_thr_arg *)p; free(p); t.f(t.a); return NULL; }
static inline int plat_spawn(void (*f)(void *), void *a) {
    plat_thr_arg *t = (plat_thr_arg *)malloc(sizeof(*t));
    if (!t) return -1;
    t->f = f; t->a = a;
    pthread_t th;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&at, 8u << 20);
    int r = pthread_create(&th, &at, plat_tramp, t);
    pthread_attr_destroy(&at);
    if (r) { free(t); return -1; }
    return 0;
}
static inline void plat_sleep_ms(int ms) { struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L}; nanosleep(&t, NULL); }
#endif

#endif
