#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
version="${1:-${VERSION:-}}"
if [[ -z "$version" ]]; then
  version="$(git -C "$root" describe --tags --exact-match 2>/dev/null || git -C "$root" describe --tags --always 2>/dev/null || echo 0.1.0)"
fi
version="${version#v}"
cd "$root"
mkdir -p build/release artifacts out/src
printf '%s\n' "$version" > build/release/version
bash scripts/ffmpeg amd64
bash scripts/ffmpeg arm64
bash scripts/ffmpeg-macos
cp out/src/ffmpeg-9.1.tar.xz artifacts/ffmpeg-9.1.tar.xz
cp out/ffmpeg-linux-amd64/FFmpeg-LGPL.txt build/release/FFmpeg-LGPL.txt
cp out/src/mbedtls-LICENSE.txt build/release/MbedTLS-LICENSE.txt
