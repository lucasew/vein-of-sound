#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."

mkdir -p out
if [ ! -x out/vein ] || [ -n "$(find packages -type f \( -name '*.blood' -o -name '*.c' -o -name '*.h' \) -newer out/vein 2>/dev/null)" ]; then
  blood build vein.main --opt 3 -o out/vein >/dev/null
fi

json="$(./out/vein --replay fixtures)"
python3 - "$json" <<'PY'
import json, sys

d = json.loads(sys.argv[1])
assert d["tracks_loaded"] == 6, d
assert d["search_hits"] == 6, d
assert d["queue_upcoming"] == 5, d
assert d["palette_hits"] >= 1, d
assert d["lyrics_len"] == 2182, d
assert d["rendered_bytes"] > 1000, d
assert d["frames_decoded"] == 4800, d
assert d["stream_is_opus"] is True, d
print("checked replay: search, queue, lyrics, opus stream, tui render, ffmpeg decode")
PY
