"""Regression checks for social typography and generated audio."""
from pathlib import Path
import math
import struct
import tempfile
import threading
import unittest
from unittest.mock import patch
import wave

import motion_text
import studio
import voice
import drama
import code_motion
import clion_capture


class StudioTests(unittest.TestCase):
    def test_social_word_wrap_and_timing(self):
        project = studio.new_project()
        project["text_style"] = "static"
        scene = project["scenes"][1]
        scene["text"] = "Handgezeichnete Sprunganimation"
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            filters = studio.social_overlay(work, scene, "9x16", project, 1)
            parts = [path.read_text(encoding="utf-8") for path in sorted(work.glob("scene-*.txt"))]
            self.assertEqual(parts, scene["text"].split())
            self.assertFalse(list(work.glob("hook-*.txt")))
            self.assertFalse(list(work.glob("cta-*.txt")))
            self.assertTrue(any("lt(t,3.000)" in draw for draw in filters))

    def test_animated_typography_presets(self):
        project = studio.new_project()
        scene = project["scenes"][0]
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            for style in ("smooth", "pop", "cozy"):
                project["text_style"] = style
                studio.prepare_fonts(work, project)
                filters = studio.social_overlay(work, scene, "9x16", project, 0)
                self.assertEqual(filters, ["ass=filename=captions.ass:fontsdir=fonts"])
                script = (work / "captions.ass").read_text(encoding="utf-8")
                self.assertIn(motion_text.FONTS[style][1], script)
                self.assertIn(r"\move(", script)
                self.assertIn(r"\c&H6DD2FF&", script)
                self.assertIn("0:00:00.00,0:00:02.00", script)
                if style == "pop":
                    self.assertIn(r"\fscx108", script)
                    self.assertIn("0:00:02.00,0:00:03.00", script)
                    self.assertIn("0:00:03.00,0:00:04.00", script)
                elif style == "cozy":
                    self.assertIn(r"\alpha&H38&", script)
                    self.assertIn("0:00:02.00,0:00:04.00", script)
                else:
                    self.assertIn(r"\fad(180,0)", script)
                    self.assertIn("0:00:02.00,0:00:04.00", script)
            lines, _size = motion_text.layout("Handgezeichnete Sprunganimation", "pop", 112, 800, 346, 3)
            self.assertEqual(" ".join(lines), "Handgezeichnete Sprunganimation")
            self.assertEqual(motion_text.escape_text("{Text}"), r"\{Text\}")
            chunks = motion_text.phrase_windows("Ein eigenes Lager voller Leben", 0, 4, "pop")
            self.assertEqual(chunks, [("Ein eigenes Lager", 0, 2), ("voller Leben", 2, 4)])
            self.assertIn(r"{\c&H6DD2FF&}Lager", motion_text.emphasized_text(["Ein eigenes Lager"], True))

    def test_music_is_repeatable_and_exact_length(self):
        project = studio.new_project()
        project["scenes"] = project["scenes"][:1]
        project["scenes"][0]["seconds"] = 3
        project["music_seed"] = 123456
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "music.wav"
            cancel = threading.Event()
            self.assertTrue(studio.render_music(project, path, cancel))
            original = path.read_bytes()
            with wave.open(str(path), "rb") as audio:
                self.assertEqual(audio.getnchannels(), 2)
                self.assertEqual(audio.getframerate(), 48000)
                self.assertEqual(audio.getnframes(), 3 * 48000)
                self.assertNotEqual(audio.readframes(1000), bytes(4000))
            studio.render_music(project, path, cancel)
            self.assertEqual(original, path.read_bytes())
            project["music_seed"] += 1
            studio.render_music(project, path, cancel)
            self.assertNotEqual(original, path.read_bytes())

    def test_legacy_project_defaults(self):
        project = {"title": "Devlog", "scenes": [{"id": "world", "text": "Map", "seconds": 3}]}
        studio.validate(project)
        self.assertEqual(studio.video_duration(project), 5)
        self.assertFalse(studio.render_music(project, Path("unused.wav"), threading.Event()))

    def test_world_visualization_and_subtitles(self):
        project = studio.new_project()
        scene = {"id": "world", "text": "PERLIN NOISE", "seconds": 4,
                 "map_view": "height", "subtitles": [[0.25, 2.5, "Every pixel gets a height."]]}
        project["scenes"] = [scene]
        studio.validate(project)
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            self.assertEqual(motion_text.subtitles(work, scene["subtitles"], 1080, 1920),
                             ["ass=filename=subtitles.ass:fontsdir=fonts"])
            script = (work / "subtitles.ass").read_text(encoding="utf-8")
            cues = [line.split(",")[1:3] for line in script.splitlines() if line.startswith("Dialogue:")]
            self.assertEqual((cues[0][0], cues[-1][1]), ("0:00:00.25", "0:00:02.50"))
            self.assertTrue(all(left[1] == right[0] for left, right in zip(cues, cues[1:])))
            self.assertIn("Every pixel gets a height.", script.replace(r"\N", " "))
        scene["id"] = "terrain"
        with self.assertRaises(ValueError):
            studio.validate(project)

    def test_timed_subtitles_replace_social_headlines(self):
        project = studio.new_project()
        project["scenes"][1]["subtitles"] = [[0, 2, "First"], [1, 3, "Second"]]
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            for style in ("smooth", "pop", "cozy", "static"):
                project["text_style"] = style
                studio.social_overlay(work, project["scenes"][0], "9x16", project, 0)
                if style == "static":
                    self.assertFalse(list(work.glob("hook-*.txt")))
                    self.assertFalse(list(work.glob("scene-*.txt")))
                else:
                    captions = (work / "captions.ass").read_text(encoding="utf-8")
                    self.assertNotIn(project["hook"], captions)
                    self.assertNotIn(project["scenes"][0]["text"], captions)
            motion_text.subtitles(work, project["scenes"][1]["subtitles"], 1080, 1920)
            script = (work / "subtitles.ass").read_text(encoding="utf-8")
            cues = [line for line in script.splitlines() if line.startswith("Dialogue:")]
            self.assertEqual(cues[0].split(",")[1], "0:00:00.00")
            self.assertEqual([row for row in cues if row.endswith("First")][-1].split(",")[2], "0:00:01.00")
            self.assertEqual([row for row in cues if row.endswith("Second")][0].split(",")[1], "0:00:01.00")
            self.assertEqual(cues[-1].split(",")[2], "0:00:03.00")

    def test_smooth_caption_fades_in_without_a_box(self):
        project = studio.new_project()
        self.assertEqual(project["text_style"], "smooth")
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            captions = [[0, 1, "This is a world."], [1, 1.2, "Wow!"]]
            motion_text.subtitles(work, captions, 1080, 1920)
            script = (work / "subtitles.ass").read_text(encoding="utf-8")
            self.assertIn("Style: Subtitle,Inter,", script)
            self.assertIn(",1,4,2,2,", script)
            self.assertIn(r"\fade(255,116,116,0,40,40,40)", script)
            self.assertIn(r"\fad(50,0)", script)
            moves = list(motion_text.subtitle_motion("smooth", 500, 900, 72, 0, 100, False))
            self.assertEqual([a for a, b, _ in moves], [0, 4, 8, 12, 16, 20])
            self.assertIn(r"\move(500,928,500,917", moves[0][2])
            self.assertEqual(moves[-1], (20, 100, r"\pos(500,900)"))
            self.assertEqual(list(motion_text.subtitle_motion("smooth", 500, 900, 72, 0, 6, False)),
                             [(0, 6, r"\pos(500,900)")])
            self.assertTrue((work / "fonts" / "Inter-Bold.ttf").is_file())
            previous = {"seconds": 1, "subtitles": [[0, 1, "This is a world."]]}
            motion_text.subtitles(work, captions, 1080, 1920, previous=previous)
            first = (work / "subtitles.ass").read_text(encoding="utf-8").split("Dialogue:")[1]
            self.assertIn(r"\pos(", first)
            self.assertNotIn(r"\fad(", first)

    def test_world_history_project(self):
        project = studio.world_history_project("bf5ece4")
        studio.validate(project)
        revisions = [scene["revision"][:7] for scene in project["scenes"]]
        self.assertEqual(revisions, ["bf5ece4", "d13f352", "07bacb0", "97ac3f9", "7b4624a", "61ce545"])
        self.assertTrue(all(len(scene["revision"]) == 40 for scene in project["scenes"]))
        self.assertEqual(project["voice_engine"], "drama")
        self.assertEqual(project["drama_voice"], "streamer")
        self.assertEqual(studio.video_duration(project), 28)
        self.assertEqual([scene["text"] for scene in project["scenes"]],
                         ["FROM PIXELS TO A WORLD", "PERLIN NOISE", "ISOMETRIC TILES",
                          "EACH TILE A SEED", "RIVERS FLOW DOWNHILL", "LIVING WATER"])
        narration = studio.narration_scenes(project, only_index=3)
        self.assertEqual(len(narration), 1)
        self.assertEqual(narration[0][1]["seconds"], 28)
        self.assertEqual(narration[0][1]["voice_hold"], 0)
        self.assertEqual(voice.delivery(project), "natural")
        self.assertIn("Perlin noise", narration[0][1]["voice"])
        self.assertIn("Where would you build your farm?", narration[0][1]["voice"])

    def test_code_typing_from_historical_commit(self):
        project = studio.world_history_project("bf5ece4")
        scene = project["scenes"][3]
        excerpt = code_motion.snippet(studio.git, scene["revision"], scene)
        self.assertEqual(excerpt["commit"][:7], "97ac3f9")
        self.assertIn("selection.x", excerpt["text"])
        self.assertIn("perlinNoise = siv::PerlinNoise{WORLD_SEED};", excerpt["text"])
        self.assertIn("perlinNoise = siv::PerlinNoise{WORLD_SEED};", studio.git("show", f"{excerpt['commit']}:{excerpt['path']}"))
        rows = code_motion.display_rows(excerpt["text"], 42)
        self.assertTrue(all(len(row) <= 42 for row in rows))
        self.assertTrue(any("selection.x" in row for row in rows))
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            self.assertEqual(code_motion.overlay(work, excerpt, 1080, 1920, 3), ["ass=filename=code.ass:fontsdir=fonts"])
            script = (work / "code.ass").read_text(encoding="utf-8")
            self.assertIn("tile_model.h", script)
            self.assertNotIn(excerpt["commit"][:7], script)
            self.assertIn("FarmingGame", script)
            self.assertIn("UTF-8", script)
            start, end = code_motion.cutaway(3)
            self.assertGreater(start, 0)
            self.assertLess(end, 3)
            self.assertIn("▌", script)
            self.assertGreater(script.count("Dialogue:"), 30)
            self.assertIn("static_cast", script)

    def test_syntax_survives_wrap_and_typing(self):
        text = ('#include <vector>\nconstexpr auto count = 0xffU;\n'
                'std::vector<Unit> units; /* this is\nstill a comment */\n'
                'if (unit.active) unit.draw("look // here", 1.5e-2f);\n'
                'auto s = R"tag(quoted " // here)tag";')
        colors = code_motion.syntax(text)
        for token, role in (("#include", "directive"), ("constexpr", "keyword"), ("0xffU", "number"),
                            ("std", "namespace"), ("Unit", "type"), ("active", "member"),
                            ("draw", "function"), ("still a comment", "comment"), ("1.5e-2f", "number"),
                            ("// here", "string"), ('quoted " //', "string")):
            start = text.index(token)
            self.assertEqual(set(colors[start:start + len(token)]), {role})
        rows = code_motion.source_rows(text, 18, 30)
        self.assertEqual([number for number, _, _ in rows if number], list(range(30, 36)))
        self.assertTrue(all(len(line) <= 18 for _, line, _ in rows))
        self.assertIn(code_motion.color("function"), code_motion.colored_prefix("draw(p)", 2))
        self.assertIn(r"\{", code_motion.colored_prefix("{", 1))
        self.assertTrue(any("here" in row and roles[row.index("here")] == "string" for _, row, roles in rows))

    @unittest.skipUnless(clion_capture.os.name == "nt", "Windows LightEdit capture")
    def test_private_titles_removed_without_cropping_ide(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("CLion capture needs Pillow")
        for size in ((1280, 720), (720, 1280)):
            frame = Image.new("RGB", size, (30, 31, 34))
            private = (255, 0, 255)
            frame.putpixel((size[0]//2, 20), private)
            frame.putpixel((size[0]-60, 53), private)
            frame.putpixel((size[0]-10, 28), (100, 120, 140))
            frame.putpixel((size[0]-8, size[1]-10), (110, 125, 140))
            result = clion_capture.sanitize(frame, 1, "wind.cpp")
            self.assertEqual(result.size, size)
            self.assertNotIn(private, {rgb for _, rgb in result.getcolors(65536)})
            self.assertEqual(result.getpixel((size[0]-10, 28)), (100, 120, 140))
            self.assertEqual(result.getpixel((size[0]-8, size[1]-10)), (110, 125, 140))

    def test_full_editor_and_unavailable_clion(self):
        excerpt = {"path": "src/game/test.cpp", "line": 31, "text": "auto p = unit.pos();"}
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            for w, h in studio.FORMATS.values():
                with patch.object(clion_capture, "executable", return_value=Path("clion")), \
                     patch.object(clion_capture, "capture", return_value=work / "window.png"):
                    filters, native = studio.editor_filters(work, excerpt, w, h, 5, threading.Event())
                self.assertTrue(native)
                self.assertIn(f"scale={w}:{h}", filters[3])
                self.assertNotIn("crop", filters[3])
                self.assertNotIn("FarmingGame", (work / "code.ass").read_text(encoding="utf-8"))
                with patch.object(clion_capture, "executable", return_value=Path("clion")), \
                     patch.object(clion_capture, "capture", side_effect=RuntimeError("busy")), \
                     self.assertWarns(UserWarning):
                    filters, native = studio.editor_filters(work, excerpt, w, h, 5, threading.Event(),
                                                           subtitles=["ass=filename=subtitles.ass"])
                self.assertFalse(native)
                self.assertTrue(filters[1].is_file())
                self.assertEqual(filters[1].name, "ide-tall.png" if h > w else "ide-wide.png")
                self.assertLess(filters[3].index("code.ass"), filters[3].index("subtitles.ass"))
            with patch.object(clion_capture, "executable", return_value=Path("clion")), \
                 patch.object(clion_capture, "capture", side_effect=InterruptedError):
                with self.assertRaises(studio.Cancelled):
                    studio.editor_filters(work, excerpt, 1080, 1920, 4, threading.Event())

    def test_voice_settings_and_reactions(self):
        self.assertEqual(voice.script("he he he"), "[chuckle]")
        self.assertEqual(voice.script("Ha ha ha!", "dia"), "[S1] (laughs)")
        self.assertEqual(voice.script("Ahhhhhhhhh!"), "Aaaaaaaaah!")
        self.assertGreater(voice.vowel_duration("Ahhhhhhhhh!"), 2)
        self.assertEqual(voice.script("[scream]", "dia"), "[S1] (screams)")
        self.assertEqual(voice.script("Hey! [chuckle]", "drama"), "<|speaker:0|> Hey! [chuckles]")
        self.assertIn(voice.NATURAL_DIRECTION, voice.script("Hey!", "drama", "natural"))
        self.assertEqual(voice.script("[soft breath] So, uh... here we go.", "drama", "natural"),
                         f"<|speaker:0|> {voice.NATURAL_DIRECTION} [soft breath] So, uh... here we go.")
        self.assertEqual(voice.script("[short pause]", "drama", "natural"), "<|speaker:0|> [short pause]")
        self.assertEqual(voice.script("[softly] Hello.", "drama", "natural"), "<|speaker:0|> [softly] Hello.")
        self.assertEqual(voice.script("[scream]", "drama", "natural"), "<|speaker:0|> [screams]")
        self.assertEqual(voice.script("Ahhhhhhhhh!", "drama", "natural"),
                         voice.script("Ahhhhhhhhh!", "drama"))
        self.assertEqual(voice.script("<|speaker:1|> Hey!", "drama"), "<|speaker:0|> Hey!")
        self.assertEqual(voice.drama_voice({}), "streamer")
        self.assertEqual(voice.drama_voice({"drama_voice": "eric"}), "eric")
        self.assertIn("streamer", voice.DRAMA_VOICES)
        with patch.object(drama, "executable", return_value="llama-tts"):
            arguments = drama.arguments("Hello", 42, Path("test.wav"), profile="streamer")
            self.assertEqual(arguments[arguments.index("--tts-speaker-text") + 1], drama.REFERENCES["streamer"]["text"])
        self.assertTrue(voice.standalone_scream(voice.script("[scream]", "drama")))
        self.assertTrue(voice.standalone_scream("[S1] (screams)"))
        self.assertFalse(voice.standalone_scream("Wait! [scream]"))
        project = studio.new_project()
        self.assertEqual(project["voice_engine"], "drama")
        self.assertEqual(project["drama_voice"], "streamer")
        project["voice_enabled"] = True
        self.assertIn("AI-generated narration", studio.post_text(project))
        studio.validate(project)
        project["scenes"][0]["voice_hold"] = -1
        with self.assertRaises(ValueError):
            studio.validate(project)
        project["scenes"][0]["voice_hold"] = 0
        project["scenes"][0]["voice_meme"] = 101
        with self.assertRaises(ValueError):
            studio.validate(project)

    def test_meme_voice_distortion(self):
        try:
            ffmpeg = studio.find_ffmpeg()
        except ValueError:
            self.skipTest("FFmpeg nicht verfügbar")
        cancel = threading.Event()
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            source = work / "generated.wav"
            with wave.open(str(source), "wb") as audio:
                audio.setparams((1, 2, 24000, 0, "NONE", "not compressed"))
                audio.writeframes(b"".join(struct.pack("<h", int(9000 * math.sin(i * 2 * math.pi * 220 / 24000)))
                                           for i in range(24000)))
            scene = {"id": "jump", "seconds": 3, "voice": "Test", "voice_hold": 1}
            original = work / "original.wav"
            studio.prepare_voice(source, original, scene, ffmpeg, work, cancel)
            for intensity in (0, 65, 100):
                output = work / f"meme-{intensity}.wav"
                studio.prepare_voice(source, output, dict(scene, voice_meme=intensity), ffmpeg, work, cancel)
                self.assertEqual(studio.wav_duration(output), 1)
                if intensity == 0:
                    self.assertEqual(output.read_bytes(), original.read_bytes())
                else:
                    with wave.open(str(output), "rb") as audio:
                        audio.setpos(12000)
                        samples = struct.unpack("<48000h", audio.readframes(24000))[::2]
                    self.assertLessEqual(max(map(abs, samples)), 26000)
                    # The hard clipper generates a third harmonic of the
                    # test tone, which a mere increase in volume would not.
                    def amplitude(frequency):
                        angle = 2 * math.pi * frequency / 48000
                        return math.hypot(sum(sample * math.sin(i * angle) for i, sample in enumerate(samples)),
                                          sum(sample * math.cos(i * angle) for i, sample in enumerate(samples)))
                    harmonic, fundamental = amplitude(660), amplitude(220)
                    self.assertGreater(harmonic / max(fundamental, 1), 0.05)

    def test_voice_timing_and_music_mix(self):
        try:
            ffmpeg = studio.find_ffmpeg()
        except ValueError:
            self.skipTest("FFmpeg nicht verfügbar")
        project = studio.new_project()
        project.update(voice_enabled=True, music_style="off")
        project["scenes"] = project["scenes"][:2]
        project["scenes"][0].update(voice="", seconds=3)
        project["scenes"][1].update(voice="Ahhhhh!", voice_hold=2.5)
        cancel = threading.Event()
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            source = work / "generated.wav"
            with wave.open(str(source), "wb") as audio:
                audio.setparams((1, 2, 24000, 0, "NONE", "not compressed"))
                audio.writeframes(b"".join(struct.pack("<h", int(9000 * math.sin(i * 2 * math.pi * 220 / 24000)))
                                           for i in range(24000)))
            with patch.object(voice, "generate", return_value={1: source}):
                output = work / "audio.wav"
                self.assertTrue(studio.render_audio(project, output, ffmpeg, work, cancel, lambda *_: None))
                with wave.open(str(output), "rb") as audio:
                    self.assertEqual(audio.getnframes(), 6 * 48000)
                    self.assertEqual(audio.readframes(3 * 48000), bytes(3 * 48000 * 4))
                    self.assertNotEqual(audio.readframes(48000), bytes(48000 * 4))
                self.assertAlmostEqual(studio.wav_duration(work / "voice-1.wav"), 2.5, places=2)
                project["music_style"] = "cozy"
                project["scenes"][1]["voice_meme"] = 65
                studio.render_audio(project, output, ffmpeg, work, cancel, lambda *_: None)
                self.assertAlmostEqual(studio.wav_duration(output), 6, places=2)

    def test_natural_voice_keeps_dynamics(self):
        try:
            ffmpeg = studio.find_ffmpeg()
        except ValueError:
            self.skipTest("FFmpeg nicht verfügbar")
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            source = work / "generated.wav"
            with wave.open(str(source), "wb") as audio:
                audio.setparams((1, 2, 24000, 0, "NONE", "not compressed"))
                audio.writeframes(b"".join(struct.pack("<h", int((1600 if i < 12000 else 8000) *
                                                               math.sin(i * 2 * math.pi * 220 / 24000)))
                                           for i in range(24000)))
            scene = {"id": "world", "seconds": 3, "voice": "A test.", "voice_natural": True}
            output = work / "natural.wav"
            studio.prepare_voice(source, output, scene, ffmpeg, work, threading.Event())
            with wave.open(str(output), "rb") as audio:
                audio.setpos(4800)
                quiet = struct.unpack("<9600h", audio.readframes(4800))
                audio.setpos(33600)
                loud = struct.unpack("<9600h", audio.readframes(4800))
            ratio = math.sqrt(sum(x * x for x in loud) / sum(x * x for x in quiet))
            self.assertAlmostEqual(ratio, 5, delta=0.1)


if __name__ == "__main__":
    unittest.main()
