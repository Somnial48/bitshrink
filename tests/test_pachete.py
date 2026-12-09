"""Pachetele Windows: ambele instalatoare (Inno Setup si NSIS) sunt necomprimate si fara drepturi de administrator."""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _read(*p):
    return open(os.path.join(ROOT, *p), encoding="utf-8-sig").read()


def test_instalatoarele_sunt_necomprimate_si_per_utilizator():
    iss, nsi = _read("packaging", "bitshrink.iss"), _read("packaging", "bitshrink.nsi")
    assert "Compression=none" in iss and "PrivilegesRequired=lowest" in iss
    assert re.search(r"^SetCompress off$", nsi, re.M) and "RequestExecutionLevel user" in nsi
    assert not re.search(r"^\s*SetCompressor", nsi, re.M)                      # niciun LZMA/zlib/bzip2


def test_nsis_face_ce_face_inno():
    nsi = _read("packaging", "bitshrink.nsi")
    assert '--integreaza' in nsi and '--dezintegreaza' in nsi                   # clic dreapta + scoaterea lui
    assert "$LOCALAPPDATA\\Programs\\BitShrink" in nsi and "WebView2Loader.dll" in nsi
    assert "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\BitShrink" in nsi


def test_apk_fara_internet_si_necomprimat():
    """Android: fara permisiunea INTERNET (fisierele nu pleaca de pe telefon), totul stocat in APK, semnatura v2/v3."""
    man = _read("android", "AndroidManifest.xml")
    assert "android.permission.INTERNET" not in man and 'android:minSdkVersion="26"' in man
    script = _read("scripts", "build_apk.py")
    assert '"--no-compress"' in script and "ZIP_STORED" in script and '"--v1-signing-enabled", "false"' in script
    assert '"--no-crunch"' in script                                           # fara recodarea PNG cu Deflate
    java = _read("android", "src", "md", "utm", "bitshrink", "MainActivity.java")
    assert "setAllowFileAccess(false)" in java and "Content-Security-Policy" in java
    apk = os.path.join(ROOT, "dist")
    for f in [x for x in os.listdir(apk) if x.endswith(".apk")] if os.path.isdir(apk) else []:
        import zipfile
        with zipfile.ZipFile(os.path.join(apk, f)) as z:
            assert all(i.compress_type == zipfile.ZIP_STORED for i in z.infolist()), f
