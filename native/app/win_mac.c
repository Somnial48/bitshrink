/* Fereastra nativa pe macOS, in C: Cocoa + WKWebView prin runtime-ul Objective-C (objc_msgSend).
 * Interfata este pagina servita de serverul local; fereastra adauga ce o pagina nu poate face singura:
 * caile fisierelor trase din Finder, dialogul de alegere a fisierelor, salvarea descarcarilor in
 * Descarcari, fisierele deschise cu aplicatia (evenimente Apple) si meniul Edit (copiere/lipire). */
#include "app.h"
#include "bs_fs.h"

#include <objc/message.h>
#include <objc/runtime.h>
#include <CoreGraphics/CGGeometry.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef signed char BOOL_;
#define S(x) sel_registerName(x)
#define CL(x) ((id)objc_getClass(x))
static id m0(id o, const char *s) { return ((id(*)(id, SEL))objc_msgSend)(o, S(s)); }
static id m1(id o, const char *s, id a) { return ((id(*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static void v1(id o, const char *s, id a) { ((void (*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static void vb(id o, const char *s, BOOL_ b) { ((void (*)(id, SEL, BOOL_))objc_msgSend)(o, S(s), b); }
static void vl(id o, const char *s, long v) { ((void (*)(id, SEL, long))objc_msgSend)(o, S(s), v); }
static id str(const char *s) { return ((id(*)(id, SEL, const char *))objc_msgSend)(CL("NSString"), S("stringWithUTF8String:"), s); }
static const char *cstr(id s) { return s ? ((const char *(*)(id, SEL))objc_msgSend)(s, S("UTF8String")) : ""; }

typedef struct { void *isa; int flags, reserved; void (*invoke)(void *, ...); } block_t;
int g_win_exit_code = 0;

static id g_app, g_delegate, g_webview, g_window;
static const win_app *g_spec;
static char *g_pending[64]; static int g_npending = 0;
static int g_launched = 0;

/* ------------------------------------------------------------ meniul */
static id item(const char *title, const char *action, const char *key) {
    id it = m0(CL("NSMenuItem"), "alloc");
    return ((id(*)(id, SEL, id, SEL, id))objc_msgSend)(it, S("initWithTitle:action:keyEquivalent:"), str(title), action ? S(action) : NULL, str(key));
}
static void build_menu(void) {
    id bar = m0(m0(CL("NSMenu"), "alloc"), "init");
    id appItem = m0(m0(CL("NSMenuItem"), "alloc"), "init"), editItem = m0(m0(CL("NSMenuItem"), "alloc"), "init");
    v1(bar, "addItem:", appItem); v1(bar, "addItem:", editItem);
    id appMenu = m1(m0(CL("NSMenu"), "alloc"), "initWithTitle:", str("BitShrink"));
    v1(appMenu, "addItem:", item("Ascunde BitShrink", "hide:", "h"));
    v1(appMenu, "addItem:", item("Ieșire din BitShrink", "terminate:", "q"));
    v1(appItem, "setSubmenu:", appMenu);
    id edit = m1(m0(CL("NSMenu"), "alloc"), "initWithTitle:", str("Editare"));
    v1(edit, "addItem:", item("Anulează", "undo:", "z"));
    v1(edit, "addItem:", item("Taie", "cut:", "x"));
    v1(edit, "addItem:", item("Copiază", "copy:", "c"));
    v1(edit, "addItem:", item("Lipește", "paste:", "v"));
    v1(edit, "addItem:", item("Selectează tot", "selectAll:", "a"));
    v1(editItem, "setSubmenu:", edit);
    v1(g_app, "setMainMenu:", bar);
}

/* ------------------------------------------------------------ fereastra */
static id make_window(const char *url, const char *title, int w, int h, int small) {
    CGRect r = CGRectMake(0, 0, w, h);
    unsigned long mask = small ? (1 | 2) : (1 | 2 | 4 | 8);
    id win = ((id(*)(id, SEL, CGRect, unsigned long, unsigned long, BOOL_))objc_msgSend)(m0(CL("NSWindow"), "alloc"),
              S("initWithContentRect:styleMask:backing:defer:"), r, mask, 2, 0);
    v1(win, "setTitle:", str(title));
    vb(win, "setReleasedWhenClosed:", 0);
    if (!small) ((void (*)(id, SEL, CGSize))objc_msgSend)(win, S("setMinSize:"), CGSizeMake(900, 600));
    else vl(win, "setLevel:", 3);                         /* deasupra celorlalte, ca la 7-Zip */
    id cfg = m0(m0(CL("WKWebViewConfiguration"), "alloc"), "init");
    id wv = ((id(*)(id, SEL, CGRect, id))objc_msgSend)(m0(CL("BSWebView"), "alloc"), S("initWithFrame:configuration:"), r, cfg);
    vl(wv, "setAutoresizingMask:", 18);
    v1(wv, "setNavigationDelegate:", g_delegate);
    v1(wv, "setUIDelegate:", g_delegate);
    id nsurl = m1(CL("NSURL"), "URLWithString:", str(url));
    v1(wv, "loadRequest:", m1(CL("NSURLRequest"), "requestWithURL:", nsurl));
    v1(win, "setContentView:", wv);
    m0(win, "center");
    v1(win, "makeKeyAndOrderFront:", NULL);
    vb(g_app, "activateIgnoringOtherApps:", 1);
    if (!small) g_webview = wv;
    g_window = win;
    return win;
}
/* aceeasi cale o singura data: lansat cu argumente, macOS trimite unele cai si prin application:openFiles: */
static void add_pending(const char *p) {
    for (int i = 0; i < g_npending; i++) if (!strcmp(g_pending[i], p)) return;
    if (g_npending < 64) g_pending[g_npending++] = strdup(p);
}
static void open_for(const char *const *paths, int n) {
    char url[512];
    if (n > 0 && g_spec->start_quick && g_spec->start_quick(paths, n, url, sizeof(url)) == 0) make_window(url, "BitShrink", 480, 300, 1);
    else make_window(g_spec->main_url, "BitShrink", 1240, 820, 0);
}

/* ------------------------------------------------------------ metodele delegatului */
static BOOL_ should_terminate_after_last(id self, SEL c, id app) { (void)self; (void)c; (void)app; return 1; }
static void did_finish(id self, SEL c, id note) {
    (void)self; (void)c; (void)note;
    g_launched = 1;
    open_for((const char *const *)g_pending, g_npending);
    for (int i = 0; i < g_npending; i++) free(g_pending[i]);
    g_npending = 0;
}
static void open_files(id self, SEL c, id app, id names) {
    (void)self; (void)c;
    long n = ((long (*)(id, SEL))objc_msgSend)(names, S("count"));
    if (!g_launched) {                                    /* lansat de Finder cu fisiere: actiune rapida */
        for (long i = 0; i < n; i++) add_pending(cstr(((id(*)(id, SEL, long))objc_msgSend)(names, S("objectAtIndex:"), i)));
    } else if (g_webview) {                               /* aplicatia ruleaza deja: le primeste arhivatorul */
        bs_buf js = {0};
        bs_buf_printf(&js, "window.BitShrinkDesk && BitShrinkDesk.open(");
        bj *arr = bj_arr();
        for (long i = 0; i < n; i++) bj_push(arr, bj_s(cstr(((id(*)(id, SEL, long))objc_msgSend)(names, S("objectAtIndex:"), i))));
        bj_dump(arr, &js); bj_free(arr);
        bs_buf_putc(&js, ')');
        ((void (*)(id, SEL, id, id))objc_msgSend)(g_webview, S("evaluateJavaScript:completionHandler:"), str((char *)js.p), NULL);
        bs_buf_free(&js);
    }
    vl(app, "replyToOpenOrPrint:", 0);
}
static void save_download(const char *pq) {
    http_res r; memset(&r, 0, sizeof(r));
    api_internal_get(pq, &r);
    if (r.status == 200 && r.body.n) {
        char fn[300] = "rezultat";
        const char *k = strstr(r.disposition, "filename*=UTF-8''");
        if (k) http_urldecode(k + 17, strlen(k + 17), fn, sizeof(fn));
        else if ((k = strstr(r.disposition, "filename=\""))) { snprintf(fn, sizeof(fn), "%s", k + 10); char *q = strchr(fn, '"'); if (q) *q = 0; }
        char safe[300], dir[2048], target[2400], out[2400];
        bs_safe_name(fn, safe, sizeof(safe));
        snprintf(dir, sizeof(dir), "%s/Downloads", bs_home());
        bs_path_join(target, sizeof(target), bs_isdir(dir) ? dir : bs_home(), safe);
        bs_free_path(target, out, sizeof(out));
        if (bs_write_new(out, r.body.p, r.body.n) == 0) app_reveal(out);
    }
    bs_buf_free(&r.body);
}
static void decide_action(id self, SEL c, id wv, id action, block_t *handler) {
    (void)self; (void)c; (void)wv;
    id url = m0(m0(action, "request"), "URL");
    const char *s = cstr(m0(url, "absoluteString"));
    const char *host = strstr(s, "://127.0.0.1:");
    long policy = 1;                                       /* WKNavigationActionPolicyAllow */
    if (host) {
        const char *pq = strchr(host + 3, '/');
        if (pq && ((!strncmp(pq, "/api/jobs/", 10) && strstr(pq, "/download")) || !strncmp(pq, "/api/bundle", 11))) {
            save_download(pq);
            policy = 0;                                    /* descarcarea s-a facut aici, pagina ramane */
        }
    } else if (!strncmp(s, "http", 4)) {                   /* legaturi externe: in browserul sistemului */
        v1(m0(CL("NSWorkspace"), "sharedWorkspace"), "openURL:", url);
        policy = 0;
    }
    ((void (*)(void *, long))handler->invoke)(handler, policy);
}
static void open_panel(id self, SEL c, id wv, id params, id frame, block_t *handler) {
    (void)self; (void)c; (void)wv; (void)frame;
    id panel = m0(CL("NSOpenPanel"), "openPanel");
    BOOL_ multi = ((BOOL_(*)(id, SEL))objc_msgSend)(params, S("allowsMultipleSelection"));
    vb(panel, "setAllowsMultipleSelection:", multi);
    BOOL_ dirs = 0;                                      /* <input webkitdirectory>: „Comprimă un folder” */
    if (((BOOL_(*)(id, SEL, SEL))objc_msgSend)(params, S("respondsToSelector:"), S("allowsDirectories")))
        dirs = ((BOOL_(*)(id, SEL))objc_msgSend)(params, S("allowsDirectories"));
    vb(panel, "setCanChooseDirectories:", dirs);
    vb(panel, "setCanChooseFiles:", !dirs);
    long r = ((long (*)(id, SEL))objc_msgSend)(panel, S("runModal"));
    ((void (*)(void *, id))handler->invoke)(handler, r == 1 ? m0(panel, "URLs") : NULL);
}
static BOOL_ perform_drag(id self, SEL c, id sender) {
    id pb = m0(sender, "draggingPasteboard");
    id classes = m1(CL("NSArray"), "arrayWithObject:", CL("NSURL"));
    id opts = ((id(*)(id, SEL, id, id))objc_msgSend)(CL("NSDictionary"), S("dictionaryWithObject:forKey:"),
              ((id(*)(id, SEL, BOOL_))objc_msgSend)(CL("NSNumber"), S("numberWithBool:"), 1), str("NSPasteboardURLReadingFileURLsOnlyKey"));
    id urls = ((id(*)(id, SEL, id, id))objc_msgSend)(pb, S("readObjectsForClasses:options:"), classes, opts);
    long n = urls ? ((long (*)(id, SEL))objc_msgSend)(urls, S("count")) : 0;
    for (long i = 0; i < n; i++) api_dropped_add(cstr(m0(((id(*)(id, SEL, long))objc_msgSend)(urls, S("objectAtIndex:"), i), "path")));
    struct objc_super sup = {self, class_getSuperclass(object_getClass(self))};
    return ((BOOL_(*)(struct objc_super *, SEL, id))objc_msgSendSuper)(&sup, c, sender);
}

/* ------------------------------------------------------------ pornire */
static void make_classes(void) {
    Class d = objc_allocateClassPair((Class)objc_getClass("NSObject"), "BSAppDelegate", 0);
    class_addMethod(d, S("applicationShouldTerminateAfterLastWindowClosed:"), (IMP)should_terminate_after_last, "c@:@");
    class_addMethod(d, S("applicationDidFinishLaunching:"), (IMP)did_finish, "v@:@");
    class_addMethod(d, S("application:openFiles:"), (IMP)open_files, "v@:@@");
    class_addMethod(d, S("webView:decidePolicyForNavigationAction:decisionHandler:"), (IMP)decide_action, "v@:@@@?");
    class_addMethod(d, S("webView:runOpenPanelWithParameters:initiatedByFrame:completionHandler:"), (IMP)open_panel, "v@:@@@@?");
    objc_registerClassPair(d);
    Class w = objc_allocateClassPair((Class)objc_getClass("WKWebView"), "BSWebView", 0);
    class_addMethod(w, S("performDragOperation:"), (IMP)perform_drag, "c@:@");
    objc_registerClassPair(w);
}
int win_run(const win_app *spec, const char *const *paths, int n) {
    g_spec = spec;
    m0(CL("NSAutoreleasePool"), "new");
    g_app = m0(CL("NSApplication"), "sharedApplication");
    vl(g_app, "setActivationPolicy:", 0);
    make_classes();
    g_delegate = m0(m0(CL("BSAppDelegate"), "alloc"), "init");
    v1(g_app, "setDelegate:", g_delegate);
    build_menu();
    for (int i = 0; i < n; i++) add_pending(paths[i]);
    v1(g_app, "run", NULL);
    return 0;
}
static void close_now(void *ctx) { (void)ctx; exit(g_win_exit_code); }
void win_close_all(void) { dispatch_async_f(dispatch_get_main_queue(), NULL, close_now); }
