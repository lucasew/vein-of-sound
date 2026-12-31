#!/usr/bin/env bash
# Compile the native AppKit/Metal pkg/ui host into a static archive. The cross
# build then links this archive into the single vein executable instead of
# injecting the software CoreGraphics fallback host.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
out="${1:-$root/packages/ui-macdeps}"
sdk="${MACOS_SDK:-}"
if [[ -z "$sdk" ]]; then
  sdk="${XDG_CACHE_HOME:-$HOME/.cache}/rterm/MacOSX14.5.sdk"
fi
zig="${ZIG_REAL:-$(command -v zig || true)}"
if [[ -z "$zig" || ! -d "$sdk" ]]; then
  echo "mac-ui-lib: needs zig and a macOS SDK (set MACOS_SDK)" >&2
  exit 1
fi

hash="$(perl -0777 -ne 'if (/LockedDep \{\s*name: "ui".*?hash: "blake3:([0-9a-f]+)"/s) { print $1 }' "$root/package.lock")"
uidir=""
find_ui() {
  for base in "${XDG_CACHE_HOME:-$HOME/.cache}/blood" "$HOME/.cache/blood" "$HOME/Library/Caches/blood"; do
    candidate="$base/v1/pkgs/$hash/mac"
    if [[ -f "$candidate/shell_mac.m" && -f "$candidate/metal_mac.m" && -f "$candidate/a11y_mac.m" ]]; then
      uidir="$candidate"
      return 0
    fi
  done
  return 1
}
find_ui || true
if [[ -z "$uidir" ]]; then
  blood_bin="${BLOOD:-$(command -v blood || true)}"
  if [[ -n "$blood_bin" ]]; then
    "$blood_bin" pkg fetch >/dev/null 2>&1 || true
  fi
  find_ui || true
fi
if [[ -z "$uidir" ]]; then
  echo "mac-ui-lib: pkg/ui mac host not found for lock hash $hash" >&2
  exit 1
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
for src in shell_mac.m metal_mac.m a11y_mac.m; do
  "$zig" cc -target aarch64-macos.15.0 -isysroot "$sdk" \
    -I "$sdk/usr/include" -F "$sdk/System/Library/Frameworks" \
    -iframework "$sdk/System/Library/Frameworks" \
    -I "$uidir" -std=c23 -fobjc-arc -O2 \
    -c "$uidir/$src" -o "$work/${src%.m}.o"
done
rm -rf "$out"
mkdir -p "$out"
"$zig" ar rcs "$out/libvein_uimac.a" "$work"/*.o
