#!/usr/bin/env python3
"""Construieste aplicatia BitShrink in C (scripts/build_app.py) si pachetul ei, pentru sistemul CURENT.

    macOS    dist/BitShrink.app  si  dist/BitShrink-<versiune>-macos-universal.dmg
    Windows  dist/BitShrink/     si  dist/BitShrink-<versiune>-Setup-windows-x64.exe  (cu Inno Setup 6)
    Linux    dist/BitShrink/     si  dist/bitshrink-<versiune>-1.x86_64.rpm            (cu rpmbuild)

Fara Huffman/Deflate nici in pachete: imaginea .dmg este UDRO (necomprimata), instalatorul Windows
are Compression=none, pachetul .rpm foloseste _binary_payload w0.ufdio (necomprimat), iar iconitele
sunt PNG cu compress_level=0.

    python scripts/package.py [--fara-pachet]      --fara-pachet: doar aplicatia, fara .dmg / instalator
    python scripts/package.py --windows            de pe macOS/Linux: BitShrink.exe (MinGW-w64) + instalatorul
                                                   .exe cu NSIS (brew install mingw-w64 makensis); tot necomprimat
"""
import glob
import os
import platform
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIST, BUILD = os.path.join(ROOT, "dist"), os.path.join(ROOT, "build")
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import build_app  # noqa: E402
import make_icons  # noqa: E402

VERSION = build_app.version()


def run(*cmd, **kw):
    print("$", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], check=kw.pop("check", True), **kw)


def dmg(app: str) -> str:
    """Fereastra .dmg clasica: aplicatia in stanga, scurtatura spre Applications in dreapta."""
    out = os.path.join(DIST, f"BitShrink-{VERSION}-macos-universal.dmg")
    # pregatirea intr-un folder temporar al sistemului: fisierele dintr-un folder sincronizat (OneDrive, iCloud)
    # poarta atribute pe care Finder le refuza ca fundal de fereastra (eroarea -10006)
    import tempfile
    tmp = tempfile.mkdtemp(prefix="bitshrink-dmg-")
    stage, rw = os.path.join(tmp, "dmg"), os.path.join(tmp, "BitShrink-rw.dmg")
    os.makedirs(os.path.join(stage, ".background"))
    run("ditto", "--norsrc", "--noextattr", app, os.path.join(stage, "BitShrink.app"))
    os.symlink("/Applications", os.path.join(stage, "Applications"))
    shutil.copy(os.path.join(BUILD, "icons", "dmg-fundal.tiff"), os.path.join(stage, ".background", "fundal.tiff"))
    for f in (rw, out):
        if os.path.exists(f):
            os.remove(f)
    used = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(stage) for f in fs if not os.path.islink(os.path.join(r, f)))
    mb = used // (1 << 20) + 32                                    # loc si pentru iconita volumului si .DS_Store
    run("hdiutil", "create", "-volname", "BitShrink", "-srcfolder", stage, "-fs", "HFS+", "-format", "UDRW",
        "-size", f"{mb}m", "-ov", rw)
    # montat in /Volumes (nu in folderul proiectului): intr-un folder sincronizat (OneDrive, iCloud), Finder nu poate
    # atribui fundalul ferestrei (eroarea -10006)
    import plistlib
    info = plistlib.loads(run("hdiutil", "attach", rw, "-readwrite", "-noverify", "-noautoopen", "-plist",
                              capture_output=True).stdout)
    mnt = next(e["mount-point"] for e in info["system-entities"] if e.get("mount-point"))
    try:
        if os.environ.get("BITSHRINK_DMG_SIMPLU") != "1":
            # aranjarea ferestrei din Finder; daca Finder nu poate fi controlat (CI, permisiuni), .dmg ramane valid.
            # Volumul e dat prin calea lui exacta: alt volum „BitShrink” deja montat nu mai poate fi confundat.
            script = f'''
            tell application "Finder"
              tell folder (POSIX file "{mnt}" as alias)
                open
                set current view of container window to icon view
                set toolbar visible of container window to false
                set statusbar visible of container window to false
                set the bounds of container window to {{200, 120, 840, 548}}
                set opts to the icon view options of container window
                set arrangement of opts to not arranged
                set icon size of opts to 112
                set text size of opts to 13
                set background picture of opts to (POSIX file "{mnt}/.background/fundal.tiff" as alias)
                set position of item "BitShrink.app" of container window to {{160, 190}}
                set position of item "Applications" of container window to {{480, 190}}
                update without registering applications
                delay 1
                close
              end tell
            end tell'''
            r = run("osascript", "-e", script, check=False, timeout=90)
            if r.returncode:
                print("  (Finder nu a putut aranja fereastra; imaginea ramane valida, fara fundal)")
        run("bless", "--folder", mnt, check=False)
        icon = os.path.join(BUILD, "icons", "Volum.icns")           # iconita volumului montat (doar marimile mici)
        shutil.copy(icon, os.path.join(mnt, ".VolumeIcon.icns"))
        run("SetFile", "-a", "C", mnt, check=False)
    finally:
        run("sync")
        run("hdiutil", "detach", mnt, check=False)
    run("hdiutil", "convert", rw, "-format", "UDRO", "-o", out)     # UDRO: doar citire, NECOMPRIMAT
    shutil.rmtree(tmp, ignore_errors=True)
    return out


def inno() -> str | None:
    iscc = shutil.which("iscc") or next(iter(glob.glob(r"C:\Program Files*\Inno Setup 6\ISCC.exe")), None)
    if not iscc:
        print("Inno Setup 6 lipseste: instalati-l (choco install innosetup) pentru instalatorul .exe.")
        return None
    run(iscc, f"/DAppVersion={VERSION}", f"/DRoot={ROOT}", os.path.join(ROOT, "packaging", "bitshrink.iss"))
    return os.path.join(DIST, f"BitShrink-{VERSION}-Setup-windows-x64.exe")


RPM_SPEC = """Name: bitshrink
Version: {version}
Release: 1
Summary: Compresie fara pierderi, fara greedy si fara Huffman
License: Proprietary
URL: https://github.com/
BuildArch: x86_64
Requires: gtk3, (webkit2gtk4.1 or webkit2gtk3 or libwebkit2gtk-4_1-0)
%define _binary_payload w0.ufdio
%define _source_payload w0.ufdio
%define debug_package %{{nil}}
%define __strip /bin/true

%description
BitShrink: arhivator care alege singur metoda de compresie, masurand-o pe continut.
Fara metode greedy si fara coduri Huffman; fiecare arhiva este verificata (SHA-256).

%install
mkdir -p %{{buildroot}}/usr/bin %{{buildroot}}/usr/share/applications %{{buildroot}}/usr/share/icons/hicolor/512x512/apps %{{buildroot}}/usr/share/mime/packages
install -m 755 {src}/bitshrink %{{buildroot}}/usr/bin/bitshrink
install -m 644 {src}/bitshrink.png %{{buildroot}}/usr/share/icons/hicolor/512x512/apps/bitshrink.png
cat > %{{buildroot}}/usr/share/applications/bitshrink.desktop <<'X'
[Desktop Entry]
Type=Application
Name=BitShrink
Comment=Comprimă și restaurează fișiere, fără greedy și fără Huffman
Exec=bitshrink %F
Icon=bitshrink
Terminal=false
Categories=Utility;Archiving;
MimeType=application/x-bitshrink;
X
cat > %{{buildroot}}/usr/share/mime/packages/bitshrink.xml <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-bitshrink">
    <comment>Arhivă BitShrink</comment>
    <magic priority="80"><match type="string" offset="0" value="BSHK"/></magic>
    <glob pattern="*.bshk"/>
  </mime-type>
</mime-info>
X

%post
update-mime-database /usr/share/mime >/dev/null 2>&1 || :
update-desktop-database /usr/share/applications >/dev/null 2>&1 || :

%postun
update-mime-database /usr/share/mime >/dev/null 2>&1 || :
update-desktop-database /usr/share/applications >/dev/null 2>&1 || :

%files
/usr/bin/bitshrink
/usr/share/applications/bitshrink.desktop
/usr/share/icons/hicolor/512x512/apps/bitshrink.png
/usr/share/mime/packages/bitshrink.xml
"""


def rpm(src: str) -> str | None:
    if not shutil.which("rpmbuild"):
        print("rpmbuild lipseste: sudo apt install rpm (Ubuntu) sau sudo dnf install rpm-build (Fedora).")
        return None
    top = os.path.join(BUILD, "rpm")
    shutil.rmtree(top, ignore_errors=True)
    for d in ("SPECS", "RPMS", "BUILD", "BUILDROOT", "SOURCES"):
        os.makedirs(os.path.join(top, d))
    spec = os.path.join(top, "SPECS", "bitshrink.spec")
    with open(spec, "w", encoding="utf-8") as fh:
        fh.write(RPM_SPEC.format(version=VERSION, src=src))
    run("rpmbuild", "-bb", "--define", f"_topdir {top}", spec)
    built = glob.glob(os.path.join(top, "RPMS", "*", "*.rpm"))
    out = os.path.join(DIST, os.path.basename(built[0]))
    shutil.copy(built[0], out)
    return out


def nsis() -> str | None:
    """Instalatorul Windows cu NSIS (packaging/bitshrink.nsi, SetCompress off): merge de pe orice sistem."""
    makensis = shutil.which("makensis")
    if not makensis:
        print("NSIS lipseste: brew install makensis (macOS) / apt install nsis (Linux).")
        return None
    run(makensis, "-V2", f"-DVERSION={VERSION}", f"-DROOT={ROOT}", os.path.join(ROOT, "packaging", "bitshrink.nsi"))
    return os.path.join(DIST, f"BitShrink-{VERSION}-Setup-windows-x64.exe")


def main() -> None:
    icons = make_icons.build(os.path.join(BUILD, "icons"))
    print("Iconite:", icons["icns"], icons["ico"])
    system = platform.system()
    if "--windows" in sys.argv and system != "Windows":                  # aplicatia Windows, construita de aici
        run(sys.executable, os.path.join(ROOT, "scripts", "build_app.py"), "--windows")
        made = [] if "--fara-pachet" in sys.argv else [nsis()]
        print("\nGata:")
        for p in [os.path.join(DIST, "BitShrink", "BitShrink.exe")] + [m for m in made if m]:
            print("  ", p)
        return
    run(sys.executable, os.path.join(ROOT, "scripts", "build_app.py"))
    made = []
    if "--fara-pachet" not in sys.argv:
        if system == "Darwin":
            made.append(dmg(os.path.join(DIST, "BitShrink.app")))
        elif system == "Windows":
            made.append(inno())
        else:
            made.append(rpm(os.path.join(DIST, "BitShrink")))
    print("\nGata:")
    for p in [os.path.join(DIST, "BitShrink.app" if system == "Darwin" else "BitShrink")] + [m for m in made if m]:
        print("  ", p)


if __name__ == "__main__":
    main()
