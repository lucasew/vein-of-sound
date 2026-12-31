#!/usr/bin/env bash
# Build the Bloodym.app bundle and wrap it in artifacts/Bloodym-<version>.dmg.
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
dmg="$artifacts/Bloodym-$version.dmg"
[[ "$mode" == "--smoke" ]] || mkdir -p "$artifacts"

binary=""
if [[ "$mode" == "--smoke" ]]; then
  stage="$root/build/dmg-smoke"
  dmg="$root/build/Bloodym-$version.dmg"
  mkdir -p "$root/build"
  binary="$root/build/Bloodym-stub"
  printf '#!/bin/sh\nexit 0\n' >"$binary"
  chmod +x "$binary"
elif [[ "$mode" == "--from-build" ]]; then
  binary="$root/build/release/Bloodym.app/Contents/MacOS/Bloodym"
  [[ -f "$binary" ]] || { echo "package-dmg: no built binary at $binary" >&2; exit 1; }
else
  if [[ ! -d "$root/packages/audio/macdeps/include" ]]; then
    bash "$root/scripts/ffmpeg-macos"
  fi
  mkdir -p "$root/build/release"
  VERSION="$version" bash "$root/scripts/build-target.sh" darwin-arm64-app \
    "$root/build/release/Bloodym.app"
  binary="$root/build/release/Bloodym.app/Contents/MacOS/Bloodym"
fi

resources="$root/build/resources"
helpers="$root/build/macos"
frameworks="$root/build/frameworks"
rm -rf "$resources" "$helpers" "$frameworks"
mkdir -p "$resources" "$helpers" "$frameworks"
cp -a assets/fonts "$resources/fonts"
cp -a assets/solver "$resources/solver"
cp -a assets/licenses "$resources/licenses"
cp LICENSE THIRD-PARTY.md "$resources/"
if [[ -d "$root/packages/audio/macdeps/lib" ]]; then
  cp -a "$root/packages/audio/macdeps"/lib/lib*.dylib "$frameworks/"
fi

flags=(
  -version "$version"
  -output "$dmg"
  -stage "$stage"
  -plist "$root/packaging/Info.plist"
  -icon "$root/packaging/icon.png"
  -app-name Bloodym
  -exe-name Bloodym
  -volume-name Bloodym
  -resources "$resources"
  -macos-dir "$helpers"
  -frameworks "$frameworks"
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
