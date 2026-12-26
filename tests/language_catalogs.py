"""Validate the embedded translations, including tables translated at display time."""
import json
from pathlib import Path
import re

game = Path(__file__).resolve().parents[1] / "src/game"
directory = game / "i18n"
registry = (directory / "language.cpp").read_text(encoding="utf-8")
slots = re.compile(r"\{[0-9]\}")


def check(condition, message):
    if not condition:
        raise ValueError(message)


def catalog(path):
    lines = path.read_text(encoding="utf-8").splitlines()
    header = re.fullmatch(r'\{"([^"]+)", "([^"]+)", \{', lines[0])
    check(header and header[1] == path.stem and path.stem != "de", f"{path}: invalid language header")
    check(header[2].isascii() and header[2].isprintable(), f"{path}: unsupported language label")
    check(lines[-1] == "}},", f"{path}: invalid closing line")
    check(registry.count(f'#include "{path.name}"') == 1, f"{path}: register exactly once in language.cpp")
    keys = set()
    for number, line in enumerate(lines[1:-1], 2):
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        location = f"{path.name}:{number}"
        check(line.startswith("{") and line.endswith("},"), location)
        source, target = json.loads("[" + line[1:-2] + "]")
        check(source.strip() and target.strip(), f"{location}: empty message")
        check(source not in keys, f"{location}: duplicate {source!r}")
        check(sorted(slots.findall(source)) == sorted(slots.findall(target)), f"{location}: placeholders")
        for value in (source, target):
            check(value.isascii() and value.isprintable(), f"{location}: unsupported pixel font glyph")
            check(not re.search("[{}]", slots.sub("", value)), f"{location}: invalid placeholder")
        keys.add(source)
    return keys


reference = catalog(directory / "en.inc")
for path in directory.glob("*.inc"):
    if path.name != "en.inc":
        keys = catalog(path)
        check(keys == reference, f"{path}: different keys {reference ^ keys}")

literals, required = set(), set()
for path in game.rglob("*"):
    if path.suffix not in (".h", ".cpp"):
        continue
    text = path.read_text(encoding="utf-8")
    literals.update(re.findall(r'"([^"\n]*)"', text))
    required.update(re.findall(r'i18n::(?:tr|format)\(\s*"([^"\n]+)"', text))
    if "i18n::" in text:
        # Some labels come from static arrays or are chosen before calling format.
        deferred = re.findall(r'constexpr (?:const char\*|std::array|Story) \w+(?:\[\])?\s*=?\s*\{[^;]*;', text)
        deferred += re.findall(r'std::array<Region,[^;]*;|if \(importing\) return \{[^;]*;', text)
        for group in deferred:
            required.update(re.findall(r'"([^"\n]+)"', group))
    if path.name in ("fourth_beat.h", "village_roster.h", "village_trade.h"):
        # These constexpr records are localized when the player opens a panel.
        required.update(re.findall(r'"([A-Z0-9][^"\n]+)"', text.split("void write(")[0]))
check(not required - reference, f"Missing English messages: {required - reference}")
check(not reference - literals, f"Unused source messages: {reference - literals}")
print(f"Verified {len(reference)} messages per locale.")
