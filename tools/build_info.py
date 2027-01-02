"""Before each build: writes the version and the packed web page as headers in the build folder."""

from datetime import date
from pathlib import Path
import gzip
import json
import re
import subprocess
import sys

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
output = Path(env.subst("$BUILD_DIR")) / "generated"
output.mkdir(parents=True, exist_ok=True)


def write(name, text):
    path = output / name
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8")


def git(*arguments):
    try:
        result = subprocess.run(("git", *arguments), cwd=root, capture_output=True, text=True)
    except OSError:
        return None  # Git is not installed
    return result.stdout.strip() if result.returncode == 0 else None


version = (root / "VERSION").read_text(encoding="utf-8").strip()
if not re.fullmatch(r"\d+\.\d+\.\d+", version):
    raise RuntimeError("VERSION must look like 1.2.3")
commit = git("rev-parse", "--short", "HEAD")
build = commit or "unknown"
if commit and git("status", "--porcelain"):
    build += ", modified"
today = date.today().isoformat()
write(
    "build_version.h",
    f'#define BUILD_VERSION "{version}"\n#define BUILD_COMMIT "{build}"\n'
    f'#define BUILD_DATE "{today}"\n',
)

sys.dont_write_bytecode = True  # no __pycache__ folder in tools
sys.path.insert(0, str(root / "tools"))
from hebrew import missing_texts

missing = missing_texts(root)
if missing:
    raise RuntimeError("web/he.json has no Hebrew for:\n" + "\n".join(missing))
hebrew = json.loads((root / "web" / "he.json").read_text(encoding="utf-8"))
hebrew = json.dumps(hebrew, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
html = (root / "web" / "index.html").read_text(encoding="utf-8")
if html.count("'@he.json@'") != 1:
    raise RuntimeError("web/index.html must contain '@he.json@' once")
html = html.replace("'@he.json@'", hebrew)
page = gzip.compress(html.encode("utf-8"), 9, mtime=0)
write(
    "web_page_gz.h",
    "static const unsigned char k_au8WebPage[] PROGMEM = {"
    + ",".join(str(byte) for byte in page)
    + "};\n",
)
print(f"Firmware {version} of {today} ({build}), web page {len(page)} bytes")
env.Append(CPPPATH=[str(output)])
