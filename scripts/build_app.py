#!/usr/bin/env python3
"""Compileaza aplicatia BitShrink in C pentru sistemul CURENT (unealta de constructie; aplicatia nu foloseste Python).

    macOS    dist/BitShrink.app        binar universal (arm64 + x86_64), Cocoa + WKWebView
    Windows  dist/BitShrink/BitShrink.exe   + WebView2Loader.dll (din pachetul NuGet Microsoft.Web.WebView2)
    Linux    dist/BitShrink/bitshrink  GTK 3 + WebKitGTK

    python scripts/build_app.py [--fara-fereastra]     --fara-fereastra: doar serverul + browserul (orice sistem)
    python scripts/build_app.py --windows              BitShrink.exe si de pe macOS/Linux (cu MinGW-w64:
                                                       brew install mingw-w64 / apt install mingw-w64)
"""
import os
import platform
import plistlib
import shutil
import subprocess
import sys
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD, DIST = os.path.join(ROOT, "build", "c"), os.path.join(ROOT, "dist")
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import embed_static  # noqa: E402
import make_icons  # noqa: E402

LIB = ["bs_crypto.c", "bs_json.c", "bs_registry.c", "bs_archive.c", "bs_fs.c", "bs_advisor.c", "bs_quick.c", "bs_trace.c"]
APP = ["http.c", "api.c", "demo.c", "lab.c", "integrate.c", "main.c"]
WEBVIEW2 = "1.0.2903.40"                       # versiune fixa a pachetului NuGet (doar antete + biblioteca de incarcare)


def run(*cmd, **kw):
    print("$", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def version() -> str:
    for line in open(os.path.join(ROOT, "native", "lib", "bitshrink.h"), encoding="utf-8"):
        if line.startswith("#define BS_VERSION"):
            return line.split('"')[1]
    return "0.0.0"


def sources(window: str) -> list[str]:
    os.makedirs(BUILD, exist_ok=True)
    embed_static.main(os.path.join(BUILD, "static_data.c"))
    return ([os.path.join(ROOT, "native", "bitshrink_core.c")] + [os.path.join(ROOT, "native", "lib", f) for f in LIB] +
            [os.path.join(ROOT, "native", "app", f) for f in APP] + [os.path.join(ROOT, "native", "app", window),
                                                                      os.path.join(BUILD, "static_data.c")])


def flags() -> list[str]:
    return ["-std=c99", "-O2", "-Wall", "-Wno-unused-function", "-Wno-unused-parameter", "-Wno-sign-compare",
            "-ffunction-sections", "-fdata-sections",          # cu dead_strip / gc-sections: fara cod nefolosit
            "-I" + os.path.join(ROOT, "native", "lib"), "-I" + os.path.join(ROOT, "native", "app")]


def build_mac(headless: bool) -> str:
    icons = make_icons.build(os.path.join(ROOT, "build", "icons"))
    exe = os.path.join(BUILD, "BitShrink")
    win = "win_none.c" if headless else "win_mac.c"
    run("clang", *flags(), "-D_DARWIN_C_SOURCE", "-arch", "arm64", "-arch", "x86_64", "-mmacosx-version-min=11.0", "-pthread",
        "-Wl,-dead_strip", "-o", exe, *sources(win), *([] if headless else ["-framework", "Cocoa", "-framework", "WebKit"]), "-lm")
    run("strip", "-x", exe)                                   # fara simbolurile de depanare
    app = os.path.join(DIST, "BitShrink.app")
    shutil.rmtree(app, ignore_errors=True)
    os.makedirs(os.path.join(app, "Contents", "MacOS"))
    os.makedirs(os.path.join(app, "Contents", "Resources"))
    shutil.copy(exe, os.path.join(app, "Contents", "MacOS", "BitShrink"))
    shutil.copy(icons["icns"], os.path.join(app, "Contents", "Resources", "BitShrink.icns"))
    plist = {
        "CFBundleName": "BitShrink", "CFBundleDisplayName": "BitShrink", "CFBundleExecutable": "BitShrink",
        "CFBundleIdentifier": "md.utm.bitshrink", "CFBundleIconFile": "BitShrink", "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": version(), "CFBundleVersion": version(), "LSMinimumSystemVersion": "11.0",
        "NSHighResolutionCapable": True, "LSApplicationCategoryType": "public.app-category.utilities",
        "NSHumanReadableCopyright": "Avram Alexandru, Bulai Constantin, Ivasenco Alex - UTM",
        "NSAppTransportSecurity": {"NSAllowsLocalNetworking": True},
        "CFBundleDocumentTypes": [
            {"CFBundleTypeName": "Arhiva BitShrink", "CFBundleTypeRole": "Editor", "LSHandlerRank": "Owner",
             "LSItemContentTypes": ["md.utm.bitshrink.arhiva"], "CFBundleTypeIconFile": "BitShrink"},
            {"CFBundleTypeName": "Orice fisier sau folder", "CFBundleTypeRole": "Editor", "LSHandlerRank": "Alternate",
             "LSItemContentTypes": ["public.data", "public.folder"]}],
        "UTExportedTypeDeclarations": [
            {"UTTypeIdentifier": "md.utm.bitshrink.arhiva", "UTTypeDescription": "Arhiva BitShrink",
             "UTTypeConformsTo": ["public.data"], "UTTypeIconFile": "BitShrink",
             "UTTypeTagSpecification": {"public.filename-extension": ["bshk"]}}],
    }
    with open(os.path.join(app, "Contents", "Info.plist"), "wb") as fh:
        plistlib.dump(plist, fh)
    run("codesign", "--force", "--sign", "-", app)          # semnatura ad-hoc (cerinta Apple Silicon)
    return app


def webview2_sdk() -> str:
    d = os.path.join(ROOT, "build", "webview2")
    if not os.path.isdir(d):
        pkg = os.path.join(ROOT, "build", "webview2.zip")
        url = f"https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/{WEBVIEW2}"
        print("Descarc antetele WebView2:", url)
        urllib.request.urlretrieve(url, pkg)
        with zipfile.ZipFile(pkg) as z:
            z.extractall(d)
    return d


def webview2_iids(sdk: str) -> str:
    """Constantele IID pentru C, extrase din MIDL_INTERFACE("...") din WebView2.h (antetul nu le defineste pentru C)."""
    import re
    head = open(os.path.join(sdk, "build", "native", "include", "WebView2.h"), encoding="utf-8", errors="replace").read()
    out = ['#include <windows.h>']
    for name in ("ICoreWebView2WebMessageReceivedEventArgs2", "ICoreWebView2File"):
        m = re.search(r'MIDL_INTERFACE\("([0-9a-fA-F-]{36})"\)\s*' + name + r'\b', head)
        if not m:
            raise SystemExit(f"Nu gasesc {name} in WebView2.h")
        g = m.group(1).split("-")
        b = g[3] + g[4]
        out.append(f"const IID BS_IID_{name} = {{0x{g[0]}, 0x{g[1]}, 0x{g[2]}, {{" +
                   ", ".join("0x" + b[i:i + 2] for i in range(0, 16, 2)) + "}};")
    path = os.path.join(BUILD, "webview2_iids.c")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(out) + "\n")
    return path


def build_windows(headless: bool) -> str:
    out = os.path.join(DIST, "BitShrink")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    icons = make_icons.build(os.path.join(ROOT, "build", "icons"))
    rc = os.path.join(BUILD, "app.rc")
    os.makedirs(BUILD, exist_ok=True)
    with open(rc, "w", encoding="utf-8") as fh:
        fh.write(f'1 ICON "{icons["ico"].replace(os.sep, "/")}"\n')
    exe = os.path.join(out, "BitShrink.exe")
    win = "win_none.c" if headless else "win_win.c"
    cross = platform.system() != "Windows"                     # de pe macOS/Linux: MinGW-w64, Windows x64
    cc = "x86_64-w64-mingw32-gcc" if cross else os.environ.get("CC", "gcc")
    if cross and not shutil.which(cc):
        raise SystemExit("Lipseste x86_64-w64-mingw32-gcc: brew install mingw-w64 (macOS) / apt install mingw-w64 (Linux)")
    res = os.path.join(BUILD, "app_rc.o")
    run("x86_64-w64-mingw32-windres" if cross else "windres", rc, "-O", "coff", "-o", res)
    extra = []
    if not headless:
        sdk = webview2_sdk()
        arch = "x64" if cross or platform.machine().lower() in ("amd64", "x86_64") else "arm64"
        extra = ["-I" + os.path.join(sdk, "build", "native", "include"), webview2_iids(sdk),
                 os.path.join(sdk, "build", "native", arch, "WebView2Loader.dll.lib")]
        shutil.copy(os.path.join(sdk, "build", "native", arch, "WebView2Loader.dll"), out)
    run(cc, *flags(), "-D_WIN32_WINNT=0x0A00", "-mwindows", "-s", "-Wl,--gc-sections",
        "-o", exe, *sources(win), res, *extra, "-lws2_32", "-lbcrypt", "-lshell32", "-lole32", "-luuid", "-ladvapi32",
        "-lshlwapi", "-lcomdlg32", "-lm", "-static")
    return out


def build_linux(headless: bool) -> str:
    out = os.path.join(DIST, "BitShrink")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    icons = make_icons.build(os.path.join(ROOT, "build", "icons"))
    shutil.copy(icons["png"], os.path.join(out, "bitshrink.png"))
    pkg = []
    if not headless:
        for wk in ("webkit2gtk-4.1", "webkit2gtk-4.0"):
            if subprocess.run(["pkg-config", "--exists", wk]).returncode == 0:
                pkg = subprocess.run(["pkg-config", "--cflags", "--libs", "gtk+-3.0", wk], capture_output=True, text=True,
                                     check=True).stdout.split()
                break
        else:
            raise SystemExit("Lipsesc gtk3 / webkit2gtk (pachetele de dezvoltare): sudo apt install libwebkit2gtk-4.1-dev")
    win = "win_none.c" if headless else "win_gtk.c"
    run(os.environ.get("CC", "gcc"), *flags(), "-D_GNU_SOURCE", "-pthread", "-s", "-Wl,--gc-sections", "-o", os.path.join(out, "bitshrink"),
        *sources(win), *pkg, "-lm")
    return out


def main() -> None:
    headless = "--fara-fereastra" in sys.argv
    system = platform.system()
    if "--windows" in sys.argv:
        path = build_windows(headless)
    else:
        path = build_mac(headless) if system == "Darwin" else build_windows(headless) if system == "Windows" \
            else build_linux(headless)
    print("Gata:", path)


if __name__ == "__main__":
    main()
