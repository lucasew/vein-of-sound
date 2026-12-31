#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."

mkdir -p out
if [ ! -x out/vein ] || [ -n "$(find packages -type f \( -name '*.blood' -o -name '*.c' -o -name '*.h' \) -newer out/vein 2>/dev/null)" ]; then
  bash scripts/build-bin "$PWD/out/vein" >/dev/null 2>&1
fi

rm -f out/shots/{home,search,lyrics,palette}.png
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
if ! ./out/vein gui --shot out/shots 2>"$dir/why"; then
  if grep -q "no GPU to draw on" "$dir/why"; then
    echo "skipped gui shots: no GPU renderer in this Linux build"
    exit 0
  fi
  cat "$dir/why" >&2
  exit 1
fi
python3 - <<'PY'
import json, shutil, struct, subprocess, tempfile, zlib
from itertools import accumulate
from pathlib import Path


def read(path):
    raw = path.read_bytes()
    assert raw[:8] == b"\x89PNG\r\n\x1a\n", path
    width, height, depth, kind = struct.unpack(">IIBB", raw[16:26])
    assert (width, height, depth) == (1280, 820, 8), (path, width, height, depth)
    at, packed = 8, b""
    while at < len(raw):
        size, tag = struct.unpack(">I4s", raw[at:at + 8])
        packed += raw[at + 8:at + 8 + size] if tag == b"IDAT" else b""
        at += size + 12
    pixels = zlib.decompress(packed)
    line = 1 + width * {2: 3, 6: 4}[kind]
    assert len(pixels) == height * line, path
    return packed, [pixels[y * line:(y + 1) * line] for y in range(height)]


def draw_words(lines):
    with tempfile.TemporaryDirectory() as tmp:
        shutil.copytree("fixtures", f"{tmp}/fixtures")
        page = Path(tmp, "fixtures/lyrics.json")
        lyrics = json.loads(page.read_text())
        shelf = lyrics["contents"]["sectionListRenderer"]["contents"][0]["musicDescriptionShelfRenderer"]
        shelf["description"]["runs"] = [{"text": "\r\n".join(lines)}]
        page.write_text(json.dumps(lyrics))
        subprocess.run([Path("out/vein").resolve(), "gui", "--shot", tmp, "lyrics"], cwd=tmp, check=True, stderr=subprocess.DEVNULL)
        return read(Path(tmp, "lyrics.png"))[1]


def split(marks, gap):
    parts = []
    for at in marks:
        if parts and at - parts[-1][-1] <= gap:
            parts[-1].append(at)
        else:
            parts.append([at])
    return parts


def last_words(rows):
    assert {row[0] for row in rows} == {1}, "the shots are stored as steps from the pixel to the left"
    ink = {y: {x for x, red in enumerate(accumulate(rows[y][1::4])) if x > 915 and red % 256 > 160} for y in range(64, 760)}
    for band in split([y for y in ink if ink[y]], 6):
        word = split(sorted(set().union(*(ink[y] for y in band))), 3)[-1]
        yield {(x - word[0], y - band[0]) for y in band for x in ink[y] if x >= word[0]}


def unlike(a, b):
    return len(a ^ b) / len(a | b)


seen = set()
for name in ["home", "search", "lyrics", "palette"]:
    packed, rows = read(Path(f"out/shots/{name}.png"))
    assert len(packed) > 200_000, (name, "covers and text should not compress this well", len(packed))
    seen.add(zlib.crc32(b"".join(rows)))
assert len(seen) == 4, "every screen should look different"
print("checked gui shots: 4 screens drawn on the gpu at 1280x820 with covers")

ki, khi, after_latin = last_words(draw_words(["कि", "खि", "a कि"]))
assert unlike(ki, khi) > 0.15, "two Hindi letters look the same"
assert unlike(ki, after_latin) < 0.15, "a Hindi word changes when a Latin one comes before it"
print("checked Hindi words: letters differ and keep their shape after a Latin word")

sun, moon = last_words(draw_words(["日", "月"]))
assert unlike(sun, moon) > 0.15, "two Chinese characters look the same: is fonts-noto-cjk installed?"
assert len(list(last_words(draw_words(["日月" * 30])))) > 1, "a long Chinese line does not break into rows"
print("checked Chinese words: characters differ and a long line breaks into rows")
PY
