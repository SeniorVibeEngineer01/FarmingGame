"""Social-video typography with ASS motion and inline emphasis."""
import math
from pathlib import Path
import re
import shutil
import unicodedata

STYLES = {
    "smooth": "Smooth · transparent einfliegende Schrift",
    "pop": "Pop · kräftig, kurze Textabschnitte",
    "cozy": "Cozy · Serifenschrift, sanftes Einfliegen",
    "static": "Ruhig · klassische Einblendung",
}
FONT_ROOT = Path(__file__).resolve().parent / "fonts"
FONTS = {
    "smooth": (FONT_ROOT / "inter" / "Inter-Bold.ttf", "Inter"),
    "pop": (FONT_ROOT / "barlow" / "BarlowCondensed-ExtraBold.ttf", "Barlow Condensed ExtraBold"),
    "cozy": (FONT_ROOT / "bree" / "BreeSerif-Regular.ttf", "Bree Serif"),
}
GOLD = r"&H6DD2FF&"
WHITE = r"&HFFFFFF&"


def prepare_font(work, style):
    target = work / "fonts"
    target.mkdir(exist_ok=True)
    source, _name = FONTS[style]
    shutil.copyfile(source, target / source.name)


def estimated_width(text, style):
    # Conservative advances for the bundled faces, in em units.
    condensed = style == "pop"
    width = 0.0
    for char in unicodedata.normalize("NFD", text):
        if unicodedata.combining(char):
            continue
        if char.isspace():
            width += 0.22
        elif char in "ilIj.,!':;|":
            width += 0.33 if condensed else 0.42
        elif char in "WwMm@%":
            width += 0.85 if condensed else 1.0
        elif char.isupper():
            width += 0.56 if condensed else 0.75
        elif char.isascii() and (char.islower() or char.isdigit()):
            width += 0.51 if condensed else 0.63
        else:
            width += 1.0
    return width


def layout(text, style, size, width, height, max_lines):
    while size >= 36:
        # ASS font sizes use the face's vertical metrics. Reserve space
        # for the measured glyph advances, the outline and the pop overshoot.
        limit = (width - 20) / (size * 0.85 * (1.08 if style == "pop" else 1.0))
        lines = []
        for paragraph in text.splitlines():
            line = ""
            for word in paragraph.split():
                candidate = f"{line} {word}" if line else word
                if line and estimated_width(candidate, style) > limit:
                    lines.append(line)
                    line = word
                else:
                    line = candidate
            lines.append(line)
        if (len(lines) <= max_lines and all(estimated_width(line, style) <= limit for line in lines)
                and len(lines) * size * 1.12 <= height):
            return lines, size
        size -= 4
    raise ValueError("Bitte den Schriftzug kürzen, damit er im sicheren Bildbereich bleibt.")


def phrase_windows(text, start, end, style):
    if not text.strip() or end <= start:
        return []
    words = text.split()
    count = min(math.ceil(len(words) / 4), max(1, int(end - start)))
    if style != "pop" or "\n" in text or count <= 1:
        return [(text, start, end)]
    result = []
    left = start
    first = 0
    size, remainder = divmod(len(words), count)
    for index in range(count):
        # Put the extra word into earlier phrases, so the first thought is clear.
        last = first + size + int(index < remainder)
        # The generated music uses half-second beats. Change phrases on them.
        right = end if index == count - 1 else round((start + (end - start) * (index + 1) / count) * 2) / 2
        result.append((" ".join(words[first:last]), left, right))
        first = last
        left = right
    return result


def escape_text(text):
    # libass supports literal escaped braces. Separate literal backslashes
    # from the following letter so that e.g. a user-entered \N stays literal.
    return text.replace("\\", "\\\u200b").replace("{", r"\{").replace("}", r"\}")


def emphasized_text(lines, highlight):
    words = [word for line in lines for word in line.split()]
    # Prefer the last content word. In short phrases it often carries the
    # payoff (Wasser, Pixelwelt, Lager), while articles and pronouns do not.
    stopwords = {"ich", "du", "er", "sie", "es", "wir", "ihr", "sich", "der", "die", "das",
                 "den", "dem", "ein", "eine", "einen", "ist", "sind", "war", "wird",
                 "haben", "hat", "und", "oder", "mit", "ohne", "auf", "ins", "von", "vom",
                 "zum", "zur", "für", "the", "and", "you", "your", "with", "for", "are"}
    key = -1
    if words and highlight:
        key = len(words) - 1
        for position in range(len(words) - 1, -1, -1):
            word = re.sub(r"\W", "", words[position]).casefold()
            if word.isdigit() or (len(word) >= 3 and word not in stopwords):
                key = position
                break
    result = []
    index = 0
    for line in lines:
        rendered = []
        for word in line.split():
            escaped = escape_text(word)
            if index == key:
                escaped = r"{\c" + GOLD + "}" + escaped + r"{\c" + WHITE + "}"
            rendered.append(escaped)
            index += 1
        result.append(" ".join(rendered))
    return r"\N".join(result)


def timestamp(seconds):
    centiseconds = round(seconds * 100)
    minutes, remaining = divmod(centiseconds, 6000)
    hours, minutes = divmod(minutes, 60)
    secs, fraction = divmod(remaining, 100)
    return f"{hours}:{minutes:02d}:{secs:02d}.{fraction:02d}"


def smooth_entry(x, y, start, end):
    # Adapt the entrance to short captions so there is time to read them.
    milliseconds = max(1, min(180, round((end - start) * 400)))
    distance = round(28 * milliseconds / 180)
    return rf"\move({x},{y + distance},{x},{y},0,{milliseconds})\fad({milliseconds},0)"


def event(role, text, start, end, style, center, top, safe_width, available_height):
    is_brand = role == "brand"
    size = {"brand": 54, "hook": 136, "scene": 112, "cta": 120}[role] if style == "pop" else {
        "brand": 48, "hook": 116, "scene": 100, "cta": 110}[role]
    lines, size = layout(text, style, size, safe_width, available_height, 1 if is_brand else 3)
    tags = rf"\an8\q2\fs{size}"
    if is_brand:
        tags += rf"\pos({center},{top})\c{GOLD}"
    elif style == "smooth":
        tags += smooth_entry(center, top, start, end)
    elif style == "pop":
        tags += (rf"\move({center},{top + 24},{center},{top},0,180)"
                 r"\fscx82\fscy82\t(0,100,0.65,\fscx108\fscy108)\t(100,220,\fscx100\fscy100)")
    else:
        tags += (rf"\move({center},{top + 36},{center},{top},0,260)"
                 r"\alpha&H38&\t(0,160,0.65,\alpha&H00&)")
    if role == "cta":
        tags += rf"\c{GOLD}"
    content = emphasized_text(lines, role in ("hook", "scene"))
    return f"Dialogue: 0,{timestamp(start)},{timestamp(end)},Caption,,0,0,0,,{{{tags}}}{content}"


def overlay(work, slots, width, height, style):
    portrait = height > width
    safe_width = int(width * (0.74 if portrait else 0.84))
    center = int(width * (0.46 if portrait else 0.5))
    brand_top = int(height * (0.15 if portrait else 0.06))
    main_top = int(height * (0.205 if portrait else 0.66))
    main_height = int(height * (0.18 if portrait else 0.27))
    _file, font = FONTS[style]
    outline = 6 if style == "pop" else 4
    bold = -1 if style == "smooth" else 0
    header = f"""[Script Info]
ScriptType: v4.00+
PlayResX: {width}
PlayResY: {height}
WrapStyle: 2
ScaledBorderAndShadow: yes

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Caption,{font},80,&H00FFFFFF,&H006DD2FF,&H00281B13,&H00281B13,{bold},0,0,0,100,100,0,0,1,{outline},3,8,0,0,0,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""
    events = []
    for role, text, start, end in slots:
        for phrase, begin, finish in phrase_windows(text, start, end, style if role == "scene" else "cozy"):
            top, available = (brand_top, 90) if role == "brand" else (main_top, main_height)
            events.append(event(role, phrase, begin, finish, style, center, top, safe_width, available))
    if not events:
        return []
    (work / "captions.ass").write_text(header + "\n".join(events) + "\n", encoding="utf-8")
    return ["ass=filename=captions.ass:fontsdir=fonts"]


def subtitle_motion(style, x, y, size, start, end, continued):
    """Emit contiguous ASS cues. Times are centiseconds, as stored by libass."""
    hold = rf"\pos({x},{y})"
    length = end - start
    if continued or style == "static" or length < 14:
        yield start, end, hold
        return
    if style == "pop":
        ms = min(170, length * 2)
        yield start, end, (hold + rf"\fad({ms // 2},0)\fscx94\fscy94"
                           rf"\t(0,{ms // 2},0.7,\fscx104\fscy104)"
                           rf"\t({ms // 2},{ms},\fscx100\fscy100)")
        return
    # Pixelart MCP / sub-entry / rise. Decelerate to rest with no bounce.
    # Very short phrases only fade, keeping most of their duration legible.
    duration = min(25 if style == "cozy" else 20, length // 4)
    if duration < 10:
        yield start, end, hold + rf"\fad({duration * 10},0)"
        return
    scale = size / 72 * (0.7 if style == "cozy" else 1) * min(1, duration / 20)
    offsets = (28, 17, 9, 4, 1, 0)
    alpha = (255, 116, 37, 0, 0, 0)
    times = [start + round(i * duration / 5) for i in range(6)]
    for i, (a, b) in enumerate(zip(times, times[1:])):
        top, bottom = (y + round(value * scale) for value in offsets[i:i + 2])
        ms = (b - a) * 10
        move = rf"\move({x},{top},{x},{bottom},0,{ms})" if top != bottom else hold
        if alpha[i]:
            move += rf"\fade({alpha[i]},{alpha[i+1]},{alpha[i+1]},0,{ms},{ms},{ms})"
        yield a, b, move
    yield times[-1], end, hold


def subtitles(work, captions, width, height, style="smooth", previous=None):
    if not captions:
        return []
    smooth = style in ("smooth", "cozy")
    font_style = style if style in FONTS else "pop"
    prepare_font(work, font_style)
    portrait = height > width
    center = round(width * (0.46 if portrait else 0.5))
    bottom = round(height * (0.68 if portrait else 0.91))
    safe_width = round(width * (0.71 if portrait else 0.80))
    _file, font = FONTS[font_style]
    bold = -1 if style == "smooth" else 0
    border = "1,4,2" if smooth else "3,7,0"
    outline_color = "&H26000000" if smooth else "&H00392810"
    shadow_color = "&H60000000" if smooth else "&H00392810"
    header = f"""[Script Info]
ScriptType: v4.00+
PlayResX: {width}
PlayResY: {height}
WrapStyle: 2
ScaledBorderAndShadow: yes

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Subtitle,{font},65,&H00FFFFFF,&H00FFFFFF,{outline_color},{shadow_color},{bold},0,0,0,100,100,0,0,{border},2,0,0,0,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""
    events = []
    ordered = sorted(((round(a * 100), round(b * 100), text) for a, b, text in captions
                      if text.strip() and round(b * 100) > round(a * 100)), key=lambda cue: cue[0])
    for index, (start, end, text) in enumerate(ordered):
        # A newer caption replaces the previous one, even with overlapping
        # word timings from a transcription.
        if index + 1 < len(ordered):
            end = min(end, ordered[index + 1][0])
        if end <= start:
            continue
        size = (72 if portrait else 64) if smooth else (65 if portrait else 57)
        lines, size = layout(text, font_style, size, safe_width, 165, 2)
        content = r"\N".join(escape_text(line) for line in lines)
        # A phrase spanning two gameplay cuts stays in place at the cut.
        continued = previous and start == 0 and any(
            round((b - previous["seconds"]) * 100) == 0 and old == text
            for _, b, old in previous.get("subtitles", []))
        for a, b, tags in subtitle_motion(style, center, bottom, size, start, end, continued):
            events.append(f"Dialogue: 0,{timestamp(a/100)},{timestamp(b/100)},Subtitle,,0,0,0,,"
                          rf"{{\an2{tags}\fs{size}\q2}}{content}")
    (work / "subtitles.ass").write_text(header + "\n".join(events) + "\n", encoding="utf-8")
    return ["ass=filename=subtitles.ass:fontsdir=fonts"]
