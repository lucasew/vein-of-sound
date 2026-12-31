#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."
mkdir -p out
if [ ! -x out/vein ] || [ -n "$(find packages -type f \( -name '*.blood' -o -name '*.c' -o -name '*.h' \) -newer out/vein 2>/dev/null)" ]; then
  bash scripts/build-bin "$PWD/out/vein" >/dev/null 2>&1
fi

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
mkdir "$dir/bin"
cp out/vein "$dir/bin/vein"
echo 1.0.9 >"$dir/version"
export VEIN_FEED="file://$dir/latest.json"
export VEIN_OF_SOUND_VERSION_FILE="$dir/version"

both='{"name":"Vein-of-Sound-amd64.deb"},{"name":"Vein-of-Sound-arm64.deb"}'
announce() { printf '{"tag_name":"%s","assets":[%s]}' "$1" "$2" >"$dir/latest.json"; }
expect() {
  local got
  got="$("$dir/bin/vein" update check 2>"$dir/why" || true)"
  [ "$got" = "$1" ] || { echo "$2: said '$got', not '$1'"; exit 1; }
  [ -n "$got" ] || [ "$(wc -l <"$dir/why")" = 1 ] || { echo "$2: not refused in one line"; exit 1; }
}

expect "" "no feed"
announce v1.0.10 "$both"
expect "manual 1.0.10" "newer version"
announce v1.1 "$both"
expect "manual 1.1" "shorter version"
announce v1.0.9 "$both"
expect none "same version"
announce v1.0.3 "$both"
expect none "older version"
announce v1.0.10 '{"name":"Vein-of-Sound.dmg"}'
expect none "a release without a package"
announce 'v1.0.10 x' "$both"
expect "" "odd version"
echo '[]' >"$dir/latest.json"
expect "" "odd feed"
announce v1.0.10 "$both"
rm "$dir/version"
expect "" "own version unknown"

printf '#!/bin/sh\necho "$1" >"%s/opened"\nexec sleep 8\n' "$dir" >"$dir/bin/xdg-open"
chmod +x "$dir/bin/xdg-open"
start=$SECONDS
[ -z "$(PATH="$dir/bin:$PATH" "$dir/bin/vein" update page)" ]
[ $((SECONDS - start)) -lt 5 ] || { echo "page: waited for the browser"; exit 1; }
for _ in $(seq 50); do [ -s "$dir/opened" ] && break; sleep 0.1; done
[ "$(cat "$dir/opened")" = https://github.com/lucasew/vein-of-sound/releases/latest ]
echo "checked linux update notice: versions, missing packages, broken feeds and the release page"
