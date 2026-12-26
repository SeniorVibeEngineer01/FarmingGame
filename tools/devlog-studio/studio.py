"""Git suggestions and deterministic gameplay video export."""
import copy
from array import array
import json
import math
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import tempfile
import textwrap
import warnings
import wave

import motion_text
import music
import voice
import history
import code_motion
import clion_capture

ROOT = Path(__file__).resolve().parents[2]
FPS = 60
FORMATS = {"16x9": (1920, 1080), "9x16": (1080, 1920)}
SCENES = {
    "world": ("Weltkarte", "Ein Blick auf die Weltkarte", 5),
    "terrain": ("Isometrisches Terrain", "Die generierte Landschaft", 5),
    "camp": ("Lager", "Das Lager und seine Bewohner", 5),
    "jump": ("Sprung", "Die Sprunganimation in Aktion", 4),
    "swim": ("Ufer und Schwimmen", "Vom Ufer ins Wasser", 5),
}
MAP_VIEWS = {"color": "Karte", "height": "Höhenwerte", "reveal": "Regionen einfärben", "overview": "Übersicht und Detail"}
RULES = {
    "world": (r"world_(model|renderer|scene)|water_surface|tile_renderer",
              r"world map|terrain|river|water|wasser|landscape"),
    "camp": (r"iso_bases|strategy_(atlas|sprites|campaign)|skeleton_encounter|camp_|unit_sprites",
             r"camp|lager|building|combat|enemy|unit"),
    "jump": (r"character_animation|character_pose|character_pixels|player\.cpp",
             r"jump|sprung|landing|airborne"),
    "swim": (r"swim|water_particles", r"swim|shore|water entry|schwimm|ufer|diving"),
}


VIDEO_STYLES = {"social": "Social Short · Gameplay ab Sekunde 0",
                "classic": "Klassischer Devlog · mit Titelkarte"}
DEFAULT_BRAND = "FarmingGame"
DEFAULT_HOOK = "Ich baue meine eigene Pixelwelt"
DEFAULT_CTA = "Würdest du das spielen?"
HOOKS = {
    "world": ("Eine ganze Welt aus Pixeln", "Wo würdest du dein Lager bauen?"),
    "terrain": ("So entsteht meine Pixelwelt", "Wie sieht die Welt dahinter aus?"),
    "camp": ("So entsteht mein Pixel-Lager", "Was fehlt meinem Lager noch?"),
    "jump": ("So springt mein Pixelheld", "Wie fühlt sich dieser Sprung an?"),
    "swim": ("Kann mein Pixelheld schwimmen?", "Dieses Detail macht Wasser lebendig"),
}


def new_project():
    return {"title": "FarmingGame – Devlog", "base": "HEAD^", "end": "HEAD",
            "last_export": "", "style": "social", "text_style": "smooth", "brand": DEFAULT_BRAND,
            "hook": DEFAULT_HOOK, "cta": DEFAULT_CTA,
            "voice_enabled": False, "voice_engine": voice.DEFAULT_ENGINE, "voice_seed": 42, "voice_delivery": "natural",
            "drama_voice": voice.drama_voice({}),
            "music_style": "cozy", "music_seed": secrets.randbits(32), "scenes": [
                {"id": "swim", "text": "Vom Ufer direkt ins Wasser", "seconds": 4, "voice": voice.SUGGESTIONS["swim"]},
                {"id": "jump", "text": "Handgezeichnete Sprunganimation", "seconds": 3, "voice": voice.SUGGESTIONS["jump"]},
                {"id": "camp", "text": "Ein eigenes Lager voller Leben", "seconds": 4, "voice": voice.SUGGESTIONS["camp"]},
                {"id": "world", "text": "Eine Welt zum Erkunden", "seconds": 3, "voice": voice.SUGGESTIONS["world"]},
            ]}


def title_duration(project):
    return 0 if project.get("style") == "social" else 2


def video_duration(project):
    return title_duration(project) + sum(scene["seconds"] for scene in project["scenes"])


def scene_offset(project, index):
    return title_duration(project) + sum(scene["seconds"] for scene in project["scenes"][:index])


def suggested_hook(scene_id, current):
    options = HOOKS[scene_id]
    return options[1] if current == options[0] else options[0]


def post_text(project):
    lead = project.get("hook", "").strip() if project.get("style") == "social" else project["title"].strip()
    brand = project.get("brand", DEFAULT_BRAND).strip()
    captions = [scene["text"].strip() for scene in project["scenes"] if scene["text"].strip()]
    parts = [lead, brand, " · ".join(captions), project.get("cta", "").strip(),
             "#gamedev #indiegame #pixelart #devlog #farminggame"]
    if project.get("voice_enabled") and project.get("voice_engine", voice.DEFAULT_ENGINE) == "drama" and voice.drama_voice(project) == "streamer":
        parts.insert(-1, "AI-generated narration · voice reference: AlephTTS-data")
    return "\n\n".join(part for part in parts if part)


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args],
                                   stderr=subprocess.PIPE, encoding="utf-8", errors="replace")


def revision(ref):
    return git("rev-parse", "--verify", "--end-of-options", ref + "^{commit}").strip()


def world_history_project(end="HEAD"):
    finish = revision(end)
    milestones = history.world_milestones(git, finish)
    if not milestones:
        raise ValueError("In diesem Git-Stand wurde noch keine Weltgenerierung gefunden.")
    stages = [
        ("noise", "world", "PERLIN NOISE", "It all started with a noise map. I used Perlin noise to turn different heights into oceans, forests, and mountains.", 7,
         "map.h", "double height = perlin.normalizedOctave2D_01", 1),
        ("tiles", "terrain", "ISOMETRIC TILES", "Next, I made those pixels into isometric tiles.", 4,
         "src/game/view/tile_renderer.h", "float worldX = (tx - ty)", 2),
        ("seed", "terrain", "EACH TILE A SEED", "Every selected map tile became a seed for its own terrain.", 4,
         "src/game/model/tile_model.h", "WORLD_SEED |= (static_cast<std::uint64_t>(selection.x)", 3),
        ("rivers", "world", "RIVERS FLOW DOWNHILL", "I added rivers that follow the slope of the land,", 3,
         "src/game/model/world_model.h", "downstream[next] = cell;", 2),
        ("water", "world", "LIVING WATER", "and then animated the water. [chuckle] It's starting to feel alive. Where would you build your farm?", 7,
         "src/game/view/world_renderer.h", "waterTime += std::max", 3),
    ]
    project = new_project()
    project.update(title="How I built my pixel world", base=next(iter(milestones.values())), end=finish,
                   brand=DEFAULT_BRAND, hook="HOW MY PIXEL WORLD BEGAN", cta="Where would you build?",
                   voice_enabled=True, voice_seed=2026, voice_continuous=True, voice_delivery="natural",
                   music_seed=571390, music_style="cozy", scenes=[])
    intro_id = "terrain" if "tiles" in milestones else "world"
    project["scenes"].append({"id": intro_id, "revision": finish, "text": "FROM PIXELS TO A WORLD",
                             "seconds": 3, "voice": "This is the world I've been building."})
    for key, scene_id, caption, line, seconds, path, anchor, code_lines in stages:
        if key not in milestones:
            continue
        commit = milestones[key]
        project["scenes"].append({"id": scene_id, "revision": commit, "text": caption,
                                  "seconds": seconds, "voice": line, "code_enabled": True,
                                  "code_path": path, "code_anchor": anchor, "code_lines": code_lines,
                                  "evidence": git("show", "-s", "--format=%h %s", commit).strip()})
    return project


def suggestions(base, end):
    start, finish = revision(base), revision(end)
    paths = git("diff", "--name-only", "-z", start, finish).strip("\0").split("\0")
    matched = {}
    unmatched = []
    for path in filter(None, paths):
        if not path.startswith(("src/", "assets/", "tools/draw_", "tools/character_")):
            unmatched.append(path)
            continue
        commits = git("log", "--format=%h %s", start + ".." + finish, "--", path).strip()
        diff = git("diff", "--no-ext-diff", "--no-textconv", "-U0", start, finish, "--", path)
        changed = "\n".join(line[1:] for line in diff.splitlines()
                            if line.startswith(("+", "-")) and not line.startswith(("+++", "---")))
        found = False
        for key, (path_pattern, keywords) in RULES.items():
            direct = re.search(path_pattern, path, re.I)
            thematic = re.search(keywords, commits + "\n" + changed, re.I)
            if ((direct and key in ("world", "camp", "swim")) or
                    (direct and thematic) or
                    (key == "swim" and thematic and re.search(r"player|character|tile_scene|water", path))):
                found = True
                matched.setdefault(key, []).append(path + ("\n" + commits if commits else ""))
        if not found:
            unmatched.append(path)
    return [{"id": key, "text": SCENES[key][1], "seconds": SCENES[key][2], "voice": voice.SUGGESTIONS[key],
             "evidence": "\n\n".join(evidence)} for key, evidence in matched.items()], unmatched


def default_build():
    candidates = [
        ROOT / "cmake-build-release/windows-native/Release/FarmingGame.exe",
        ROOT / "cmake-build-release/FarmingGame.exe",
        ROOT / "cmake-build-release/FarmingGame",
        ROOT / "build/FarmingGame",
        ROOT / "cmake-build-debug/FarmingGame",
    ]
    return str(next((path for path in candidates if path.is_file()), candidates[0]))


def save_project(path, project):
    path = Path(path)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent,
                                         delete=False) as file:
            temporary = Path(file.name)
            json.dump(project, file, ensure_ascii=False, indent=2)
            file.write("\n")
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def validate(project):
    if not isinstance(project["title"], str) or not project["title"].strip():
        raise ValueError("Bitte einen Titel eingeben.")
    if project.get("style", "classic") not in VIDEO_STYLES:
        raise ValueError("Unbekannter Video-Stil.")
    if project.get("text_style", "smooth") not in motion_text.STYLES:
        raise ValueError("Unbekannter Schriftstil.")
    if project.get("music_style", "off") not in music.STYLES:
        raise ValueError("Unbekannter Musikstil.")
    if not isinstance(project.get("music_seed", 0), int) or not 0 <= project.get("music_seed", 0) < 2**32:
        raise ValueError("Der Musik-Seed muss eine ganze Zahl zwischen 0 und 4294967295 sein.")
    for key in ("brand", "hook", "cta"):
        if not isinstance(project.get(key, ""), str):
            raise ValueError("Ungültiger Schriftzug in der Projektdatei.")
    if not project["scenes"]:
        raise ValueError("Bitte mindestens eine Szene hinzufügen.")
    for scene in project["scenes"]:
        if scene["id"] not in SCENES or not isinstance(scene["text"], str):
            raise ValueError("Ungültige Szene in der Projektdatei.")
        if not isinstance(scene.get("revision", ""), str):
            raise ValueError("Ungültiger Git-Stand in der Szene.")
        if scene.get("map_view", "color") not in MAP_VIEWS or (
                scene.get("map_view", "color") != "color" and scene["id"] != "world"):
            raise ValueError("Ungültige Weltkartenansicht.")
        if not isinstance(scene.get("code_enabled", False), bool) or any(
                not isinstance(scene.get(key, ""), str) for key in ("code_path", "code_anchor")):
            raise ValueError("Ungültige Einstellungen für die Code-Animation.")
        if type(scene.get("code_lines", 4)) is not int or not 1 <= scene.get("code_lines", 4) <= 8:
            raise ValueError("Code-Animationen können 1 bis 8 Quellcodezeilen enthalten.")
        if not isinstance(scene["seconds"], int) or not 3 <= scene["seconds"] <= 30:
            raise ValueError("Szenendauer muss zwischen 3 und 30 Sekunden liegen.")
        captions = scene.get("subtitles", [])
        if not isinstance(captions, list):
            raise ValueError("Ungültige Untertitel.")
        for caption in captions:
            if (not isinstance(caption, (list, tuple)) or len(caption) != 3 or
                    any(type(value) not in (int, float) for value in caption[:2]) or
                    not 0 <= caption[0] < caption[1] <= scene["seconds"] or not isinstance(caption[2], str)):
                raise ValueError("Ungültige Untertitel-Zeitmarke.")
    voice.validate(project)


class Cancelled(Exception):
    pass


def run_process(args, cwd, cancel):
    if cancel.is_set():
        raise Cancelled()
    with tempfile.TemporaryFile() as log:
        process = subprocess.Popen([str(arg) for arg in args], cwd=cwd,
                                   stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            while process.poll() is None:
                if cancel.wait(0.1):
                    raise Cancelled()
            if process.returncode:
                log.seek(0)
                detail = log.read().decode("utf-8", errors="replace")[-2000:]
                raise RuntimeError(f"{Path(args[0]).name} (Code {process.returncode})\n{detail}")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()


def find_font(bold=False):
    windows = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
    regular = (windows / "arial.ttf", Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
               Path("/System/Library/Fonts/Supplemental/Arial.ttf"))
    preferred = (windows / "arialbd.ttf", Path("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"),
                 Path("/System/Library/Fonts/Supplemental/Arial Bold.ttf")) if bold else ()
    for path in (*preferred, *regular):
        if path.is_file():
            return path
    raise RuntimeError("Schriftart Arial oder DejaVu Sans fehlt.")


def prepare_fonts(work, project):
    if project.get("style") != "social":
        shutil.copyfile(find_font(), work / "font.ttf")
    elif project.get("text_style", "smooth") == "static":
        shutil.copyfile(find_font(bold=True), work / "bold.ttf")
    else:
        motion_text.prepare_font(work, project.get("text_style", "smooth"))


def find_ffmpeg():
    local_ffmpeg = Path(__file__).resolve().parent / "bin" / ("ffmpeg.exe" if os.name == "nt" else "ffmpeg")
    ffmpeg = str(local_ffmpeg) if local_ffmpeg.is_file() else shutil.which("ffmpeg")
    if not ffmpeg:
        raise ValueError("FFmpeg fehlt. Bitte in den Studio-Ordner bin legen oder zum PATH hinzufügen.")
    return ffmpeg


def dependencies(build, project=None):
    build = Path(build).expanduser().resolve()
    if not build.is_file():
        raise ValueError("Spiel-EXE fehlt. Bitte den aktuellen Build erstellen und auswählen.")
    ffmpeg = find_ffmpeg()
    # Old builds either reject the capability probe or start their normal game loop.
    try:
        probe = subprocess.run([str(build), "--capture-scene", "--supports-smooth-capture"], cwd=build.parent,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               timeout=3, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    except subprocess.TimeoutExpired:
        raise ValueError("Der Spiel-Build unterstützt den Aufnahmemodus noch nicht. Bitte neu bauen.") from None
    if probe.returncode != 0:
        raise ValueError("Der Spiel-Build unterstützt den Aufnahmemodus nicht. Bitte neu bauen.")
    filters = ["drawtext"]
    if project and ((project.get("style") == "social" and project.get("text_style", "smooth") != "static") or
                    any(scene.get("code_enabled", False) or scene.get("subtitles") for scene in project["scenes"])):
        filters.append("ass")
    encoders = ["libx264"]
    if project and (project.get("music_style", "off") != "off" or project.get("voice_enabled", False)):
        encoders.append("aac")
    for flag, required in (("-filters", filters), ("-encoders", encoders)):
        listing = subprocess.check_output([ffmpeg, "-hide_banner", flag],
                                          stderr=subprocess.STDOUT, text=True,
                                          creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        for name in required:
            if not re.search(r"\b" + name + r"\b", listing):
                raise ValueError(f"FFmpeg unterstützt {name} nicht. Bitte einen vollständigen Build installieren.")
    return build, ffmpeg


def overlay(work, text, format_id, title=False):
    width, height = FORMATS[format_id]
    size = 72 if title else 56
    max_lines = 5 if title else 4
    while True:
        columns = max(8, int(width * 0.82 / (size * 0.85)))
        lines = [line for paragraph in text.splitlines()
                 for line in (textwrap.wrap(paragraph, columns) or [""])]
        if len(lines) <= max_lines or size <= 24:
            break
        size -= 4
    if len(lines) > max_lines:
        raise ValueError("Der Text ist zu lang für die Einblendung.")

    # Draw individual lines at fixed intervals. Font line metrics vary between
    # FFmpeg builds and otherwise produce different spacing on Windows and Linux.
    line_height = int(size * 1.25)
    padding = 22
    block_height = len(lines) * line_height + 2 * padding
    top = (height - block_height) // 2 if title else height - height // 10 - block_height
    filters = []
    if not title and len(lines) > 1:
        box_width = int(width * 0.88)
        filters.append(f"drawbox=x={(width - box_width) // 2}:y={top}:"
                       f"w={box_width}:h={block_height}:color=0x131b28@0.85:t=fill")
    for index, line in enumerate(lines):
        if not line:
            continue
        filename = f"caption-{index}.txt"
        (work / filename).write_text(line, encoding="utf-8")
        y = top + padding + index * line_height
        draw = (f"drawtext=fontfile=font.ttf:textfile={filename}:expansion=none:"
                f"fontsize={size}:fontcolor=white:x=(w-tw)/2:y={y}+({line_height}-th)/2")
        if not title and len(lines) == 1:
            draw += ":box=1:boxcolor=0x131b28@0.85:boxborderw=22"
        filters.append(draw)
    return ",".join(filters)


def social_text(work, text, prefix, safe_width, center, top, size, lines_limit, color, start, end):
    if not text.strip() or end <= start:
        return []
    while True:
        columns = max(6, int(safe_width / (size * 0.85)))
        lines = [line for paragraph in text.splitlines()
                 for line in (textwrap.wrap(paragraph, columns, break_long_words=False,
                                             break_on_hyphens=False) or [""])]
        if len(lines) <= lines_limit and all(len(line) <= columns for line in lines):
            break
        if size <= 36:
            raise ValueError("Bitte den Schriftzug kürzen, damit er im sicheren Bildbereich bleibt.")
        size -= 4
    spacing = int(size * 1.15)
    filters = []
    for index, line in enumerate(lines):
        if not line:
            continue
        filename = f"{prefix}-{index}.txt"
        (work / filename).write_text(line, encoding="utf-8")
        y = top + index * spacing
        filters.append(
            f"drawtext=fontfile=bold.ttf:textfile={filename}:expansion=none:"
            f"fontsize={size}:fontcolor={color}:borderw=5:bordercolor=0x131b28:"
            f"shadowcolor=0x131b28:shadowx=0:shadowy=3:"
            f"x={center}-tw/2:y={y}+({spacing}-th)/2:"
            f"enable='gte(t,{start:.3f})*lt(t,{end:.3f})'"
        )
    return filters


def social_overlay(work, scene, format_id, project, index):
    width, height = FORMATS[format_id]
    portrait = format_id == "9x16"
    # Leave space for the UI along the top, right and lower edge of vertical feeds.
    safe_width = int(width * (0.74 if portrait else 0.84))
    center = int(width * (0.46 if portrait else 0.5))
    brand_top = int(height * (0.15 if portrait else 0.06))
    main_top = int(height * (0.205 if portrait else 0.66))
    seconds = scene["seconds"]
    timed = any(item.get("subtitles") for item in project["scenes"])
    first = index == 0
    last = index == len(project["scenes"]) - 1
    hook = project.get("hook", DEFAULT_HOOK) if first and not timed else ""
    cta = project.get("cta", DEFAULT_CTA) if last and not timed else ""
    headline = "" if timed else scene["text"]
    each_end = seconds / 3 if first and last and hook.strip() and cta.strip() else seconds * 0.6
    style = project.get("text_style", "smooth")
    if style != "static":
        # Match the half-second beat grid of the studio soundtrack.
        each_end = int(each_end * 2) / 2
        hook_end = min(2.0, each_end) if hook.strip() else 0.0
        cta_start = seconds - min(2.0, each_end) if cta.strip() else seconds
        slots = [
            ("brand", project.get("brand", DEFAULT_BRAND), 0, seconds),
            ("hook", hook, 0, hook_end),
            ("scene", headline, hook_end, cta_start),
            ("cta", cta, cta_start, seconds),
        ]
        return motion_text.overlay(work, slots, width, height, style)
    hook_end = min(1.9, each_end) if hook.strip() else 0.0
    cta_start = seconds - min(2.2, each_end) if cta.strip() else seconds
    filters = social_text(work, project.get("brand", DEFAULT_BRAND), "brand", safe_width, center,
                          brand_top, 44, 1, "0xffd26d", 0, seconds)
    filters += social_text(work, hook, "hook", safe_width, center, main_top,
                           84, 3, "white", 0, hook_end)
    filters += social_text(work, headline, "scene", safe_width, center, main_top,
                           68, 3, "white", hook_end, cta_start)
    filters += social_text(work, cta, "cta", safe_width, center, main_top,
                           76, 3, "0xffd26d", cta_start, seconds)
    return filters


def render_music(project, output, cancel):
    style = project.get("music_style", "off")
    if style == "off":
        return False

    def check_cancel():
        if cancel.is_set():
            raise Cancelled()

    cuts = [scene_offset(project, i) for i in range(len(project["scenes"]))]
    music.generate(output, video_duration(project), style, project.get("music_seed", 0),
                   [cut for cut in cuts if cut > 0], check_cancel)
    return True


def wav_duration(path):
    with wave.open(str(path), "rb") as audio:
        return audio.getnframes() / audio.getframerate()


def tempo_filters(factor):
    filters = []
    while factor < 0.5:
        filters.append("atempo=0.5")
        factor *= 2
    while factor > 2:
        filters.append("atempo=2")
        factor /= 2
    filters.append(f"atempo={factor:.8f}")
    return filters


def meme_voice_filters(intensity):
    if not intensity:
        return []
    strength = intensity / 100
    # Drive a compressed, bass-heavy voice into a hard clipper, then tame
    # its output level so the distortion remains audible in the final mix.
    return ["aresample=48000", "aformat=sample_fmts=fltp",
            f"bass=f=160:g={11 * strength:.3f}",
            f"equalizer=f=1800:t=o:w=2:g={3 * strength:.3f}",
            f"acompressor=threshold=0.15:ratio={1 + 11 * strength:.3f}:attack=2:release=65:makeup={1 + 1.5 * strength:.3f}",
            f"volume={1 + 17 * strength ** 2:.3f}",
            "asoftclip=type=hard:threshold=0.75:oversample=2",
            "highpass=f=55",
            f"lowpass=f={16000 - 8500 * strength:.0f}",
            f"loudnorm=I={-16 + 4 * strength:.2f}:LRA=7:TP=-3",
            "aresample=48000", "alimiter=limit=0.78:level=0:latency=1"]


def vowel_region(path):
    """Keep the longest voiced part of a standalone exclamation."""
    with wave.open(str(path), "rb") as audio:
        frame_count, rate = audio.getnframes(), audio.getframerate()
        step = rate // 50
        levels = []
        while samples := audio.readframes(step):
            values = array("h", samples)
            levels.append(math.sqrt(sum(value * value for value in values) / len(values)))
    threshold = max(levels, default=0) * 0.025
    voiced = [index for index, value in enumerate(levels) if value > threshold]
    if not voiced:
        return 0, frame_count / rate
    regions = []
    start = end = voiced[0]
    for index in voiced[1:]:
        if index - end > 2:
            regions.append((start, end))
            start = index
        end = index
    regions.append((start, end))
    start, end = max(regions, key=lambda pair: pair[1] - pair[0])
    return max(0, (start - 1) * step / rate), min(frame_count / rate, (end + 2) * step / rate)


def prepare_voice(source, output, scene, ffmpeg, work, cancel, fit_scene=True):
    trimmed = work / "voice-trimmed.wav"
    silence = "silenceremove=start_periods=1:start_duration=0.015:start_threshold=-48dB"
    scream = voice.standalone_scream(scene.get("voice", ""))
    vowel = voice.vowel_duration(scene.get("voice", ""))
    natural = scene.get("voice_natural") and not (scream or vowel or scene.get("voice_meme", 0))
    if natural:
        # Preserve quiet syllables, breaths and a short lead-in to the first word.
        silence = "silenceremove=start_periods=1:start_duration=0.015:start_threshold=-60dB:start_silence=0.07"
    # Subsonic offsets should not consume the clipper's available headroom.
    clean = "highpass=f=55," if scream or scene.get("voice_meme", 0) or scene.get("voice_natural") else ""
    run_process([ffmpeg, "-y", "-i", source, "-af", f"{clean}{silence},areverse,{silence},areverse",
                 "-ar", "48000", "-ac", "2", "-c:a", "pcm_s16le", trimmed], work, cancel)
    duration = wav_duration(trimmed)
    if duration < 0.08:
        raise ValueError("Die generierte Stimme war zu leise oder leer. Bitte einen anderen Seed testen.")
    filters = []
    hold = float(scene.get("voice_hold", 0))
    if vowel or scream:
        start, end = vowel_region(trimmed)
        if scream:
            # Keep one reaction at a natural speed before lengthening it.
            end = min(end, start + (hold or 2.5))
        duration = end - start
        filters += [f"atrim=start={start:.6f}:end={end:.6f}", "asetpts=PTS-STARTPTS"]
    target = hold or max(duration, vowel)
    if fit_scene:
        available = scene["seconds"] - 0.08
        if target > available:
            max_tempo = 1.12 if scene.get("voice_natural") else 1.35
            if scene.get("voice_hold", 0) or vowel or duration / available > max_tempo:
                raise ValueError(f"Voiceover für {SCENES[scene['id']][0]} benötigt {target:.1f} s. "
                                 "Bitte die Szene verlängern oder den Sprechtext kürzen.")
            target = available
    if abs(target - duration) > 0.01:
        available_filters = subprocess.check_output([ffmpeg, "-hide_banner", "-filters"], stderr=subprocess.STDOUT,
                                                    text=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        if (vowel or scream) and re.search(r"\brubberband\b", available_filters):
            filters.append(f"rubberband=tempo={duration / target:.8f}:transients=smooth:detector=soft:formant=preserved")
        else:
            filters += tempo_filters(duration / target)
    if natural:
        # Adjust the entire recording by one gain, retaining its original dynamics.
        with wave.open(str(trimmed), "rb") as audio:
            peak = 1
            levels = []
            while samples := audio.readframes(audio.getframerate() // 50):
                values = array("h", samples)
                peak = max(peak, max(map(abs, values)))
                levels.append(sum(value * value for value in values) / len(values))
        threshold = max(levels, default=0) * 0.01
        active = [level for level in levels if level >= threshold]
        rms = math.sqrt(sum(active) / len(active)) if active else 1
        gain = min(32768 * 10 ** (-19 / 20) / max(rms, 1),
                   32768 * 10 ** (-2 / 20) / peak, 4)
        filters.append(f"volume={gain:.6f}")
    else:
        filters.append("loudnorm=I=-16:LRA=11:TP=-2")
    filters += meme_voice_filters(scene.get("voice_meme", 0))
    filters += [f"afade=t=in:st=0:d={0.005 if natural else 0.015}",
                f"afade=t=out:st={max(0, target - 0.045):.6f}:d=0.045",
                "aresample=48000", f"apad=whole_len={round(target * 48000)}", f"atrim=end_sample={round(target * 48000)}"]
    run_process([ffmpeg, "-y", "-i", trimmed, "-af", ",".join(filters), "-ar", "48000", "-ac", "2",
                 "-c:a", "pcm_s16le", output], work, cancel)


def narration_scenes(project, only_index=None):
    natural = voice.delivery(project) == "natural"
    if project.get("voice_continuous", False):
        text = " ".join(scene.get("voice", "").strip() for scene in project["scenes"] if scene.get("voice", "").strip())
        if not text:
            return []
        seconds = video_duration(project) - title_duration(project)
        return [(0, {"id": project["scenes"][0]["id"], "voice": text, "seconds": seconds,
                     "voice_hold": 0 if natural else seconds - 0.16, "voice_natural": natural})]
    return [(index, dict(scene, voice_natural=natural)) for index, scene in enumerate(project["scenes"])
            if scene.get("voice", "").strip() and (only_index is None or index == only_index)]


def voice_preview(project, index, output, cancel):
    scenes = narration_scenes(project, index)
    if not scenes:
        raise ValueError("Bitte einen englischen Sprechtext eingeben.")
    index, scene = scenes[0]
    with tempfile.TemporaryDirectory(prefix="devlog-voice-") as directory:
        work = Path(directory)
        samples = voice.generate([(index, scene)], project.get("voice_seed", 42),
                                 project.get("voice_engine", voice.DEFAULT_ENGINE), work, run_process, cancel,
                                 voice.delivery(project), voice.drama_voice(project))
        prepare_voice(samples[index], output, scene, find_ffmpeg(), work, cancel, fit_scene=False)


def render_audio(project, output, ffmpeg, work, cancel, progress, only_index=None):
    scenes = narration_scenes(project, only_index) if project.get("voice_enabled", False) else []
    if not scenes:
        return render_music(project, output, cancel)
    progress(0, 1, "Englisches Voiceover wird lokal generiert")
    samples = voice.generate(scenes, project.get("voice_seed", 42), project.get("voice_engine", voice.DEFAULT_ENGINE),
                             work, run_process, cancel, voice.delivery(project), voice.drama_voice(project))
    narration = work / "narration.wav"
    rate = 48000
    cursor = 0
    with wave.open(str(narration), "wb") as track:
        track.setparams((2, 2, rate, 0, "NONE", "not compressed"))
        for index, scene in scenes:
            clip = work / f"voice-{index}.wav"
            prepare_voice(samples[index], clip, scene, ffmpeg, work, cancel)
            start = round((scene_offset(project, index) + 0.04) * rate)
            track.writeframesraw(bytes((start - cursor) * 4))
            with wave.open(str(clip), "rb") as audio:
                track.writeframesraw(audio.readframes(audio.getnframes()))
                cursor = start + audio.getnframes()
        track.writeframesraw(bytes((video_duration(project) * rate - cursor) * 4))
    soundtrack = work / "background-music.wav"
    if render_music(project, soundtrack, cancel):
        limit = "0.88:level=0" if any(scene.get("voice_meme", 0) for _, scene in scenes) else "0.95"
        music_fade = ",afade=t=in:st=0:d=0.3" if voice.delivery(project) == "natural" else ""
        run_process([ffmpeg, "-y", "-i", soundtrack, "-i", narration, "-filter_complex",
                     f"[1:a]asplit=2[side][speech];[0:a]volume=0.65{music_fade}[music];"
                     "[music][side]sidechaincompress=threshold=0.025:ratio=8:attack=10:release=250[duck];"
                     f"[duck][speech]amix=inputs=2:duration=longest:normalize=0,alimiter=limit={limit}:latency=1,"
                     f"apad=whole_len={video_duration(project) * rate},atrim=end_sample={video_duration(project) * rate}",
                     "-ar", "48000", "-ac", "2", "-c:a", "pcm_s16le", output], work, cancel)
    else:
        os.replace(narration, output)
    return True


def audio_arguments(soundtrack, project, offset=0):
    if soundtrack is None:
        return ["-c", "copy"]
    inputs = (["-ss", str(offset)] if offset else []) + ["-i", soundtrack]
    metadata = f"Locally synthesized music; style={project.get('music_style', 'off')}; seed={project.get('music_seed', 0)}"
    if project.get("voice_enabled"):
        engine = project.get("voice_engine", voice.DEFAULT_ENGINE)
        metadata += f"; AI-generated local voiceover={engine}"
        if engine == "drama" and voice.drama_voice(project) == "streamer":
            metadata += "; Reference: AlephTTS-data (CC0)"
    return [*inputs, "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy",
            "-c:a", "aac", "-b:a", "192k", "-shortest",
            "-metadata", f"comment={metadata}"]


def editor_filters(work, excerpt, width, height, seconds, cancel, filters=(), subtitles=(),
                   *, interval=None, use_clion=True):
    """Composite the full editor window once, then type and caption at video resolution."""
    start, end = interval or code_motion.cutaway(seconds)
    frame = None
    clion = clion_capture.executable() if use_clion else None
    if clion:
        try:
            frame = clion_capture.capture(clion, Path(excerpt["path"]).name, height > width, cancel)
        except InterruptedError:
            raise Cancelled() from None
        except (RuntimeError, OSError, TypeError) as error:
            warnings.warn(f"CLion-Aufnahme fehlgeschlagen, verwende Studio-Editor: {error}")
    native = frame is not None
    if not native:
        frame = Path(__file__).with_name("ide-tall.png" if height > width else "ide-wide.png")
    code = code_motion.overlay(work, excerpt, width, height, seconds, native=native, interval=(start, end))
    background = ",".join(filters) or "null"
    layers = ",".join([*code, *subtitles])
    scale = "lanczos" if native else "neighbor"
    # Repeat only the static plate, never the final composited gameplay frame.
    graph = (f"[0:v]{background}[game];[1:v]scale={width}:{height}:flags={scale},setsar=1[ide];"
             f"[game][ide]overlay=0:0:enable='gte(t,{start})*lt(t,{end})',{layers}[out]")
    return ["-i", frame, "-filter_complex", graph, "-map", "[out]"], native


def editor_preview(excerpt, captions, format_id, seconds, output, cancel, *, use_clion=True, style="smooth"):
    """Render a silent, standalone sample without a game build or voice model."""
    width, height = FORMATS[format_id]
    ffmpeg = find_ffmpeg()
    with tempfile.TemporaryDirectory(prefix="devlog-editor-") as directory:
        work = Path(directory)
        subtitles = motion_text.subtitles(work, captions, width, height, style)
        filters, native = editor_filters(work, excerpt, width, height, seconds, cancel, subtitles=subtitles,
                                         interval=(0, seconds), use_clion=use_clion)
        run_process([ffmpeg, "-y", "-f", "lavfi", "-i", f"color=s={width}x{height}:r={FPS}:d={seconds}",
                     *filters, *encoding(), Path(output).resolve()], work, cancel)
    return "clion" if native else "studio"


def encode_clip(build, ffmpeg, work, scene, format_id, output, cancel, project=None, index=0):
    width, height = FORMATS[format_id]
    raw = work / "capture.rgba"
    # The game waits 0.4 seconds before a jump or shore entry. Pre-roll that
    # time in social clips, so the first frame already leads into the action.
    social = project and project.get("style") == "social"
    preroll = FPS * 2 // 5 if social and scene["id"] in ("jump", "swim") and scene["seconds"] < 30 else 0
    frames = FPS * scene["seconds"] + preroll
    commit = None
    map_view = scene.get("map_view", "color")
    capture_scene = scene["id"] if map_view == "color" else f"world-{map_view}"
    if scene.get("revision") or scene["id"] == "terrain" or map_view != "color":
        commit = revision(scene.get("revision") or (project or {}).get("end", "HEAD"))
        if map_view != "color" and "heightLevel" not in history.file_at(git, commit, "map.h"):
            raise ValueError("Diese Ansicht benötigt den ursprünglichen Map-Stand mit gespeicherten Höhenwerten.")
        build = history.capture_build(build, commit, scene["id"], run_process, cancel)
    try:
        run_process([build, "--capture-scene", capture_scene, width, height, frames, raw, FPS],
                    build.parent, cancel)
        if raw.stat().st_size != width * height * 4 * frames:
            raise RuntimeError("Die Aufnahme enthält nicht alle erwarteten Bilder.")
        filters = []
        if social:
            filters = social_overlay(work, scene, format_id, project, index)
        elif scene["text"].strip() and not any(item.get("subtitles") for item in (project or {"scenes": [scene]})["scenes"]):
            filters.append(overlay(work, scene["text"], format_id))
        previous = project["scenes"][index - 1] if project and index > 0 else None
        subtitle_filter = motion_text.subtitles(work, scene.get("subtitles", []), width, height,
                                                (project or {}).get("text_style", "smooth"), previous)
        video_filter = ["-vf", ",".join(filters + subtitle_filter)] if filters or subtitle_filter else []
        if scene.get("code_enabled", False):
            code_commit = commit or revision((project or {}).get("end", "HEAD"))
            excerpt = code_motion.snippet(git, code_commit, scene)
            video_filter, _ = editor_filters(work, excerpt, width, height, scene["seconds"], cancel,
                                             filters, subtitle_filter)
        run_process([ffmpeg, "-y", "-f", "rawvideo", "-pixel_format", "rgba",
                     "-video_size", f"{width}x{height}", "-framerate", FPS,
                     *(["-ss", str(preroll / FPS)] if preroll else []), "-i", raw,
                     *video_filter, *encoding(), output], work, cancel)
    finally:
        raw.unlink(missing_ok=True)


def encoding():
    return ["-an", "-c:v", "libx264", "-preset", "fast", "-crf", "19",
            "-pix_fmt", "yuv420p", "-r", str(FPS), "-movflags", "+faststart"]


def encode_title(ffmpeg, work, title, format_id, output, cancel):
    width, height = FORMATS[format_id]
    draw = overlay(work, title, format_id, title=True)
    run_process([ffmpeg, "-y", "-f", "lavfi", "-i",
                 f"color=c=0x131b28:s={width}x{height}:r={FPS}:d=2",
                 "-vf", draw, *encoding(), output], work, cancel)


def preview(build, scene, format_id, output, cancel, project=None, index=0):
    project = project or {"title": "Preview", "scenes": [scene]}
    validate(project)
    build, ffmpeg = dependencies(build, project)
    with tempfile.TemporaryDirectory(prefix="devlog-preview-") as directory:
        work = Path(directory)
        prepare_fonts(work, project)
        soundtrack = work / "audio.wav"
        if not render_audio(project, soundtrack, ffmpeg, work, cancel, lambda *_args: None, index):
            encode_clip(build, ffmpeg, work, scene, format_id, output, cancel, project, index)
        else:
            clip = work / "preview.mp4"
            encode_clip(build, ffmpeg, work, scene, format_id, clip, cancel, project, index)
            run_process([ffmpeg, "-y", "-i", clip, *audio_arguments(soundtrack, project, scene_offset(project, index)),
                         "-t", scene["seconds"], "-movflags", "+faststart", output], work, cancel)


def export(build, project, project_path, output_dir, cancel, progress):
    validate(project)
    build, ffmpeg = dependencies(build, project)
    end = revision(project["end"])
    project = copy.deepcopy(project)
    project["end"] = end
    for scene in project["scenes"]:
        if scene.get("revision") or scene["id"] == "terrain":
            scene["revision"] = revision(scene.get("revision") or end)
    output_dir = Path(output_dir).resolve()
    project_path = Path(project_path).resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    stem = project_path.stem
    destinations = [output_dir / f"{stem}-{fmt}.mp4" for fmt in FORMATS]
    with tempfile.TemporaryDirectory(prefix=".devlog-", dir=output_dir) as directory:
        work = Path(directory)
        prepare_fonts(work, project)
        soundtrack = work / "audio.wav"
        if project.get("music_style", "off") != "off":
            progress(0, 1, "Eigene Musik wird komponiert")
        if not render_audio(project, soundtrack, ffmpeg, work, cancel, progress):
            soundtrack = None
        rendered = []
        has_title = bool(title_duration(project))
        total = len(FORMATS) * (len(project["scenes"]) + int(has_title))
        done = 0
        for fmt in FORMATS:
            if has_title:
                progress(done, total, f"{fmt} · Titel")
                encode_title(ffmpeg, work, project["title"], fmt, work / "clip-0.mp4", cancel)
                done += 1
            for index, scene in enumerate(project["scenes"]):
                version = f" · Git {scene['revision'][:7]}" if scene.get("revision") else ""
                progress(done, total, f"{fmt} · {SCENES[scene['id']][0]}{version}")
                encode_clip(build, ffmpeg, work, scene, fmt, work / f"clip-{index+1}.mp4",
                            cancel, project, index)
                done += 1
            (work / "clips.txt").write_text("".join(
                f"file clip-{i}.mp4\n" for i in range(0 if has_title else 1, len(project["scenes"]) + 1)),
                encoding="ascii")
            result = work / f"result-{fmt}.mp4"
            run_process([ffmpeg, "-y", "-f", "concat", "-safe", "0", "-i", "clips.txt",
                         *audio_arguments(soundtrack, project), "-metadata", f"title={project['title']}",
                         "-movflags", "+faststart", result], work, cancel)
            rendered.append(result)
        if cancel.is_set():
            raise Cancelled()
        updated = copy.deepcopy(project)
        updated["last_export"] = end
        updated["base"] = end
        updated["end"] = "HEAD"
        # Both encodes finished. Roll back previous files if publication or project save fails.
        backups = []
        published = []
        try:
            for index, destination in enumerate(destinations):
                if destination.exists():
                    backup = work / f"backup-{index}.mp4"
                    os.replace(destination, backup)
                    backups.append((destination, backup))
            for source, destination in zip(rendered, destinations):
                os.replace(source, destination)
                published.append(destination)
            save_project(project_path, updated)
        except Exception:
            for destination in published:
                destination.unlink(missing_ok=True)
            for destination, backup in backups:
                os.replace(backup, destination)
            raise
    progress(total, total, "Export abgeschlossen")
    return updated, destinations
