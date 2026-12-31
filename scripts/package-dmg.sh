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
    blood build gui.main --opt 3 -o "$root/build/release/vein-mac-binary"
    binary="$root/build/release/vein-mac-binary"
  else
    VERSION="$version" bash "$root/scripts/build-target.sh" darwin-arm64-app \
      "$root/build/release/Vein of Sound.app"
    binary="$root/build/release/Vein of Sound.app/Contents/MacOS/Vein-of-Sound"
  fi
fi

resources="$root/build/resources"
helpers="$root/build/macos"
rm -rf "$resources" "$helpers"
mkdir -p "$resources" "$helpers"
cp -a assets/fonts "$resources/fonts"
cp -a assets/solver "$resources/solver"
cp -a assets/licenses "$resources/licenses"
if [[ -f "$root/out/ffmpeg-macos/FFmpeg-LGPL.txt" ]]; then
  cp "$root/out/ffmpeg-macos/FFmpeg-LGPL.txt" "$resources/licenses/FFmpeg-LGPL.txt"
fi
cp LICENSE THIRD-PARTY.md "$resources/"

build_helper_native() {
  local src="$1" out="$2"
  shift 2
  clang -fobjc-arc -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=15.0 \
    "$@" "$root/macos/$src" -o "$out"
}

build_helper_zig() {
  local src="$1" out="$2"
  shift 2
  "$zig" cc -target aarch64-macos.15.0 -isysroot "$sdk" \
    -I "$sdk/usr/include" -F "$sdk/System/Library/Frameworks" \
    -iframework "$sdk/System/Library/Frameworks" \
    -fobjc-arc -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=15.0 \
    -Wl,-undefined,dynamic_lookup -L "$stubs" -lobjc "$@" \
    "$root/macos/$src" -o "$out"
}

if [[ "$mode" != "--smoke" ]]; then
  if [[ "$(uname -s)" = Darwin ]]; then
    build_helper_native signin.m "$helpers/vein-signin" \
      -framework Cocoa -framework WebKit -framework Security
    build_helper_native unlock.m "$helpers/vein-unlock" \
      -framework Foundation -framework JavaScriptCore
    build_helper_native update.m "$helpers/vein-update" \
      -framework Foundation -framework Security
  else
    sdk="${MACOS_SDK:-${XDG_CACHE_HOME:-$HOME/.cache}/rterm/MacOSX14.5.sdk}"
    zig="${ZIG_REAL:-$(command -v zig || true)}"
    if [[ -z "$zig" || ! -d "$sdk" ]]; then
      echo "package-dmg: needs zig and a macOS SDK (set MACOS_SDK)" >&2
      exit 1
    fi
    stubs="$root/build/macos-stubs"
    rm -rf "$stubs"
    mkdir -p "$stubs"
    cat >"$stubs/libobjc.tbd" <<'TBD'
--- !tapi-tbd
tbd-version: 4
targets: [ x86_64-macos, arm64-macos ]
install-name: '/usr/lib/libobjc.A.dylib'
exports:
  - targets: [ x86_64-macos, arm64-macos ]
    symbols: [ _OBJC_EHTYPE_id, _objc_msgSend, _objc_getClass, _sel_registerName, _objc_autoreleasePoolPush, _objc_autoreleasePoolPop, _objc_begin_catch, _objc_end_catch, _objc_release, _objc_retain ]
...
TBD
    cp "$stubs/libobjc.tbd" "$stubs/libobjc.A.tbd"
    build_helper_zig signin.m "$helpers/vein-signin" \
      -framework Cocoa -framework WebKit -framework Security
    build_helper_zig unlock.m "$helpers/vein-unlock" \
      -framework Foundation -framework JavaScriptCore
    build_helper_zig update.m "$helpers/vein-update" \
      -framework Foundation -framework Security
  fi
  chmod +x "$helpers"/vein-*
fi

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
  -macos-dir "$helpers"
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
