#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
target="${1:-}"
version="${2:-}"
if [[ "$target" != aarch64-macos* && "$target" != arm64-macos* ]]; then
  exit 0
fi
cd "$root"
VERSION="$version" bash scripts/package-dmg.sh --from-dist
mkdir -p artifacts
cp "artifacts/Vein-of-Sound-$version.dmg" "artifacts/Vein-of-Sound.dmg"
