#!/usr/bin/env bash
# Build the Vein of Sound.app bundle and wrap it in artifacts/Vein-of-Sound-<version>.dmg.
# Uses bloody-apps + zig on Linux or macOS; the HFS+ image, UDIF container and
# Finder .DS_Store are written by packaging/dmg in pure Go.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

mode="${1:-build}"
case "$mode" in
  build | --from-build | --smoke) ;;
  *) echo "usage: $0 [--from-build|--smoke]" >&2; exit 2 ;;
esac

version="${VERSION:-}"
if [[ "$mode" == "--smoke" ]]; then
  version="${version:-0.0.0-smoke}"
elif [[ -z "$version" ]]; then
  if tag="$(git describe --tags --exact-match 2>/dev/null)"; then version="$tag"; fi
fi
if [[ -z "$version" ]]; then
  echo "package-dmg: set VERSION or run on an exact git tag" >&2
  exit 1
fi

artifacts="$root/artifacts"
stage="$root/build/dmg"
dmg="$artifacts/Vein-of-Sound-$version.dmg"
[[ "$mode" == "--smoke" ]] || mkdir -p "$artifacts"

binary=""
if [[ "$mode" == "--smoke" ]]; then
  stage="$root/build/dmg-smoke"
  dmg="$root/build/Vein-of-Sound-$version.dmg"
  mkdir -p "$root/build"
  binary="$root/build/Vein-of-Sound-stub"
  printf '#!/bin/sh\nexit 0\n' >"$binary"
  chmod +x "$binary"
elif [[ "$mode" == "--from-build" ]]; then
  binary="$root/build/release/Vein of Sound.app/Contents/MacOS/Vein-of-Sound"
  [[ -f "$binary" ]] || { echo "package-dmg: no built binary at $binary" >&2; exit 1; }
else
  if [[ ! -d "$root/packages/audio/macdeps/include" ]]; then
    bash "$root/scripts/ffmpeg-macos"
  fi
  mkdir -p "$root/build/release"
  if [[ "$(uname -s)" = Darwin ]]; then
    # On a Mac, build the real AppKit/Metal host natively with Blood.
    bash "$root/scripts/mac-helpers-lib.sh"
    blood build vein.main --opt 3 -o "$root/build/release/vein-mac-binary"
    binary="$root/build/release/vein-mac-binary"
  else
    VERSION="$version" bash "$root/scripts/build-target.sh" darwin-arm64-app \
      "$root/build/release/Vein of Sound.app"
    binary="$root/build/release/Vein of Sound.app/Contents/MacOS/Vein-of-Sound"
  fi
fi

resources="$root/build/resources"
rm -rf "$resources"
mkdir -p "$resources"
cp -a assets/fonts "$resources/fonts"
cp -a assets/solver "$resources/solver"
cp -a assets/licenses "$resources/licenses"
if [[ -f "$root/out/ffmpeg-macos/FFmpeg-LGPL.txt" ]]; then
  cp "$root/out/ffmpeg-macos/FFmpeg-LGPL.txt" "$resources/licenses/FFmpeg-LGPL.txt"
fi
cp LICENSE THIRD-PARTY.md "$resources/"

flags=(
  -version "$version"
  -output "$dmg"
  -stage "$stage"
  -plist "$root/packaging/Info.plist"
  -icon "$root/packaging/icon.png"
  -app-name "Vein of Sound"
  -exe-name vein
  -volume-name "Vein of Sound"
  -resources "$resources"
  -entitlements "$root/macos/jit.entitlements"
)
[[ "$mode" == "--smoke" ]] && flags+=(-allow-non-macho)
if [[ "$mode" == "--smoke" ]]; then
  flags+=(-arm64 "$binary")
else
  flags+=(-arm64 "$binary")
fi

if ! command -v go >/dev/null 2>&1; then
  echo "package-dmg: go not found; run with mise so Go is on PATH" >&2
  exit 1
fi
go -C packaging/dmg mod download
go -C packaging/dmg run . "${flags[@]}"
echo "package-dmg: $dmg"
