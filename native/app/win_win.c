/* Fereastra nativa pe Windows, in C: Win32 + WebView2 (interfete COM apelate din C, COBJMACROS).
 * Caile fisierelor trase in fereastra vin prin mesajul „FilesDropped” al paginii (desk.js), cu obiectele
 * ICoreWebView2File atasate. Descarcarile si dialogul de alegere a fisierelor sunt cele ale WebView2. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include "WebView2.h"
#include "app.h"
#include "bs_fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_win_exit_code = 0;
extern const IID BS_IID_ICoreWebView2WebMessageReceivedEventArgs2;   /* generate din WebView2.h (build_app.py) */
extern const IID BS_IID_ICoreWebView2File;

#define WM_BS_CLOSE (WM_APP + 1)
static HWND g_hwnd;
static ICoreWebView2Controller *g_ctrl;
static ICoreWebView2 *g_view;
static wchar_t g_url[600];

static wchar_t *W(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc((size_t)n * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
static char *U(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = malloc((size_t)n);
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

/* ------------------------------------------------------------ obiectele COM de raspuns (handler-ele) */
typedef struct { void *vtbl; LONG refs; } handler;
static HRESULT STDMETHODCALLTYPE h_qi(void *self, REFIID riid, void **out) { (void)riid; *out = self; ((handler *)self)->refs++; return S_OK; }
static ULONG STDMETHODCALLTYPE h_addref(void *self) { return (ULONG)++((handler *)self)->refs; }
static ULONG STDMETHODCALLTYPE h_release(void *self) { return (ULONG)--((handler *)self)->refs; }

static HRESULT STDMETHODCALLTYPE on_message(void *self, ICoreWebView2 *sender, ICoreWebView2WebMessageReceivedEventArgs *args) {
    (void)self; (void)sender;
    LPWSTR msg = NULL;
    if (FAILED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(args, &msg)) || !msg) return S_OK;
    int files = !wcscmp(msg, L"FilesDropped");
    CoTaskMemFree(msg);
    if (!files) return S_OK;
    ICoreWebView2WebMessageReceivedEventArgs2 *a2 = NULL;
    if (FAILED(ICoreWebView2WebMessageReceivedEventArgs_QueryInterface(args, &BS_IID_ICoreWebView2WebMessageReceivedEventArgs2, (void **)&a2)) || !a2) return S_OK;
    ICoreWebView2ObjectCollectionView *col = NULL;
    if (SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs2_get_AdditionalObjects(a2, &col)) && col) {
        UINT32 n = 0;
        ICoreWebView2ObjectCollectionView_get_Count(col, &n);
        for (UINT32 i = 0; i < n; i++) {
            IUnknown *o = NULL; ICoreWebView2File *f = NULL; LPWSTR path = NULL;
            if (FAILED(ICoreWebView2ObjectCollectionView_GetValueAtIndex(col, i, &o)) || !o) continue;
            if (SUCCEEDED(IUnknown_QueryInterface(o, &BS_IID_ICoreWebView2File, (void **)&f)) && f) {
                if (SUCCEEDED(ICoreWebView2File_get_Path(f, &path)) && path) { char *u = U(path); if (u) { api_dropped_add(u); free(u); } CoTaskMemFree(path); }
                ICoreWebView2File_Release(f);
            }
            IUnknown_Release(o);
        }
        ICoreWebView2ObjectCollectionView_Release(col);
    }
    ICoreWebView2WebMessageReceivedEventArgs2_Release(a2);
    return S_OK;
}
static struct { HRESULT(STDMETHODCALLTYPE *qi)(void *, REFIID, void **); ULONG(STDMETHODCALLTYPE *ar)(void *); ULONG(STDMETHODCALLTYPE *rl)(void *);
                HRESULT(STDMETHODCALLTYPE *inv)(void *, ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *); } msg_vtbl = {h_qi, h_addref, h_release, on_message};
static handler msg_handler = {&msg_vtbl, 1};

static void fit(void) {
    if (!g_ctrl) return;
    RECT r; GetClientRect(g_hwnd, &r);
    ICoreWebView2Controller_put_Bounds(g_ctrl, r);
}
static HRESULT STDMETHODCALLTYPE on_controller(void *self, HRESULT err, ICoreWebView2Controller *ctrl) {
    (void)self;
    if (FAILED(err) || !ctrl) { MessageBoxW(g_hwnd, L"WebView2 nu a putut porni. Instalați Microsoft Edge WebView2 Runtime.", L"BitShrink", MB_ICONERROR); PostQuitMessage(1); return S_OK; }
    g_ctrl = ctrl;
    ICoreWebView2Controller_AddRef(ctrl);
    ICoreWebView2Controller_get_CoreWebView2(ctrl, &g_view);
    EventRegistrationToken tok;
    ICoreWebView2_add_WebMessageReceived(g_view, (ICoreWebView2WebMessageReceivedEventHandler *)&msg_handler, &tok);
    fit();
    ICoreWebView2_Navigate(g_view, g_url);
    return S_OK;
}
static struct { HRESULT(STDMETHODCALLTYPE *qi)(void *, REFIID, void **); ULONG(STDMETHODCALLTYPE *ar)(void *); ULONG(STDMETHODCALLTYPE *rl)(void *);
                HRESULT(STDMETHODCALLTYPE *inv)(void *, HRESULT, ICoreWebView2Controller *); } ctrl_vtbl = {h_qi, h_addref, h_release, on_controller};
static handler ctrl_handler = {&ctrl_vtbl, 1};
static HRESULT STDMETHODCALLTYPE on_env(void *self, HRESULT err, ICoreWebView2Environment *env) {
    (void)self;
    if (FAILED(err) || !env) { MessageBoxW(g_hwnd, L"Lipsește Microsoft Edge WebView2 Runtime (se instalează gratuit de la Microsoft).", L"BitShrink", MB_ICONERROR); PostQuitMessage(1); return S_OK; }
    ICoreWebView2Environment_CreateCoreWebView2Controller(env, g_hwnd, (ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *)&ctrl_handler);
    return S_OK;
}
static struct { HRESULT(STDMETHODCALLTYPE *qi)(void *, REFIID, void **); ULONG(STDMETHODCALLTYPE *ar)(void *); ULONG(STDMETHODCALLTYPE *rl)(void *);
                HRESULT(STDMETHODCALLTYPE *inv)(void *, HRESULT, ICoreWebView2Environment *); } env_vtbl = {h_qi, h_addref, h_release, on_env};
static handler env_handler = {&env_vtbl, 1};

/* ------------------------------------------------------------ fereastra */
static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_SIZE: fit(); return 0;
        case WM_GETMINMAXINFO: { MINMAXINFO *mm = (MINMAXINFO *)l; mm->ptMinTrackSize.x = 600; mm->ptMinTrackSize.y = 300; return 0; }
        case WM_BS_CLOSE: exit(g_win_exit_code);
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void win_close_all(void) { if (g_hwnd) PostMessageW(g_hwnd, WM_BS_CLOSE, 0, 0); else exit(g_win_exit_code); }

int win_run(const win_app *spec, const char *const *paths, int n) {
    char url[512];
    int small = n > 0 && spec->start_quick && spec->start_quick(paths, n, url, sizeof(url)) == 0;
    wchar_t *wu = W(small ? url : spec->main_url);
    if (!wu) return 1;
    wcsncpy(g_url, wu, 599); free(wu);
    SetProcessDPIAware();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc = {sizeof(wc)};
    wc.lpfnWndProc = wndproc; wc.hInstance = inst; wc.lpszClassName = L"BitShrinkWindow";
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);
    int w = small ? 480 : 1240, ht = small ? 320 : 820;
    DWORD style = small ? (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU) : WS_OVERLAPPEDWINDOW;
    g_hwnd = CreateWindowExW(small ? WS_EX_TOPMOST : 0, L"BitShrinkWindow", L"BitShrink", style,
                             (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - ht) / 2, w, ht, NULL, NULL, inst, NULL);
    if (!g_hwnd) return 1;
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    wchar_t data[MAX_PATH + 64] = L"";
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, data))) wcscat(data, L"\\BitShrink\\WebView2");
    if (FAILED(CreateCoreWebView2EnvironmentWithOptions(NULL, data[0] ? data : NULL, NULL,
                                                         (ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *)&env_handler))) {
        MessageBoxW(g_hwnd, L"Lipsește Microsoft Edge WebView2 Runtime (se instalează gratuit de la Microsoft).", L"BitShrink", MB_ICONERROR);
        DestroyWindow(g_hwnd);
        return 1;
    }
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
