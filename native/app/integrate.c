/* Integrarea cu sistemul (ca bitshrink/integrate.py): la clic dreapta, „Comprimă cu BitShrink” pe orice fisier
 * sau folder si „Dezarhivează cu BitShrink” pe arhivele .bshk; deschiderea arhivelor cu dublu-clic.
 *   macOS:   doua Quick Actions (fluxuri Automator) in ~/Library/Services: Finder → clic dreapta → Quick Actions.
 *   Windows: doua comenzi in meniul Explorer (HKCU\Software\Classes), plus asocierea .bshk si „Trimite către →
 *            BitShrink (o singură arhivă)”: Explorer porneste meniul de clic dreapta cate o data pentru fiecare
 *            fisier, iar „Trimite către” da toate fisierele selectate aceluiasi proces (o singura arhiva, ca .zip).
 *   Linux:   aplicatia .desktop, tipul MIME si doua scripturi pentru Files/Nemo.
 * Totul doar in profilul utilizatorului curent, fara drepturi de administrator; „--dezintegreaza” scoate tot.
 * Comanda inregistrata este chiar executabilul care ruleaza, cu --comprima / --dezarhiveaza. */
#include "app.h"
#include "bs_fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MENU "Comprimă cu BitShrink"
#define MENU_X "Dezarhivează cu BitShrink"
#define PROGID "BitShrink.Arhiva"
#define MIME "application/x-bitshrink"

const char *const APP_MAC_NOTE =
    "Pe macOS: clic dreapta pe un fișier sau folder în Finder → Quick Actions → „" MENU "”; "
    "pe o arhivă .bshk → „" MENU_X "”. Se pot și trage fișierele peste BitShrink.app sau peste iconița din Dock.";

#if defined(_WIN32)
/* ================================================================ Windows */
#include <windows.h>
#include <shlobj.h>
static wchar_t *W(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc((size_t)n * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
static int put(const char *key, const char *name, const char *value) {
    wchar_t *k = W(key), *n = name ? W(name) : NULL, *v = W(value);
    HKEY h;
    int ok = k && v && RegCreateKeyExW(HKEY_CURRENT_USER, k, 0, NULL, 0, KEY_WRITE, NULL, &h, NULL) == ERROR_SUCCESS;
    if (ok) { ok = RegSetValueExW(h, n, 0, REG_SZ, (const BYTE *)v, (DWORD)((wcslen(v) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS; RegCloseKey(h); }
    free(k); free(n); free(v);
    return ok ? 0 : -1;
}
static void del_tree(const char *key) { wchar_t *k = W(key); if (k) { RegDeleteTreeW(HKEY_CURRENT_USER, k); RegDeleteKeyW(HKEY_CURRENT_USER, k); } free(k); }
/* o comanda de meniu: cheia\(implicit) = titlul, \Icon, \command = "exe" --actiune "%1" */
static int verb(const char *key, const char *title, const char *exe, const char *flag) {
    char sub[512], run[4300];
    snprintf(run, sizeof(run), "\"%s\" %s \"%%1\"", exe, flag);
    snprintf(sub, sizeof(sub), "%s\\command", key);
    return put(key, NULL, title) | put(key, "MUIVerb", title) | put(key, "Icon", exe) | put(sub, NULL, run);
}
#define SENDTO_NAME L"BitShrink (o singură arhivă).lnk"
/* scurtatura din „Trimite către” (SendTo): toate fisierele selectate ajung ca argumente la acelasi proces */
static int sendto_path(wchar_t *out, size_t cap) {
    PWSTR dir = NULL;
    if (SHGetKnownFolderPath(&FOLDERID_SendTo, 0, NULL, &dir) != S_OK) return -1;
    int ok = _snwprintf(out, cap, L"%ls\\%ls", dir, SENDTO_NAME) > 0;
    CoTaskMemFree(dir);
    return ok ? 0 : -1;
}
static int sendto_link(const char *exe) {
    wchar_t lnk[MAX_PATH * 2], *wexe = W(exe);
    if (!wexe || sendto_path(lnk, sizeof(lnk) / sizeof(lnk[0]))) { free(wexe); return -1; }
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL; int ok = 0;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) {
        sl->lpVtbl->SetPath(sl, wexe);
        sl->lpVtbl->SetArguments(sl, L"--comprima");
        sl->lpVtbl->SetIconLocation(sl, wexe, 0);
        sl->lpVtbl->SetDescription(sl, L"Comprimă toate fișierele selectate într-o singură arhivă BitShrink");
        if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
            ok = SUCCEEDED(pf->lpVtbl->Save(pf, lnk, TRUE));
            pf->lpVtbl->Release(pf);
        }
        sl->lpVtbl->Release(sl);
    }
    if (init == S_OK || init == S_FALSE) CoUninitialize();
    free(wexe);
    return ok ? 0 : -1;
}
static void sendto_remove(void) {
    wchar_t lnk[MAX_PATH * 2];
    if (!sendto_path(lnk, sizeof(lnk) / sizeof(lnk[0]))) DeleteFileW(lnk);
}
#define K_FILE "Software\\Classes\\*\\shell\\BitShrink"
#define K_DIR "Software\\Classes\\Directory\\shell\\BitShrink"
#define K_BSHK "Software\\Classes\\SystemFileAssociations\\.bshk\\shell\\BitShrink.Dezarhiveaza"   /* si cand .bshk are alt program implicit */
#define K_PROG "Software\\Classes\\" PROGID
#define K_EXT "Software\\Classes\\.bshk"
int app_integrate(int on, char *msg, size_t cap) {
    char exe[4096], sub[512], run[4300];
    app_exe_path(exe, sizeof(exe));
    if (on) {
        int bad = 0;
        bad |= verb(K_FILE, MENU, exe, "--comprima");
        bad |= verb(K_DIR, MENU, exe, "--comprima");
        bad |= verb(K_BSHK, MENU_X, exe, "--dezarhiveaza");
        bad |= put(K_PROG, NULL, "Arhivă BitShrink");
        snprintf(sub, sizeof(sub), "%s\\DefaultIcon", K_PROG); bad |= put(sub, NULL, exe);
        snprintf(run, sizeof(run), "\"%s\" --dezarhiveaza \"%%1\"", exe);                      /* dublu-clic: dezarhiveaza */
        snprintf(sub, sizeof(sub), "%s\\shell\\open\\command", K_PROG); bad |= put(sub, NULL, run);
        bad |= put(K_EXT, NULL, PROGID);
        bad |= sendto_link(exe);
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
        if (bad) { snprintf(msg, cap, "Nu am putut scrie în registrul utilizatorului."); return -1; }
        snprintf(msg, cap, "Gata. Clic dreapta pe orice fișier sau folder → „" MENU "”; pe o arhivă .bshk → „" MENU_X "” "
                           "(pe Windows 11: „Show more options”). Mai multe fișiere într-o singură arhivă: selectați-le, clic dreapta → "
                           "„Trimite către” → „BitShrink (o singură arhivă)”. Arhivele .bshk se dezarhivează și cu dublu-clic.");
        return 0;
    }
    wchar_t buf[256]; DWORD sz = sizeof(buf); wchar_t *k = W(K_EXT);
    int ours = k && RegGetValueW(HKEY_CURRENT_USER, k, NULL, RRF_RT_REG_SZ, NULL, buf, &sz) == ERROR_SUCCESS && !wcscmp(buf, L"" PROGID);
    free(k);
    del_tree(K_FILE); del_tree(K_DIR); del_tree(K_BSHK); del_tree(K_PROG);
    if (ours) del_tree(K_EXT);
    sendto_remove();
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    snprintf(msg, cap, "Am scos BitShrink din meniul de clic dreapta.");
    return 0;
}
int app_shell_menu_supported(void) { return 1; }

#else
/* ================================================================ macOS si Linux: utilitare POSIX */
#include <sys/stat.h>
#include <unistd.h>
static void mkpath(const char *p) {
    char tmp[4096]; snprintf(tmp, sizeof(tmp), "%s", p);
    for (char *s = tmp + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(tmp, 0755); *s = '/'; }
    mkdir(tmp, 0755);
}
static int write_text(const char *path, const char *text, int exec) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    int ok = fputs(text, f) >= 0;
    if (fclose(f)) ok = 0;
    if (exec) chmod(path, 0755);
    return ok ? 0 : -1;
}
static void try_run(const char *cmd) { if (system(cmd)) { /* unealta lipseste: nu e o eroare */ } }
/* 'text' pentru shell: ' devine '\'' */
static void shq(const char *in, char *out, size_t cap) {
    size_t k = 0;
    if (k + 1 < cap) out[k++] = '\'';
    for (; *in && k + 5 < cap; in++) {
        if (*in == '\'') { memcpy(out + k, "'\\''", 4); k += 4; } else out[k++] = *in;
    }
    if (k + 1 < cap) out[k++] = '\'';
    out[k] = 0;
}

#if defined(__APPLE__)
/* ================================================================ macOS: Quick Actions in Finder
 * Un flux Automator „Quick Action” = pachet .workflow in ~/Library/Services cu Contents/Info.plist (NSServices:
 * titlul, tipurile de fisiere, contextul Finder) si Contents/document.wflow (o actiune „Run Shell Script” care
 * primeste caile ca argumente). Scriptul porneste BitShrink.app cu „open -n … --args --comprima <cai>”. */
#define APP_ID "md.utm.bitshrink"
#define FINDER "/System/Library/CoreServices/Finder.app"
static void xml_esc(const char *in, bs_buf *b) {
    for (; *in; in++) {
        if (*in == '&') bs_buf_printf(b, "&amp;"); else if (*in == '<') bs_buf_printf(b, "&lt;");
        else if (*in == '>') bs_buf_printf(b, "&gt;"); else bs_buf_putc(b, *in);
    }
}
static void services_dir(char *out, size_t cap) { snprintf(out, cap, "%s/Library/Services", bs_home()); }
static void workflow_path(const char *title, char *out, size_t cap) { char d[2048]; services_dir(d, sizeof(d)); snprintf(out, cap, "%s/%s.workflow", d, title); }
/* comanda rulata de Quick Action, pentru executabilul curent (din BitShrink.app sau binar simplu) */
static void action_script(const char *exe, const char *flag, char *out, size_t cap) {
    char app[4096], q[8300];
    snprintf(app, sizeof(app), "%s", exe);
    char *m = strstr(app, ".app/Contents/MacOS/");
    if (m) {
        m[4] = 0;
        shq(app, q, sizeof(q));
        snprintf(out, cap,
                 "# BitShrink: %s (generat de „BitShrink --integreaza”)\n"
                 "A=%s\n"
                 "if [ -d \"$A\" ]; then exec /usr/bin/open -n -a \"$A\" --args %s \"$@\"; fi\n"
                 "exec /usr/bin/open -n -b " APP_ID " --args %s \"$@\"\n", flag, q, flag, flag);
    } else {
        shq(exe, q, sizeof(q));
        snprintf(out, cap, "# BitShrink: %s (generat de „BitShrink --integreaza”)\n"
                           "/usr/bin/nohup %s %s \"$@\" >/dev/null 2>&1 &\n", flag, q, flag);
    }
}
static const char *const WFLOW_A =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n<dict>\n"
    "\t<key>AMApplicationBuild</key><string>523</string>\n"
    "\t<key>AMApplicationVersion</key><string>2.10</string>\n"
    "\t<key>AMDocumentVersion</key><string>2</string>\n"
    "\t<key>actions</key>\n\t<array>\n\t\t<dict>\n\t\t\t<key>action</key>\n\t\t\t<dict>\n"
    "\t\t\t\t<key>AMAccepts</key><dict><key>Container</key><string>List</string><key>Optional</key><true/>"
    "<key>Types</key><array><string>com.apple.cocoa.string</string></array></dict>\n"
    "\t\t\t\t<key>AMActionVersion</key><string>2.0.3</string>\n"
    "\t\t\t\t<key>AMApplication</key><array><string>Automator</string></array>\n"
    "\t\t\t\t<key>AMParameterProperties</key><dict><key>COMMAND_STRING</key><dict/><key>CheckedForUserDefaultShell</key><dict/>"
    "<key>inputMethod</key><dict/><key>shell</key><dict/><key>source</key><dict/></dict>\n"
    "\t\t\t\t<key>AMProvides</key><dict><key>Container</key><string>List</string><key>Types</key><array><string>com.apple.cocoa.string</string></array></dict>\n"
    "\t\t\t\t<key>ActionBundlePath</key><string>/System/Library/Automator/Run Shell Script.action</string>\n"
    "\t\t\t\t<key>ActionName</key><string>Run Shell Script</string>\n"
    "\t\t\t\t<key>ActionParameters</key>\n\t\t\t\t<dict>\n\t\t\t\t\t<key>COMMAND_STRING</key>\n\t\t\t\t\t<string>";
static const char *const WFLOW_B =
    "</string>\n"
    "\t\t\t\t\t<key>CheckedForUserDefaultShell</key><true/>\n"
    "\t\t\t\t\t<key>inputMethod</key><integer>1</integer>\n"          /* 1 = intrarea ca argumente ("$@") */
    "\t\t\t\t\t<key>shell</key><string>/bin/bash</string>\n"
    "\t\t\t\t\t<key>source</key><string></string>\n"
    "\t\t\t\t</dict>\n"
    "\t\t\t\t<key>BundleIdentifier</key><string>com.apple.RunShellScript</string>\n"
    "\t\t\t\t<key>CFBundleVersion</key><string>2.0.3</string>\n"
    "\t\t\t\t<key>CanShowSelectedItemsWhenRun</key><false/>\n"
    "\t\t\t\t<key>CanShowWhenRun</key><true/>\n"
    "\t\t\t\t<key>Category</key><array><string>AMCategoryUtilities</string></array>\n"
    "\t\t\t\t<key>Class Name</key><string>RunShellScriptAction</string>\n"
    "\t\t\t\t<key>InputUUID</key><string>%s-0001</string>\n"
    "\t\t\t\t<key>Keywords</key><array><string>Shell</string><string>Script</string><string>Command</string><string>Run</string><string>Unix</string></array>\n"
    "\t\t\t\t<key>OutputUUID</key><string>%s-0002</string>\n"
    "\t\t\t\t<key>UUID</key><string>%s-0003</string>\n"
    "\t\t\t\t<key>UnlocalizedApplications</key><array><string>Automator</string></array>\n"
    "\t\t\t\t<key>arguments</key>\n\t\t\t\t<dict>\n"
    "\t\t\t\t\t<key>0</key><dict><key>default value</key><integer>0</integer><key>name</key><string>inputMethod</string><key>required</key><string>0</string><key>type</key><string>0</string><key>uuid</key><string>0</string></dict>\n"
    "\t\t\t\t\t<key>1</key><dict><key>default value</key><false/><key>name</key><string>CheckedForUserDefaultShell</string><key>required</key><string>0</string><key>type</key><string>0</string><key>uuid</key><string>1</string></dict>\n"
    "\t\t\t\t\t<key>2</key><dict><key>default value</key><string></string><key>name</key><string>source</string><key>required</key><string>0</string><key>type</key><string>0</string><key>uuid</key><string>2</string></dict>\n"
    "\t\t\t\t\t<key>3</key><dict><key>default value</key><string></string><key>name</key><string>COMMAND_STRING</string><key>required</key><string>0</string><key>type</key><string>0</string><key>uuid</key><string>3</string></dict>\n"
    "\t\t\t\t\t<key>4</key><dict><key>default value</key><string>/bin/sh</string><key>name</key><string>shell</string><key>required</key><string>0</string><key>type</key><string>0</string><key>uuid</key><string>4</string></dict>\n"
    "\t\t\t\t</dict>\n"
    "\t\t\t\t<key>isViewVisible</key><integer>1</integer>\n"
    "\t\t\t\t<key>location</key><string>309.000000:316.000000</string>\n"
    "\t\t\t\t<key>nibPath</key><string>/System/Library/Automator/Run Shell Script.action/Contents/Resources/Base.lproj/main.nib</string>\n"
    "\t\t\t</dict>\n\t\t\t<key>isViewVisible</key><integer>1</integer>\n\t\t</dict>\n\t</array>\n"
    "\t<key>connectors</key><dict/>\n"
    "\t<key>workflowMetaData</key>\n\t<dict>\n"
    "\t\t<key>applicationBundleID</key><string>com.apple.finder</string>\n"
    "\t\t<key>applicationBundleIDsByPath</key><dict><key>" FINDER "</key><string>com.apple.finder</string></dict>\n"
    "\t\t<key>applicationPath</key><string>" FINDER "</string>\n"
    "\t\t<key>applicationPaths</key><array><string>" FINDER "</string></array>\n"
    "\t\t<key>inputTypeIdentifier</key><string>com.apple.Automator.fileSystemObject</string>\n"
    "\t\t<key>outputTypeIdentifier</key><string>com.apple.Automator.nothing</string>\n"
    "\t\t<key>presentationMode</key><integer>15</integer>\n"
    "\t\t<key>processesInput</key><false/>\n"
    "\t\t<key>serviceApplicationBundleID</key><string>com.apple.finder</string>\n"
    "\t\t<key>serviceApplicationPath</key><string>" FINDER "</string>\n"
    "\t\t<key>serviceInputTypeIdentifier</key><string>com.apple.Automator.fileSystemObject</string>\n"
    "\t\t<key>serviceOutputTypeIdentifier</key><string>com.apple.Automator.nothing</string>\n"
    "\t\t<key>serviceProcessesInput</key><false/>\n"
    "\t\t<key>systemImageName</key><string>%s</string>\n"
    "\t\t<key>useAutomaticInputType</key><false/>\n"
    "\t\t<key>workflowTypeIdentifier</key><string>com.apple.Automator.servicesMenu</string>\n"
    "\t</dict>\n</dict>\n</plist>\n";
static const char *const INFO_FMT =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n<dict>\n"
    "\t<key>CFBundleName</key><string>%s</string>\n"
    "\t<key>NSServices</key>\n\t<array>\n\t\t<dict>\n"
    "\t\t\t<key>NSBackgroundColorName</key><string>background</string>\n"
    "\t\t\t<key>NSIconName</key><string>%s</string>\n"
    "\t\t\t<key>NSMenuItem</key><dict><key>default</key><string>%s</string></dict>\n"
    "\t\t\t<key>NSMessage</key><string>runWorkflowAsService</string>\n"
    "\t\t\t<key>NSRequiredContext</key><dict><key>NSApplicationIdentifier</key><string>com.apple.finder</string></dict>\n"
    "\t\t\t<key>NSSendFileTypes</key><array><string>%s</string></array>\n"
    "\t\t</dict>\n\t</array>\n</dict>\n</plist>\n";
static int write_workflow(const char *title, const char *exe, const char *flag, const char *uti, const char *icon, const char *uuid) {
    char base[4200], p[4300], script[9000];
    workflow_path(title, base, sizeof(base));
    snprintf(p, sizeof(p), "%s/Contents", base);
    mkpath(p);
    action_script(exe, flag, script, sizeof(script));
    bs_buf doc = {0};
    bs_buf_printf(&doc, "%s", WFLOW_A);
    xml_esc(script, &doc);
    bs_buf_printf(&doc, WFLOW_B, uuid, uuid, uuid, icon);
    bs_buf_putc(&doc, 0);
    snprintf(p, sizeof(p), "%s/Contents/document.wflow", base);
    int bad = write_text(p, (const char *)doc.p, 0);
    bs_buf_free(&doc);
    char info[2048];
    snprintf(info, sizeof(info), INFO_FMT, title, icon, title, uti);
    snprintf(p, sizeof(p), "%s/Contents/Info.plist", base);
    return bad | write_text(p, info, 0);
}
static void remove_workflow(const char *title) {
    char base[4200], p[4300];
    workflow_path(title, base, sizeof(base));
    const char *files[] = {"Contents/document.wflow", "Contents/Info.plist", "Contents/QuickLook/Thumbnail.png", "Contents/QuickLook", "Contents/.DS_Store", "Contents", ".DS_Store"};
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) { snprintf(p, sizeof(p), "%s/%s", base, files[i]); if (remove(p)) rmdir(p); }
    rmdir(base);
}
static void refresh_services(const char *exe) {
    char app[4096], q[8300], cmd[8500];
    snprintf(app, sizeof(app), "%s", exe);
    char *m = strstr(app, ".app/Contents/MacOS/");
    if (m) {                                               /* tipul .bshk (UTI-ul aplicatiei) trebuie sa fie cunoscut */
        m[4] = 0; shq(app, q, sizeof(q));
        snprintf(cmd, sizeof(cmd), "/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f %s >/dev/null 2>&1", q);
        try_run(cmd);
    }
    try_run("/System/Library/CoreServices/pbs -update >/dev/null 2>&1");
}
int app_integrate(int on, char *msg, size_t cap) {
    char exe[4096], dir[2048];
    app_exe_path(exe, sizeof(exe));
    if (on) {
        services_dir(dir, sizeof(dir)); mkpath(dir);
        int bad = write_workflow(MENU, exe, "--comprima", "public.item", "NSTouchBarDownloadTemplate", "B5B11C30-6A1E-4C2B-9F3A-7C51D0A1C0DE")
                | write_workflow(MENU_X, exe, "--dezarhiveaza", "md.utm.bitshrink.arhiva", "NSTouchBarShareTemplate", "B5B11C30-6A1E-4C2B-9F3A-7C51D0A1D0DE");
        refresh_services(exe);
        if (bad) { snprintf(msg, cap, "Nu am putut scrie în %s.", dir); return -1; }
        snprintf(msg, cap, "Gata. În Finder: clic dreapta pe un fișier sau folder → Quick Actions → „" MENU "”; pe o arhivă .bshk → „" MENU_X "”. "
                           "Cu mai multe fișiere selectate iese o singură arhivă (ca la .zip). Dacă nu apar imediat, redeschideți Finder sau bifați-le în Setări sistem → Extensii → Finder.");
        return 0;
    }
    remove_workflow(MENU);
    remove_workflow(MENU_X);
    refresh_services(exe);
    snprintf(msg, cap, "Am scos acțiunile BitShrink din Finder.");
    return 0;
}
int app_shell_menu_supported(void) { return 1; }

#else
/* ================================================================ Linux */
static void data_dir(char *out, size_t cap) {
    const char *x = getenv("XDG_DATA_HOME");
    if (x && *x) snprintf(out, cap, "%s", x); else snprintf(out, cap, "%s/.local/share", bs_home());
}
int app_integrate(int on, char *msg, size_t cap) {
    char data[2048], exe[4096], q[8300], p[4200], dir[4200], txt[9000];
    data_dir(data, sizeof(data));
    app_exe_path(exe, sizeof(exe));
    shq(exe, q, sizeof(q));
    const char *fms[2] = {"nautilus", "nemo"};
    const char *titles[2] = {MENU, MENU_X}, *flags[2] = {"--comprima", "--dezarhiveaza"};
    if (on) {
        snprintf(dir, sizeof(dir), "%s/applications", data); mkpath(dir);
        snprintf(p, sizeof(p), "%s/bitshrink.desktop", dir);
        snprintf(txt, sizeof(txt), "[Desktop Entry]\nType=Application\nName=BitShrink\n"
                 "Comment=Comprimă și restaurează fișiere și foldere, fără pierderi\n"
                 "Exec=\"%s\" %%F\nTerminal=false\nCategories=Utility;Archiving;\nMimeType=" MIME ";\n"
                 "Actions=comprima;\n\n[Desktop Action comprima]\nName=" MENU "\nExec=\"%s\" --comprima %%F\n", exe, exe);
        if (write_text(p, txt, 0)) { snprintf(msg, cap, "Nu pot scrie %s", p); return -1; }
        snprintf(dir, sizeof(dir), "%s/mime/packages", data); mkpath(dir);
        snprintf(p, sizeof(p), "%s/bitshrink.xml", dir);
        write_text(p, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
                      "  <mime-type type=\"" MIME "\">\n    <comment>Arhivă BitShrink</comment>\n"
                      "    <magic priority=\"80\"><match type=\"string\" offset=\"0\" value=\"BSHK\"/></magic>\n"
                      "    <glob pattern=\"*.bshk\"/>\n  </mime-type>\n</mime-info>\n", 0);
        for (int i = 0; i < 2; i++) {
            snprintf(dir, sizeof(dir), "%s/%s", data, fms[i]);
            if (!bs_isdir(dir)) continue;
            snprintf(dir, sizeof(dir), "%s/%s/scripts", data, fms[i]); mkpath(dir);
            for (int k = 0; k < 2; k++) {
                snprintf(p, sizeof(p), "%s/%s", dir, titles[k]);
                snprintf(txt, sizeof(txt), "#!/bin/sh\nexec %s %s \"$@\"\n", q, flags[k]);
                write_text(p, txt, 1);
            }
        }
        snprintf(txt, sizeof(txt), "update-mime-database '%s/mime' >/dev/null 2>&1", data); try_run(txt);
        snprintf(txt, sizeof(txt), "update-desktop-database '%s/applications' >/dev/null 2>&1", data); try_run(txt);
        try_run("xdg-mime default bitshrink.desktop " MIME " >/dev/null 2>&1");
        snprintf(msg, cap, "Gata. Arhivele .bshk se deschid cu BitShrink; în Files/Nemo: clic dreapta → Scripts → „" MENU "” sau „" MENU_X "”.");
        return 0;
    }
    snprintf(p, sizeof(p), "%s/applications/bitshrink.desktop", data); remove(p);
    snprintf(p, sizeof(p), "%s/mime/packages/bitshrink.xml", data); remove(p);
    for (int i = 0; i < 2; i++) for (int k = 0; k < 2; k++) { snprintf(p, sizeof(p), "%s/%s/scripts/%s", data, fms[i], titles[k]); remove(p); }
    snprintf(txt, sizeof(txt), "update-mime-database '%s/mime' >/dev/null 2>&1", data); try_run(txt);
    snprintf(txt, sizeof(txt), "update-desktop-database '%s/applications' >/dev/null 2>&1", data); try_run(txt);
    snprintf(msg, cap, "Am scos BitShrink din meniurile sistemului.");
    return 0;
}
int app_shell_menu_supported(void) { return 1; }
#endif
#endif
