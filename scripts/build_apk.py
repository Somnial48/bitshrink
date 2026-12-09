#!/usr/bin/env python3
"""Construieste aplicatia Android (APK): aceeasi interfata si acelasi nucleu ca site-ul (libbitshrink in
WebAssembly), cu toate fisierele in APK; comprimarea ruleaza pe telefon, fara internet.

    python scripts/build_apk.py        ->  dist/BitShrink-<versiune>-android.apk

Fara Gradle: direct cu uneltele SDK (aapt2, d8, zipalign, apksigner) si un JDK. Fara Deflate/Huffman nici aici:
resursele si fisierele aplicatiei sunt STOCATE in APK (aapt2 --no-compress, ZIP_STORED), iar iconita e vectoriala
(XML, fara PNG). Semnarea: cheia de depanare Android (~/.android/debug.keystore) sau BITSHRINK_KEYSTORE /
BITSHRINK_KEY_ALIAS / BITSHRINK_KEY_PASS pentru o cheie proprie (publicare).

SDK-ul: ANDROID_HOME / ANDROID_SDK_ROOT sau ~/Library/Android/sdk (Android Studio). JDK 17: JAVA_HOME sau cel gasit.
"""
import glob
import os
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import build_app  # noqa: E402
import make_icons  # noqa: E402

BUILD, DIST = os.path.join(ROOT, "build", "apk"), os.path.join(ROOT, "dist")
VERSION = build_app.version()
SITE = os.path.join(ROOT, "website")


def run(*cmd, **kw):
    print("$", " ".join(os.path.basename(str(c)) if i == 0 else str(c) for i, c in enumerate(cmd))[:220], flush=True)
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def sdk() -> str:
    for d in (os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"),
              os.path.expanduser("~/Library/Android/sdk"), os.path.expanduser("~/Android/Sdk")):
        if d and os.path.isdir(os.path.join(d, "build-tools")):
            return d
    raise SystemExit("Lipseste SDK-ul Android: instalati Android Studio sau setati ANDROID_HOME.")


def latest(path: str) -> str:
    vs = sorted(os.listdir(path), key=lambda v: [int(x) if x.isdigit() else 0 for x in v.split("-")[-1].split(".")])
    if not vs:
        raise SystemExit(f"Lipseste {path}")
    return os.path.join(path, vs[-1])


def java_home() -> str:
    for d in (os.environ.get("JAVA_HOME"), "/opt/homebrew/opt/openjdk@17", "/usr/local/opt/openjdk@17",
              "/Applications/Android Studio.app/Contents/jbr/Contents/Home"):
        if d and os.path.exists(os.path.join(d, "bin", "javac")):
            return d
    javac = shutil.which("javac")
    if javac:
        return os.path.dirname(os.path.dirname(os.path.realpath(javac)))
    raise SystemExit("Lipseste un JDK (javac): brew install openjdk@17")


def _rr(x, y, w, h, r) -> str:
    """Dreptunghi cu colturi rotunjite, ca drum vectorial Android."""
    return (f"M{x + r:.2f},{y:.2f}h{w - 2 * r:.2f}a{r:.2f},{r:.2f} 0 0 1 {r:.2f},{r:.2f}v{h - 2 * r:.2f}"
            f"a{r:.2f},{r:.2f} 0 0 1 -{r:.2f},{r:.2f}h-{w - 2 * r:.2f}a{r:.2f},{r:.2f} 0 0 1 -{r:.2f},-{r:.2f}"
            f"v-{h - 2 * r:.2f}a{r:.2f},{r:.2f} 0 0 1 {r:.2f},-{r:.2f}z")


def resources(res: str) -> None:
    """Iconita adaptiva vectoriala (aceleasi culori si proportii ca make_icons.draw) si tema."""
    hexc = lambda c: "#%02X%02X%02X" % c                           # noqa: E731
    files = {
        "values/stiluri.xml": f'''<?xml version="1.0" encoding="utf-8"?>
<resources>
    <color name="fundal">#F6F5F1</color>
    <style name="Tema" parent="android:Theme.Material.Light.NoActionBar">
        <item name="android:windowBackground">@color/fundal</item>
        <item name="android:statusBarColor">{hexc(make_icons.BOTTOM)}</item>
        <item name="android:navigationBarColor">@color/fundal</item>
    </style>
</resources>
''',
        "mipmap-anydpi-v26/ic_launcher.xml": '''<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@drawable/ic_fundal" />
    <foreground android:drawable="@drawable/ic_fata" />
    <monochrome android:drawable="@drawable/ic_fata" />
</adaptive-icon>
''',
        "drawable/ic_fundal.xml": f'''<?xml version="1.0" encoding="utf-8"?>
<shape xmlns:android="http://schemas.android.com/apk/res/android" android:shape="rectangle">
    <gradient android:angle="270" android:startColor="{hexc(make_icons.TOP)}" android:endColor="{hexc(make_icons.BOTTOM)}" />
</shape>
''',
    }
    cell, gap = 5.4, 1.5                                          # 8 biti intra, 5, apoi 3 ies (ca iconita)
    rows = [(8, "#FFFFFF", 1.0), (5, "#FFFFFF", 0.92), (3, hexc(make_icons.MINT), 1.0)]
    total = 3 * cell + 2 * cell * 0.62
    y, paths = 54 - total / 2, []
    for count, color, alpha in rows:
        w = count * cell + (count - 1) * gap
        x = 54 - w / 2
        d = "".join(_rr(x + k * (cell + gap), y, cell, cell, cell * 0.22) for k in range(count))
        paths.append(f'    <path android:fillColor="{color}" android:fillAlpha="{alpha}" android:pathData="{d}" />')
        y += cell * 1.62
    files["drawable/ic_fata.xml"] = ('<?xml version="1.0" encoding="utf-8"?>\n'
                                     '<vector xmlns:android="http://schemas.android.com/apk/res/android"\n'
                                     '    android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">\n'
                                     + "\n".join(paths) + "\n</vector>\n")
    for rel, text in files.items():
        p = os.path.join(res, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8") as fh:
            fh.write(text)


def main() -> str:
    if not os.path.exists(os.path.join(SITE, "aplicatie", "bitshrink-wasm.wasm")):
        run(sys.executable, os.path.join(ROOT, "scripts", "build_web.py"))          # aplicatia WebAssembly
    S = sdk()
    bt, plat = latest(os.path.join(S, "build-tools")), None
    for v in ("android-34", "android-35", "android-36"):
        if os.path.exists(os.path.join(S, "platforms", v, "android.jar")):
            plat = os.path.join(S, "platforms", v, "android.jar")
            break
    if not plat:
        raise SystemExit("Lipseste platforma Android 34+ (sdkmanager \"platforms;android-34\")")
    jh = java_home()
    env = {**os.environ, "JAVA_HOME": jh, "PATH": os.path.join(jh, "bin") + os.pathsep + os.environ.get("PATH", "")}
    shutil.rmtree(BUILD, ignore_errors=True)
    res, flat, cls, assets = (os.path.join(BUILD, x) for x in ("res", "flat", "classes", "assets"))
    for d in (res, flat, cls):
        os.makedirs(d)
    resources(res)
    # fisierele aplicatiei: site-ul (prezentarea + aplicatia WebAssembly), fara varianta „un singur fisier”
    shutil.copytree(SITE, os.path.join(assets, "site"),
                    ignore=lambda d, names: [n for n in names if n == "bitshrink-site.html" or n.startswith(".")])
    aapt2 = os.path.join(bt, "aapt2")
    run(aapt2, "compile", "--no-crunch", "--dir", res, "-o", os.path.join(flat, "res.zip"))
    base = os.path.join(BUILD, "base.apk")
    run(aapt2, "link", "--no-compress", "-I", plat, "--manifest", os.path.join(ROOT, "android", "AndroidManifest.xml"),
        "--min-sdk-version", "26", "--target-sdk-version", "34", "--version-name", VERSION,
        "-A", assets, "-o", base, os.path.join(flat, "res.zip"))
    srcs = glob.glob(os.path.join(ROOT, "android", "src", "**", "*.java"), recursive=True)
    run(os.path.join(jh, "bin", "javac"), "--release", "8", "-classpath", plat, "-encoding", "UTF-8",
        "-Xlint:-options", "-d", cls, *srcs, env=env)
    run(os.path.join(bt, "d8"), "--release", "--min-api", "26", "--lib", plat, "--output", BUILD,
        *glob.glob(os.path.join(cls, "**", "*.class"), recursive=True), env=env)
    unsigned = os.path.join(BUILD, "nesemnat.apk")
    with zipfile.ZipFile(base) as zi, zipfile.ZipFile(unsigned, "w", zipfile.ZIP_STORED) as zo:   # totul STOCAT
        for item in zi.infolist():
            zo.writestr(zipfile.ZipInfo(item.filename, item.date_time), zi.read(item.filename), zipfile.ZIP_STORED)
        zo.write(os.path.join(BUILD, "classes.dex"), "classes.dex", zipfile.ZIP_STORED)
    aligned = os.path.join(BUILD, "aliniat.apk")
    run(os.path.join(bt, "zipalign"), "-p", "-f", "4", unsigned, aligned)
    out = os.path.join(DIST, f"BitShrink-{VERSION}-android.apk")
    ks = os.environ.get("BITSHRINK_KEYSTORE") or os.path.expanduser("~/.android/debug.keystore")
    alias = os.environ.get("BITSHRINK_KEY_ALIAS", "androiddebugkey")
    pw = os.environ.get("BITSHRINK_KEY_PASS", "android")
    if not os.path.exists(ks):
        os.makedirs(os.path.dirname(ks), exist_ok=True)
        run(os.path.join(jh, "bin", "keytool"), "-genkeypair", "-keystore", ks, "-storepass", pw, "-keypass", pw,
            "-alias", alias, "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
            "-dname", "CN=Android Debug,O=Android,C=US", env=env)
    run(os.path.join(bt, "apksigner"), "sign", "--v1-signing-enabled", "false", "--v4-signing-enabled", "false", "--ks", ks,   # v2/v3: fara META-INF comprimat, fara .idsig
        "--ks-pass", f"pass:{pw}", "--ks-key-alias", alias,
        "--key-pass", f"pass:{pw}", "--out", out, aligned, env=env)
    run(os.path.join(bt, "apksigner"), "verify", out, env=env)
    with zipfile.ZipFile(out) as z:                                       # verificare: nimic comprimat in APK
        bad = [i.filename for i in z.infolist() if i.compress_type != zipfile.ZIP_STORED]
    if bad:
        raise SystemExit(f"Intrari comprimate in APK (Deflate): {bad[:5]}")
    print(f"Gata: {os.path.relpath(out, ROOT)} ({os.path.getsize(out) / 1e6:.1f} MB, totul stocat, semnat)")
    return out


if __name__ == "__main__":
    main()
