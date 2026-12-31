#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

mode="${1:-build}"
case "$mode" in
  build | --from-dist | --from-build | --smoke) ;;
  *) echo "usage: $0 [--from-dist|--from-build|--smoke]" >&2; exit 2 ;;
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
elif [[ "$mode" == "--from-dist" ]]; then
  for candidate in \
    "$root/dist/vein_aarch64-macos/vein" \
    "$root/dist/vein_darwin_arm64/vein" \
    "$root/dist/vein_aarch64-apple-darwin/vein"; do
    if [[ -f "$candidate" ]]; then binary="$candidate"; break; fi
  done
  [[ -n "$binary" ]] || { echo "package-dmg: no Darwin binary in dist/; run goreleaser or drop --from-dist" >&2; exit 1; }
elif [[ "$mode" == "--from-build" ]]; then
  for candidate in \
    "$root/build/release/Vein of Sound.app/Contents/MacOS/Vein-of-Sound" \
    "$root/build/cross-src/app/dist/.build/veinofsound-darwin-arm64"; do
    if [[ -f "$candidate" ]]; then binary="$candidate"; break; fi
  done
  [[ -n "$binary" ]] || { echo "package-dmg: no built binary under build/; run package-dmg without --from-build" >&2; exit 1; }
else
  if [[ ! -d "$root/out/ffmpeg-macos/include" ]]; then
    bash "$root/scripts/ffmpeg-macos"
  fi
  mkdir -p "$root/build/release"
  VERSION="$version" bash "$root/scripts/build-target.sh" darwin-arm64-app \
    "$root/build/release/Vein of Sound.app"
  binary="$root/build/release/Vein of Sound.app/Contents/MacOS/Vein-of-Sound"
fi

resources="$root/build/resources"
rm -rf "$resources"
mkdir -p "$resources/licenses"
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
flags+=(-arm64 "$binary")

if ! command -v go >/dev/null 2>&1; then
  echo "package-dmg: go not found; run with mise so Go is on PATH" >&2
  exit 1
fi
go -C packaging/dmg mod download
go -C packaging/dmg run . "${flags[@]}"
echo "package-dmg: $dmg"
