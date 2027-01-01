"""Before each build: writes the version and the packed web page as headers in the build folder."""

from pathlib import Path
import gzip
import re
import subprocess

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
write(
    "build_version.h",
    f'#define BUILD_VERSION "{version}"\n#define BUILD_COMMIT "{build}"\n',
)

page = gzip.compress((root / "web" / "index.html").read_bytes(), 9, mtime=0)
write(
    "web_page_gz.h",
    "static const unsigned char k_au8WebPage[] PROGMEM = {"
    + ",".join(str(byte) for byte in page)
    + "};\n",
)
print(f"Firmware {version} ({build}), web page {len(page)} bytes")
env.Append(CPPPATH=[str(output)])
