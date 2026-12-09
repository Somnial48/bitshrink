"""Integrarea cu sistemul: „Comprimă cu BitShrink” la clic dreapta si deschiderea arhivelor .bshk cu dublu-clic.

Totul se scrie doar in profilul utilizatorului curent (fara drepturi de administrator) si se poate scoate
cu uninstall(). Comanda inregistrata este exact cea cu care ruleaza acum aplicatia.
"""
import os
import platform
import shutil
import subprocess
import sys

MENU = "Comprimă cu BitShrink"
PROGID = "BitShrink.Arhiva"
MIME = "application/x-bitshrink"
MIME_XML = f"""<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="{MIME}">
    <comment>Arhivă BitShrink</comment>
    <magic priority="80"><match type="string" offset="0" value="BSHK"/></magic>
    <glob pattern="*.bshk"/>
  </mime-type>
</mime-info>
"""


def command() -> list[str]:
    """Cum se porneste aplicatia: executabilul impachetat sau python + desktop.py."""
    if getattr(sys, "frozen", False):
        return [sys.executable]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    return [sys.executable, os.path.join(root, "desktop.py")]


def _quoted(cmd: list[str]) -> str:
    return " ".join(f'"{c}"' for c in cmd)


# ------------------------------------------------------------ Windows
def _win_keys():
    return [r"Software\Classes\*\shell\BitShrink", r"Software\Classes\Directory\shell\BitShrink",
            r"Software\Classes\\" + PROGID, r"Software\Classes\.bshk"]


def _win_install() -> str:
    import winreg
    run = _quoted(command()) + ' "%1"'

    def put(key, value, name=""):
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, key) as k:
            winreg.SetValueEx(k, name, 0, winreg.REG_SZ, value)

    for base in _win_keys()[:2]:
        put(base, MENU)
        put(base, command()[0], "Icon")
        put(base + r"\command", run)
    put(_win_keys()[2], "Arhivă BitShrink")
    put(_win_keys()[2] + r"\shell\open\command", run)
    put(_win_keys()[3], PROGID)
    _win_refresh()
    return ("Gata. Clic dreapta pe orice fișier sau folder → „" + MENU + "”"
            " (pe Windows 11: „Show more options”). Arhivele .bshk se deschid cu dublu-clic.")


def _win_delete(key: str) -> None:
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as k:
            while True:
                try:
                    _win_delete(key + "\\" + winreg.EnumKey(k, 0))
                except OSError:
                    break
        winreg.DeleteKey(winreg.HKEY_CURRENT_USER, key)
    except OSError:
        pass


def _win_uninstall() -> str:
    import winreg
    try:                                  # .bshk se sterge doar daca tot noi il detinem
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, _win_keys()[3]) as k:
            ours = winreg.QueryValueEx(k, "")[0] == PROGID
    except OSError:
        ours = False
    for key in _win_keys()[:3] + ([_win_keys()[3]] if ours else []):
        _win_delete(key)
    _win_refresh()
    return "Am scos BitShrink din meniul de clic dreapta."


def _win_refresh() -> None:
    import ctypes
    ctypes.windll.shell32.SHChangeNotify(0x08000000, 0, None, None)      # SHCNE_ASSOCCHANGED


# ------------------------------------------------------------ Linux
def _linux_paths():
    data = os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share")
    return {"desktop": os.path.join(data, "applications", "bitshrink.desktop"),
            "mime": os.path.join(data, "mime", "packages", "bitshrink.xml"),
            "nautilus": os.path.join(data, "nautilus", "scripts", MENU),
            "nemo": os.path.join(data, "nemo", "scripts", MENU),
            "data": data}


def _try(*cmd) -> None:
    if shutil.which(cmd[0]):
        subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)


def _linux_install() -> str:
    p = _linux_paths()
    run = " ".join('"' + c.replace("\\", "\\\\").replace('"', '\\"') + '"' for c in command())
    os.makedirs(os.path.dirname(p["desktop"]), exist_ok=True)
    with open(p["desktop"], "w", encoding="utf-8") as fh:
        fh.write("[Desktop Entry]\nType=Application\nName=BitShrink\n"
                 "Comment=Comprimă și restaurează fișiere, fără greedy și fără Huffman\n"
                 f"Exec={run} %F\nTerminal=true\nCategories=Utility;Archiving;\nMimeType={MIME};\n")
    os.makedirs(os.path.dirname(p["mime"]), exist_ok=True)
    with open(p["mime"], "w", encoding="utf-8") as fh:
        fh.write(MIME_XML)
    for key in ("nautilus", "nemo"):                      # meniul „Scripts” din managerul de fisiere
        if os.path.isdir(os.path.dirname(os.path.dirname(p[key]))):
            os.makedirs(os.path.dirname(p[key]), exist_ok=True)
            with open(p[key], "w", encoding="utf-8") as fh:
                fh.write("#!/bin/sh\nexec " + " ".join("'" + c.replace("'", "'\\''") + "'" for c in command()) + ' "$@"\n')
            os.chmod(p[key], 0o755)
    _try("update-mime-database", os.path.join(p["data"], "mime"))
    _try("update-desktop-database", os.path.join(p["data"], "applications"))
    _try("xdg-mime", "default", "bitshrink.desktop", MIME)
    return ("Gata. Arhivele .bshk se deschid cu BitShrink; pentru orice alt fișier: clic dreapta → "
            "„Deschide cu” → BitShrink (în Files/Nemo și: clic dreapta → Scripts → „" + MENU + "”).")


def _linux_uninstall() -> str:
    p = _linux_paths()
    for key in ("desktop", "mime", "nautilus", "nemo"):
        try:
            os.remove(p[key])
        except OSError:
            pass
    _try("update-mime-database", os.path.join(p["data"], "mime"))
    _try("update-desktop-database", os.path.join(p["data"], "applications"))
    return "Am scos BitShrink din meniurile sistemului."


# ------------------------------------------------------------ comun
MAC_NOTE = ("Pe macOS nu e nimic de instalat: trageți fișierele peste BitShrink.app (sau peste iconița din Dock) "
            "ori folosiți clic dreapta → „Open With” → BitShrink. Arhivele .bshk se deschid cu dublu-clic "
            "după prima pornire a aplicației.")


def install() -> str:
    system = platform.system()
    if system == "Windows":
        return _win_install()
    if system == "Linux":
        return _linux_install()
    return MAC_NOTE


def uninstall() -> str:
    system = platform.system()
    if system == "Windows":
        return _win_uninstall()
    if system == "Linux":
        return _linux_uninstall()
    return MAC_NOTE
