#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
if [[ "${1:-}" != "build" ]]; then
  echo "goreleaser-blood: expected build command, got '${1:-}'" >&2
  exit 2
fi
shift

ztarget=""
prefix_dir=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    -Dtarget=*) ztarget="${1#-Dtarget=}"; shift ;;
    -p)
      prefix_dir="${2:-}"
      shift 2
      ;;
    *)
      shift
      ;;
  esac
done
if [[ -z "$ztarget" || -z "$prefix_dir" ]]; then
  echo "goreleaser-blood: missing -Dtarget or -p" >&2
  exit 2
fi

lock="$root/build/goreleaser/.blood-build.lock"
mkdir -p "$(dirname "$lock")"
if command -v flock >/dev/null 2>&1; then
  exec 9>"$lock"
  flock 9
else
  while ! mkdir "$lock.d" 2>/dev/null; do sleep 0.2; done
  trap 'rmdir "$lock.d" 2>/dev/null || true' EXIT
fi

case "$ztarget" in
  x86_64-linux* | amd64-linux*) btarget=linux-amd64-appimage; arch=amd64 ;;
  aarch64-linux* | arm64-linux*) btarget=linux-arm64-appimage; arch=arm64 ;;
  aarch64-macos* | arm64-macos* | aarch64-darwin*) btarget=darwin-arm64-app; arch=arm64 ;;
  *)
    echo "goreleaser-blood: unsupported target: $ztarget" >&2
    exit 2
    ;;
esac

version="${GORELEASER_CURRENT_TAG:-${VERSION:-}}"
if [[ -z "$version" ]]; then
  version="$(git -C "$root" describe --tags --always 2>/dev/null || echo 0.0.0-dev)"
fi
export VERSION="$version"

work="$root/build/goreleaser/$ztarget"
rm -rf "$work"
mkdir -p "$work"
bin_dir="$root/$prefix_dir/bin"
rm -rf "$root/$prefix_dir"
mkdir -p "$bin_dir"
app="$root/build/cross-src/app"

if [[ "$btarget" == *-app ]]; then
  bundle="$work/Vein of Sound.app"
  bash "$root/scripts/build-target.sh" "$btarget" "$bundle" >&2
  cp "$bundle/Contents/MacOS/Vein-of-Sound" "$bin_dir/vein"
elif [[ "$btarget" == *-appimage ]]; then
  image="$work/vein.AppImage"
  bash "$root/scripts/build-target.sh" "$btarget" "$image" >&2
  raw="$app/dist/.build/veinofsound-linux-$arch"
  if [[ ! -f "$raw" ]]; then
    echo "goreleaser-blood: built linux binary not found at $raw" >&2
    exit 1
  fi
  cp "$raw" "$bin_dir/vein"
fi
rm -rf "$app/dist"
