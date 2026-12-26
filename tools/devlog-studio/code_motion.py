"""Animate excerpts from committed C++ files as a full-screen editor cutaway."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import textwrap

import motion_text


PATHS = {
    "world": ("src/game/model/world_model.h", "src/game/view/world_renderer.h", "map.h"),
    "terrain": ("src/game/model/tile_model.h", "src/game/model/tile_model.cpp", "src/game/view/tile_renderer.h",
                "src/game/view/tile_renderer.cpp"),
    "camp": ("src/game/controller/strategy_scene.cpp", "src/game/model/strategy_campaign.h", "src/game/model/iso_bases.h"),
    "jump": ("src/game/model/entities/player.cpp", "src/engine/view/character_animation.h"),
    "swim": ("src/game/model/entities/player.cpp", "src/game/view/water_surface.h", "src/engine/view/swim_sprites.h"),
}
KEYWORDS = set("""
alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t char16_t char32_t
class compl concept const consteval constexpr constinit const_cast continue co_await co_return co_yield
decltype default delete do double dynamic_cast else enum explicit export extern false float for friend
goto if inline int long mutable namespace new noexcept not not_eq nullptr operator or or_eq private
protected public register reinterpret_cast requires return short signed sizeof static static_assert
static_cast struct switch template this thread_local throw true try typedef typeid typename union
unsigned using virtual void volatile wchar_t while xor xor_eq final override import module
""".split())
# Scan before any visual wrapping or typing. A string, block comment or
# function name keeps its colour across line breaks and partial prefixes.
TOKEN = re.compile(
    r'(?P<comment>//[^\n]*|/\*[\s\S]*?(?:\*/|\Z))'
    r'|(?P<directive>\#[ \t]*(?:include[ \t]*<[^>\n]*>|\w+))'
    r'|(?P<string>(?:u8|u|U|L)?(?:R"(?P<delim>[^\s()\\]{0,16})\([\s\S]*?\)(?P=delim)"'
    r'|"(?:\\.|[^"\\\n])*"?|\'(?:\\.|[^\'\\\n])*\'?))'
    r"|(?P<number>(?:0[xX][\da-fA-F']+(?:\.[\da-fA-F']*)?(?:[pP][+-]?\d+)?|0[bB][01']+"
    r"|(?:\d[\d']*(?:\.[\d']*)?|\.\d+)(?:[eE][+-]?\d+)?)[fFlLuUzZ]*)"
    r'|(?P<name>[^\W\d]\w*)|(?P<space>\s+)|(?P<operator>::|->|[+\-*/%=!<>&|^~?:])|(?P<normal>.)')
COLORS = {
    "normal": "ced5df", "keyword": "ff9562", "number": "70cbff", "comment": "98aa99",
    "string": "a5d787", "operator": "90d8e6", "function": "ffda84", "type": "64dfcc",
    "namespace": "adabff", "member": "dc9bf3", "constant": "fba3bc", "directive": "f28ac8",
}


def syntax(text):
    colors = ["normal"] * len(text)
    previous = ""
    for match in TOKEN.finditer(text):
        kind, token = match.lastgroup, match.group()
        if kind == "space":
            continue
        if kind == "name":
            after = text[match.end():match.end() + 100].lstrip()
            if token in KEYWORDS:
                kind = "keyword"
            elif token.isupper() and len(token) > 1:
                kind = "constant"
            elif after.startswith("::") and token[0].islower():
                kind = "namespace"
            elif after.startswith("(") or re.match(r"<[^;\n()]*>\s*\(", after):
                kind = "function"
            elif previous in ("struct", "class", "enum", "typename") or token[0].isupper() or token.endswith("_t"):
                kind = "type"
            elif previous in (".", "->"):
                kind = "member"
            elif previous == "::" and after.startswith(("<", "{")):
                kind = "type"
            else:
                kind = "normal"
        colors[match.start():match.end()] = [kind] * len(token)
        previous = token
    return colors


def color(role):
    rgb = COLORS[role]
    return r"{\c&H" + rgb[4:] + rgb[2:4] + rgb[:2] + "&}"


def changed_files(git, commit):
    try:
        parent = git("rev-parse", "--verify", commit + "^1").strip()
    except subprocess.CalledProcessError:
        return git("diff-tree", "--root", "--no-commit-id", "-r", "--name-only", commit).splitlines(), None
    return git("diff", "--name-only", parent, commit).splitlines(), parent


def added_lines(git, commit, parent, path):
    if parent:
        diff = git("diff", "--no-ext-diff", "--no-textconv", "-U0", parent, commit, "--", path)
    else:
        diff = git("show", "--format=", "--root", "--no-ext-diff", "-U0", commit, "--", path)
    added = set()
    current = None
    for line in diff.splitlines():
        match = re.match(r"^@@ .* \+(\d+)(?:,\d+)? @@", line)
        if match:
            current = int(match.group(1))
        elif current is not None and line.startswith(("+", " ")):
            if line.startswith("+"):
                added.add(current)
            current += 1
    return added


def snippet(git, commit, scene):
    path = scene.get("code_path", "").strip()
    if not path:
        paths = PATHS[scene["id"]]
        commit = git("log", "--first-parent", "-1", "--format=%H", commit, "--", *paths).strip()
        if not commit:
            raise ValueError("Für diese Szene wurde noch keine passende C++-Änderung gefunden.")
        changed, parent = changed_files(git, commit)
        path = next((name for name in paths if name in changed), "")
        if not path:
            raise ValueError("Bitte eine C++-Datei für die Code-Animation auswählen.")
    else:
        _, parent = changed_files(git, commit)
    try:
        lines = git("show", f"{commit}:{path}").splitlines()
    except subprocess.CalledProcessError as error:
        raise ValueError(f"Die Code-Datei {path} fehlt in Git-Stand {commit[:7]}.") from error
    inserted = added_lines(git, commit, parent, path)
    anchor = scene.get("code_anchor", "").strip()
    if anchor:
        matches = [i for i, line in enumerate(lines) if anchor in line]
        start = next((i for i in matches if i + 1 in inserted), matches[0] if matches else -1)
        if start < 0:
            raise ValueError(f"Code-Suchtext in {path} bei {commit[:7]} nicht gefunden.")
    else:
        candidates = [i - 1 for i in sorted(inserted) if 0 < i <= len(lines)
                      and lines[i - 1].strip() and not lines[i - 1].lstrip().startswith(("//", "#", "/*", "}"))]
        if not candidates:
            raise ValueError(f"Keine hinzugefügten Code-Zeilen in {path} gefunden.")
        # Prefer changes with several consecutive executable lines.
        start = max(candidates, key=lambda i: sum(j + 1 in inserted and bool(lines[j].strip())
                                                  for j in range(i, min(i + 4, len(lines)))))
    excerpt = textwrap.dedent("\n".join(lines[start:start + scene.get("code_lines", 4)])).strip("\n")
    return {"commit": commit, "path": path, "line": start + 1, "text": excerpt}


def prepare_font(work):
    windows = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
    candidates = ((windows / "consola.ttf", "Consolas"),
                  (Path("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"), "DejaVu Sans Mono"),
                  (Path("/System/Library/Fonts/Menlo.ttc"), "Menlo"))
    for path, name in candidates:
        if path.is_file():
            fonts = work / "fonts"
            fonts.mkdir(exist_ok=True)
            shutil.copyfile(path, fonts / path.name)
            return name
    raise RuntimeError("Für die Code-Animation fehlt eine Monospace-Schrift (Consolas, DejaVu Sans Mono oder Menlo).")


def colored_prefix(line, count, colors=None):
    colors = syntax(line) if colors is None else colors
    result = []
    last = None
    for char, role in zip(line[:count], colors):
        if char == " ":
            result.append(r"\h")
            continue
        if role != last:
            result.append(color(role))
            last = role
        result.append(motion_text.escape_text(char))
    return "".join(result)


def source_rows(text, columns, first=1):
    """Keep source line numbers and syntax offsets through soft wrapping."""
    if columns < 8:
        raise ValueError("Zu wenig Platz für den Code.")
    text = text.replace("\r\n", "\n").replace("\r", "\n").expandtabs(4)
    colors = syntax(text)
    rows = []
    offset = 0
    for number, line in enumerate(text.split("\n"), first):
        indent = ""
        while len(indent) + len(line) > columns:
            limit = columns - len(indent)
            stops = [m.end() for m in re.finditer(r"\s+|[,;(]|<<|>>|\|=|=", line[:limit])
                     if m.end() > limit // 2]
            length = stops[-1] if stops else limit
            rows.append((number, indent + line[:length], ["normal"] * len(indent) + colors[offset:offset+length]))
            line = line[length:]
            offset += length
            indent, number = "    ", None
        rows.append((number, indent + line, ["normal"] * len(indent) + colors[offset:offset+len(line)]))
        offset += len(line) + 1
    return rows


def display_rows(text, columns):
    return [row for _, row, _ in source_rows(text, columns)]


def cutaway(seconds):
    start = round(min(1.0, seconds / 4) * 30) / 30
    end = round(min(start + 2.6, seconds - 0.5) * 30) / 30
    return start, end


def overlay(work, excerpt, width, height, seconds, *, native=False, interval=None):
    font = prepare_font(work)
    portrait = height > width
    unit = min(width, height) / 270
    size = round(unit * (11.5 if portrait else 11))
    x = round(unit * (28 if portrait else 24 if native else 121))
    right = width * (0.88 if portrait else 0.97)
    advance = .49 if font == "Consolas" else .55
    columns = max(12, int((right - x) / (size * advance)) - 1)
    rows = source_rows(excerpt["text"], columns, excerpt["line"])
    row_height = round(size * 1.28)
    # Reserve room for two lines of narration, even during the typing shot.
    top = round(height * (.18 if portrait else .19))
    bottom = round(height * (.56 if portrait else .73))
    visible = max(1, (bottom - top) // row_height)
    y = top + max(0, (bottom - top - min(visible, len(rows)) * row_height) // 2)
    start, end = interval or cutaway(seconds)
    events = []

    def event(layer, begin, finish, tags, content):
        if motion_text.timestamp(begin) != motion_text.timestamp(finish):
            events.append(f"Dialogue: {layer},{motion_text.timestamp(begin)},{motion_text.timestamp(finish)},Editor,,0,0,0,,{{{tags}}}{content}")

    def label(value, left, top, px, role="normal", limit=36):
        if len(value) > limit:
            value = "…" + value[1-limit:]
        event(0, start, end, rf"\an4\pos({round(left*unit)},{round(top*unit)})\fs{round(px*unit)}\q2",
              color(role) + motion_text.escape_text(value))

    file = Path(excerpt["path"]).name
    if not native:
        # The two MCP frames have a compact tab bar on phones and a project
        # rail on desktop. Only display repository-relative names.
        if portrait:
            label("FarmingGame", 22, 11, 10)
            label(file, 18, 33, 9.5, "normal", 20)
            label("C++   |   UTF-8", 15, 471, 8, "comment")
        else:
            label("FarmingGame", 18, 7.5, 8.5)
            label("CMake  /  Debug", 312, 7.5, 7.5, "comment")
            label("Project", 21, 24, 8)
            folders = Path(excerpt["path"]).parts[:-1] or ("src", "game")
            for i, folder in enumerate(("FarmingGame", *folders[-2:])):
                label(folder, 30+i*4, 40+i*14, 7.5, "normal", 14)
            label(file, 41, 86, 7, "normal", 14)
            label(file, 112, 23, 7.5, "normal", 21)
            label("CMake", 13, 264, 7, "comment")
            label("C++    UTF-8    LF    Spaces: 4", 343, 264, 7, "comment")
    # Render one row at a time. Completed rows are reused until they scroll
    # rather than duplicating the whole snippet for each character.
    typing_end = start + (end - start) * .68
    total = sum(len(row) + 1 for _, row, _ in rows)
    per_char = (typing_end - start) / total
    begins = [start]
    for _, row, _ in rows:
        begins.append(begins[-1] + (len(row) + 1) * per_char)
    begins[-1] = typing_end

    for index, (number, row, roles) in enumerate(rows):
        # Split the lifetime of each row only at a change in vertical position.
        cuts = [index] + list(range(max(index + 1, visible), min(index + visible, len(rows))))
        for n in cuts:
            slot = index - max(0, n + 1 - visible)
            top = y + row_height * slot
            until = begins[max(n+1, visible)] if max(n+1, visible) < len(rows) else end
            if number is not None:
                event(1, begins[n], until, rf"\an9\pos({x-round(9*unit)},{top+round(size*.12)})\fs{round(size*.75)}",
                      color("comment") + str(number))
            tags = rf"\an7\pos({x},{top})\fs{size}\q2"
            if n == index:
                # Quantize to actual video frames, never thousands of invisible glyph events.
                steps = max(1, min(len(row)+1, round((begins[n+1]-begins[n])*60)))
                for j in range(steps):
                    a = begins[n] + (begins[n+1]-begins[n])*j/steps
                    b = begins[n] + (begins[n+1]-begins[n])*(j+1)/steps
                    count = round(len(row) * j / steps)
                    event(2, a, b, tags, colored_prefix(row, count, roles) + color("function") + "▌")
            begin = begins[n+1] if n == index else begins[n]
            if begin < until:
                event(2, begin, until, tags, colored_prefix(row, len(row), roles))

    ass = f"""[Script Info]
ScriptType: v4.00+
PlayResX: {width}
PlayResY: {height}
WrapStyle: 2
ScaledBorderAndShadow: yes

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Editor,{font},{size},&H00DCE9F2,&H00DCE9F2,&H001E1916,&H001E1916,0,0,0,0,100,100,0,0,1,0,0,7,0,0,0,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""
    (work / "code.ass").write_text(ass + "\n".join(events) + "\n", encoding="utf-8")
    return ["ass=filename=code.ass:fontsdir=fonts"]
