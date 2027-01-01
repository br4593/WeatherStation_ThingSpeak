"""Checks that every fixed text has a Hebrew version in web/he.json. Runs with each build.

Texts are looked up the same way as in web/index.html: as a whole, then sentence by sentence,
then as a pattern with {1} for any text and {n1} for a number.
"""
import json
import re
import sys
from pathlib import Path

# What the station itself sends to the page
SOURCES = ["lib/station_logic/settings_schema.cpp", "lib/station_logic/i2c_devices.cpp",
           "src/web_config.cpp", "src/web_debug.cpp", "src/web_auth.cpp", "src/rain.cpp"]
LITERAL = r'"(?:[^"\\]|\\.)*"'
# HTTP headers and other texts that nobody reads
IGNORED = re.compile(r"Cache-Control|X-.*|DENY|Location|.*Cookie|.*Path=/.*|Content-Encoding|RESET"
                     r"|Log in first|now 5.*|The result,|, is outside .*|[A-Za-z]+/[a-z]+")


def pattern(key):
    text = re.escape(key)
    text = re.sub(r"\\\{n\d\\\}", r"[+-]?[\\d.,]+", text)
    return re.compile(re.sub(r"\\\{\d\\\}", ".+", text))


def spoken(text):
    return re.search(r"[A-Za-z]{2}", text) and not IGNORED.fullmatch(text)


def page_texts(html):
    markup = re.sub(r"<!--.*?-->|<style>.*?</style>|<script>.*", "", html, flags=re.S)
    for text in re.findall(r">([^<]+)<", markup):
        yield text.replace("&amp;", "&")
    script = html[html.index("<script>"):]
    script = re.sub(r"^\s*//.*$| // .*$", "", script, flags=re.M)
    for text in re.findall(r"'((?:[^'\\\n]|\\.)*)'", script):
        if re.fullmatch(r"[A-Z][a-z]+( [A-Za-z0-9,.’'-]+)+[.?]?", text):
            yield text


def station_texts(root):
    for name in SOURCES:
        code = re.sub(r"//.*|#include.*", "", (root / name).read_text(encoding="utf-8"))
        for found in re.findall(rf"{LITERAL}(?:\s*{LITERAL})*", code):
            text = "".join(part[1:-1] for part in re.findall(LITERAL, found))
            if " " in text or "|" in text or text[:1].isupper():
                text = re.sub(r"0x%X", "0x10", text)
                text = re.sub(r"%[.\d]*l?[dufgs]", "5", text)
                yield from text.split("|")
    station = (root / "src/station.cpp").read_text(encoding="utf-8")
    yield from re.findall(r'szReason = "([^"]+)"', station)
    for path in (root / "src").glob("*.cpp"):
        yield from re.findall(r'vRestartStation\("([^"]+)"', path.read_text(encoding="utf-8"))


def missing_texts(root):
    words = json.loads((root / "web/he.json").read_text(encoding="utf-8"))
    patterns = [pattern(key) for key in words if "{" in key]

    def known(text):
        return text in words or any(p.fullmatch(text) for p in patterns)

    missing = []
    for text in [*page_texts((root / "web/index.html").read_text(encoding="utf-8")),
                 *station_texts(root)]:
        text = " ".join(text.split())
        if spoken(text) and not known(text):
            missing += [part for part in re.split(r"(?<=[.!?]) ", text)
                        if spoken(part) and not known(part)]
    for key, value in words.items():  # every number and name must come back in the Hebrew text
        if sorted(re.findall(r"\{n?\d\}", key)) != sorted(re.findall(r"\{n?\d\}", value)):
            missing.append(f"{key} (the {{}} parts differ)")
    return sorted(set(missing))


if __name__ == "__main__":
    result = missing_texts(Path(__file__).resolve().parent.parent)
    print("\n".join(result) if result else "Every text has a Hebrew version.")
    sys.exit(bool(result))
