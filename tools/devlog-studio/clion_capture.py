"""Capture the isolated LightEdit window for the shared C++ typing renderer."""
import ctypes
from ctypes import wintypes
import hashlib
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess

CACHE = Path(__file__).resolve().parent / "history-cache" / "clion-window"


def executable():
    if os.name != "nt" or importlib.util.find_spec("PIL") is None:
        return None
    configured = os.environ.get("CLION_PATH") or shutil.which("clion64.exe")
    if configured:
        return Path(configured)
    roots = (Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "JetBrains",
             Path(os.environ.get("LOCALAPPDATA", "")) / "Programs",
             Path(os.environ.get("LOCALAPPDATA", "")) / "JetBrains/Toolbox/apps")
    return next((exe for root in roots for exe in sorted(root.glob("CLion*/bin/clion64.exe"), reverse=True)), None)


def capture(exe, filename, portrait, cancel):
    from PIL import ImageGrab

    if Path(filename).name != filename or filename in ("", ".", "..") or ":" in filename:
        raise ValueError("Für die Editoraufnahme ist ein einfacher Dateiname nötig.")
    # No project source or user files are typed into an active IDE. The film
    # supplies the text from Git after capture, including semantic colours.
    key = hashlib.sha256(f"{exe}:{exe.stat().st_mtime_ns}:{filename}:{portrait}".encode()).hexdigest()
    directory = CACHE / key
    directory.mkdir(parents=True, exist_ok=True)
    saved = directory / "window.png"
    if saved.is_file():
        return saved
    source = directory / filename
    source.touch(exist_ok=True)
    if source.stat().st_size:
        raise RuntimeError("Die temporäre CLion-Datei wurde verändert.")
    user32 = ctypes.windll.user32
    # Explicit pointer-sized handles also work with 64-bit window handles.
    user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.GetDpiForWindow.argtypes = [wintypes.HWND]
    user32.IsWindowVisible.argtypes = [wintypes.HWND]
    user32.SetWindowPos.argtypes = [wintypes.HWND, wintypes.HWND, ctypes.c_int, ctypes.c_int,
                                   ctypes.c_int, ctypes.c_int, wintypes.UINT]
    hwnd = None

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def visit(window, _):
        nonlocal hwnd
        if user32.IsWindowVisible(window):
            title = ctypes.create_unicode_buffer(1024)
            user32.GetWindowTextW(window, title, len(title))
            if filename in title.value and directory.name in title.value:
                hwnd = window
        return True

    subprocess.Popen([str(exe), "-e", str(source)], stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(120):
        user32.EnumWindows(visit, 0)
        if hwnd:
            break
        if cancel.wait(0.25):
            raise InterruptedError("Editoraufnahme abgebrochen.")
    if not hwnd:
        raise RuntimeError("CLion hat das separate LightEdit-Dokument nicht geöffnet.")
    dpi = user32.GetDpiForWindow(hwnd) / 96
    width, height = (720, 1280) if portrait else (1280, 720)
    user32.SetWindowPos(hwnd, 0, 0, 0, round(width * dpi), round(height * dpi), 0x16)
    if cancel.wait(1.2):
        raise InterruptedError("Editoraufnahme abgebrochen.")
    selected = hwnd
    hwnd = None
    user32.EnumWindows(visit, 0)
    if hwnd != selected:
        raise RuntimeError("Das für die Aufnahme ausgewählte CLion-Dokument ist nicht mehr aktiv.")
    image = ImageGrab.grab(window=hwnd).convert("RGB")
    if abs(image.width / image.height / (width / height) - 1) > .12:
        raise RuntimeError("CLion-Fenster passt nicht ins Videoformat.")
    # Keep both edges, the toolbar, tab, editor, scrollbar and status area
    # at their original positions. Only cache the anonymised frame.
    clean = sanitize(image, dpi, filename)
    clean.save(saved)
    return saved


def sanitize(image, dpi, filename):
    """Retain the complete LightEdit viewport, excluding private title and tab names."""
    from PIL import ImageDraw, ImageFont

    top, bottom = round(40 * dpi), round(68 * dpi)
    background = image.getpixel((image.width // 2, image.height // 2))
    if max(background) < 10 or min(background) > 160:
        raise RuntimeError("Für die Editoraufnahme wird ein dunkles CLion-Fenster benötigt.")
    # Keep the application menu on the left and the window controls on
    # the right. LightEdit can reuse a window with unrelated tabs.
    edge = round(15 * dpi)
    tab = image.getpixel((image.width-edge, (top+bottom)//2))
    if max(tab) > 120:
        tab = background
    image.paste(tab, (round(75*dpi), 0, image.width-round(126*dpi), top))
    image.paste(tab, (0, top, image.width, bottom))
    font = ImageFont.truetype(str(Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts" / "segoeui.ttf"),
                              round(14 * dpi))
    draw = ImageDraw.Draw(image)
    draw.text((round(86*dpi), top//2), "CLion", font=font, fill="#d0d4da", anchor="lm")
    draw.text((edge, (top+bottom)//2), filename, font=font, fill="#e1e5eb", anchor="lm")
    # Hide the empty document's line number and caret. The video animates
    # both in sync with the real source line numbers.
    image.paste(background, (round(3*dpi), bottom, image.width-round(18*dpi), bottom+round(42*dpi)))
    return image
