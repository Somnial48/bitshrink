#!/usr/bin/env python3
"""BitShrink ca aplicatie de calculator.

    BitShrink                       deschide fereastra aplicatiei (ruleaza doar pe acest calculator)
    BitShrink fisier [folder ...]   comprima fiecare langa original, cu metoda recomandata
    BitShrink arhiva.bshk           restaureaza langa arhiva
    BitShrink --integreaza          adauga „Comprimă cu BitShrink” la clic dreapta si asociaza .bshk
    BitShrink --dezintegreaza       le scoate

La fel functioneaza tragerea fisierelor peste iconita aplicatiei. Nimic nu este suprascris.
Fereastra este nativa (WKWebView pe macOS, WebView2 pe Windows, prin pywebview); fara pywebview
sau cu --browser, interfata se deschide in browser. --consola pastreaza actiunile rapide in terminal.
"""
import json
import multiprocessing
import os
import platform
import secrets
import shutil
import socket
import subprocess
import sys
import threading
import time
import webbrowser

FLAGS = {"--no-browser", "--browser", "--consola", "--integreaza", "--dezintegreaza", "--maxim", "--rapid"}
STATIC = os.path.join(getattr(sys, "_MEIPASS", os.path.dirname(os.path.abspath(__file__))), "bitshrink", "service", "static")


def _log(msg: str) -> None:
    """Jurnal de diagnosticare, doar cu BITSHRINK_LOG=<fisier> (aplicatia cu fereastra nu are consola)."""
    path = os.environ.get("BITSHRINK_LOG")
    if path:
        try:
            with open(path, "a", encoding="utf-8") as fh:
                fh.write(f"{time.strftime('%H:%M:%S')} [{os.getpid()}] {msg}\n")
        except OSError:
            pass


def _mac_open_files(win) -> None:
    """macOS: fisierele deschise cu aplicatia cand ea ruleaza deja (dublu-clic pe .bshk, tragere pe iconita
    din Dock) ajung ca eveniment Apple, nu in argv. Le trimitem arhivatorului din fereastra."""
    if platform.system() != "Darwin":
        return
    try:
        import objc
        from webview.platforms import cocoa

        def application_openFiles_(self, app, names):
            paths = [str(n) for n in names]
            _log(f"fereastra: deschise din Finder {len(paths)}")
            script = f"window.BitShrinkDesk && BitShrinkDesk.open({json.dumps(paths, ensure_ascii=False)})"
            # suntem pe firul principal; run_js asteapta firul principal, deci il apelam din alt fir
            threading.Thread(target=win.run_js, args=(script,), daemon=True).start()
            app.replyToOpenOrPrint_(0)                    # NSApplicationDelegateReplySuccess

        objc.classAddMethods(cocoa.BrowserView.AppDelegate, [
            objc.selector(application_openFiles_, selector=b"application:openFiles:", signature=b"v@:@@")])
    except Exception as e:                                # noqa: BLE001
        _log(f"fereastra: fara evenimente de deschidere ({e!r})")


def _webview():
    """pywebview, daca exista si poate deschide o fereastra aici; altfel None (se foloseste browserul)."""
    if os.environ.get("BITSHRINK_NO_GUI") == "1":
        return None
    if platform.system() == "Linux" and not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
        return None
    try:
        import webview
        return webview
    except Exception:                                     # noqa: BLE001
        return None


def _reveal(path: str) -> None:
    try:
        if platform.system() == "Darwin":
            subprocess.Popen(["open", "-R", path])
        elif platform.system() == "Windows":
            subprocess.Popen(["explorer", "/select,", path])
        else:
            subprocess.Popen(["xdg-open", os.path.dirname(path)])
    except OSError:
        pass


def _free_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def _notify(title: str, text: str) -> None:
    """Anunt discret la final; lipsa lui nu e o eroare."""
    try:
        system = platform.system()
        if system == "Darwin":
            esc = lambda s: s.replace("\\", "\\\\").replace('"', '\\"')
            subprocess.run(["osascript", "-e", f'display notification "{esc(text)}" with title "{esc(title)}"'],
                           check=False, timeout=5)
        elif system == "Linux" and shutil.which("notify-send"):
            subprocess.run(["notify-send", title, text], check=False, timeout=5)
    except Exception:                                     # noqa: BLE001
        pass


def _quick_title(paths: list[str]) -> str:
    from bitshrink import quick as q
    archives = sum(1 for p in paths if os.path.isfile(p) and q.is_archive(p))
    return "Restaurare" if archives == len(paths) else "Comprimare" if not archives else "Comprimare și restaurare"


def quick_gui(webview, paths: list[str], password: str | None, objective: str) -> int:
    """Actiunile rapide cu o fereastra mica de progres, ca la 7-Zip."""
    from bitshrink import quick as q
    from bitshrink.engine import ArchiveError
    title = _quick_title(paths)
    state = {"failed": 0}

    class Api:
        def close(self):
            win.destroy()

        def reveal(self, path):
            _reveal(path)

    def push(fn, payload):
        try:
            win.run_js(f"window.BSProgress && BSProgress.{fn}({json.dumps(payload, ensure_ascii=False)})")
        except Exception:                                 # noqa: BLE001
            pass

    def work():
        _log(f"rapid: pornesc pe {len(paths)} cai")
        items = []
        for i, path in enumerate(paths):
            name = os.path.basename(path.rstrip("/\\")) or path
            say = lambda text, i=i, name=name: push("update", {"title": title, "i": i, "n": len(paths), "name": name, "text": text})  # noqa: E731
            say("Pornesc…")
            try:
                out = q.handle(path, password=password, objective=objective, say=say)
                items.append({"ok": True, "line": out.line(), "out": out.out})
            except ArchiveError as e:
                items.append({"ok": False, "line": f"{name}: {e}" + ("" if password else " (dacă arhiva are parolă: deschideți BitShrink și folosiți câmpul Parolă)")})
            except (ValueError, OSError, MemoryError) as e:
                items.append({"ok": False, "line": f"{name}: {e}"})
            except Exception as e:                        # noqa: BLE001  orice alta eroare apare in fereastra
                _log(f"rapid: eroare neasteptata {e!r}")
                items.append({"ok": False, "line": f"{name}: eroare internă ({type(e).__name__})"})
        _log(f"rapid: gata, {sum(1 for x in items if not x['ok'])} esecuri")
        state["failed"] = sum(1 for x in items if not x["ok"])
        system = platform.system()
        push("done", {"title": title + (": gata" if not state["failed"] else f": {len(items) - state['failed']} din {len(items)} reușite"),
                      "failed": state["failed"], "items": items,
                      "reveal_label": "Arată în Finder" if system == "Darwin" else "Arată în Explorer" if system == "Windows" else "Arată"})
        if not state["failed"]:
            time.sleep(2.5)                               # cat sa se vada rezultatul, apoi fereastra se inchide singura
            try:
                win.destroy()
            except Exception:                             # noqa: BLE001
                pass

    _log(f"rapid: fereastra de progres din {STATIC}")
    # file:// direct: serverul HTTP intern al pywebview face o cautare DNS inversa (socket.getfqdn) care poate bloca
    from pathlib import Path
    win = webview.create_window("BitShrink", Path(STATIC, "progress.html").as_uri(), js_api=Api(), width=480, height=300,
                                resizable=False, on_top=True, background_color="#FFFFFF")
    def on_loaded():
        _log("rapid: fereastra s-a incarcat")
        if not state.get("started"):                      # o singura data, chiar daca pagina se reincarca
            state["started"] = True
            threading.Thread(target=work, daemon=True).start()

    win.events.loaded += on_loaded
    webview.start()
    return 1 if state["failed"] else 0


def quick(paths: list[str], password: str | None, objective: str) -> int:
    """Modul „ca un arhivator”: fiecare cale e comprimata sau restaurata langa ea."""
    from bitshrink import quick as q
    from bitshrink.engine import ArchiveError
    failed = 0
    lines = []
    for path in paths:
        name = os.path.basename(path.rstrip("/\\")) or path
        print(f"\n{name}", flush=True)
        try:
            out = q.handle(path, password=password, objective=objective, say=lambda t: print("  " + t, flush=True))
            print("  → " + out.line(), flush=True)
            lines.append(out.line())
        except ArchiveError as e:
            failed += 1
            hint = "" if password else "  (dacă arhiva are parolă: BitShrink arhiva.bshk --parola PAROLA)"
            print(f"  EROARE: {e}{hint}", flush=True)
            lines.append(f"{name}: {e}")
        except (ValueError, OSError, MemoryError) as e:
            failed += 1
            print(f"  EROARE: {e}", flush=True)
            lines.append(f"{name}: {e}")
    title = "BitShrink: gata" if not failed else f"BitShrink: {failed} din {len(paths)} nu au reușit"
    _notify(title, lines[0] if len(lines) == 1 else f"{len(paths) - failed} din {len(paths)} fișiere procesate")
    print("\n" + title, flush=True)
    if failed and sys.stdin and sys.stdin.isatty():
        try:
            input("Apăsați Enter pentru a închide...")
        except EOFError:
            pass
    elif not failed:
        time.sleep(1.5)                                   # cat sa se vada rezultatul intr-o fereastra deschisa prin clic
    return 1 if failed else 0


def serve(open_browser: bool, webview=None) -> None:
    os.environ["BITSHRINK_DESKTOP"] = "1"
    os.environ["BITSHRINK_LOCAL_TOKEN"] = token = secrets.token_urlsafe(32)   # doar pagina deschisa de noi il are
    os.environ.setdefault("BITSHRINK_NO_PLUGINS", "1")
    os.environ.setdefault("BITSHRINK_MAX_UPLOAD", str(8 * 1024 ** 3))
    os.environ.setdefault("BITSHRINK_MAX_OUTPUT", str(16 * 1024 ** 3))
    os.environ.setdefault("BITSHRINK_MAX_DISK", str(64 * 1024 ** 3))
    os.environ.setdefault("BITSHRINK_JOB_TIMEOUT", str(24 * 3600))
    os.environ.setdefault("BITSHRINK_RATE_POST", "100000")
    import uvicorn

    from bitshrink.service.app import app
    port = _free_port()
    url = f"http://127.0.0.1:{port}/#t={token}"
    server = uvicorn.Server(uvicorn.Config(app, host="127.0.0.1", port=port, log_level="warning", log_config=None))
    if webview is None:
        if open_browser:
            threading.Thread(target=lambda: (time.sleep(1.0), webbrowser.open(url)), daemon=True).start()
        print(f"BitShrink ruleaza la http://127.0.0.1:{port}  (inchideti aceasta fereastra pentru a opri)", flush=True)
        server.run()
        return
    thread = threading.Thread(target=server.run, daemon=True)
    thread.start()
    for _ in range(200):                                  # serverul porneste in cateva zeci de ms
        if server.started:
            break
        time.sleep(0.025)
    webview.settings["ALLOW_DOWNLOADS"] = True            # tab-ul „Fisiere” descarca rezultatele
    win = webview.create_window("BitShrink", url, width=1240, height=820, min_size=(900, 600), text_select=True,
                                background_color="#F6F5F1")
    _mac_open_files(win)
    _log(f"fereastra: serviciul local pe portul {port}")
    try:                                                  # fereastra retine caile fisierelor trase in ea;
        from webview.dom import _dnd_state                # pagina le cere apoi prin /api/local/dropped
        _dnd_state["num_listeners"] += 1
    except (ImportError, KeyError):
        pass
    try:
        webview.start(private_mode=False)
    except Exception as e:                                # noqa: BLE001  (ex. Linux fara GTK/Qt): browserul
        print(f"Fereastra nativa nu a putut porni ({e}); deschid browserul.", flush=True)
        webbrowser.open(url)
        thread.join()
        return
    server.should_exit = True
    thread.join(5)


def main(argv: list[str] | None = None) -> int:
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:                                     # noqa: BLE001
        pass
    args = list(sys.argv[1:] if argv is None else argv)
    password = None
    if "--parola" in args:
        i = args.index("--parola")
        if i + 1 >= len(args):
            print("Lipsește parola după --parola.")
            return 2
        password = args[i + 1]
        del args[i:i + 2]
    flags = {a for a in args if a in FLAGS}
    paths = [a for a in args if a not in FLAGS and not a.startswith("-psn_")]     # -psn_: argument adaugat de macOS
    unknown = [a for a in paths if a.startswith("--")]
    if unknown or "-h" in paths or "--help" in args:
        print(__doc__)
        return 0 if not unknown or "--help" in args else 2
    if "--integreaza" in flags or "--dezintegreaza" in flags:
        from bitshrink import integrate
        try:
            print(integrate.install() if "--integreaza" in flags else integrate.uninstall())
            return 0
        except OSError as e:
            print(f"EROARE: {e}")
            return 1
    gui = None if "--browser" in flags or "--no-browser" in flags else _webview()
    if paths:
        objective = "maxim" if "--maxim" in flags else "rapid" if "--rapid" in flags else "echilibrat"
        interactive = bool(sys.stdin and sys.stdin.isatty())
        if gui is not None and "--consola" not in flags and not interactive:
            try:
                return quick_gui(gui, paths, password, objective)
            except Exception:                             # noqa: BLE001  fara fereastra: ca pana acum, in consola
                pass
        return quick(paths, password, objective)
    serve("--no-browser" not in flags, gui)
    return 0


if __name__ == "__main__":
    multiprocessing.freeze_support()              # procesele de lucru in aplicatia impachetata
    for _name in ("stdout", "stderr"):            # aplicatia cu fereastra (fara consola) nu are fluxuri standard
        if getattr(sys, _name) is None or os.environ.get("BITSHRINK_LOG"):
            setattr(sys, _name, open(os.environ.get("BITSHRINK_LOG") or os.devnull, "a", encoding="utf-8", buffering=1))
    if os.environ.get("BITSHRINK_LOG_STACK"):     # diagnosticare: stiva tuturor firelor dupa N secunde
        import faulthandler
        faulthandler.dump_traceback_later(float(os.environ["BITSHRINK_LOG_STACK"]), file=sys.stderr)
    sys.exit(main())
