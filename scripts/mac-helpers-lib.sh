#!/usr/bin/env bash
# Compile the macOS helper implementations into a static archive linked into the
# single vein binary. On macOS this uses the system SDK; cross builds use zig cc
# with the macOS SDK. The resulting archive is ignored by git.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
out="$root/packages/helpers/macdeps"
rm -rf "$out"
mkdir -p "$out"

sources=(
  "$root/packages/helpers/c/signin_macos.m"
  "$root/packages/helpers/c/update_macos.m"
  "$root/packages/helpers/c/unlock_macos.m"
)
objects=()
for src in "${sources[@]}"; do
  objects+=("$out/$(basename "${src%.m}").o")
done

if [[ "$(uname -s)" = Darwin ]]; then
  cc=(clang -fobjc-arc -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=15.0)
  ar_bin=(ar)
else
  sdk="${MACOS_SDK:-}"
  if [[ -z "$sdk" ]]; then
    sdk="${XDG_CACHE_HOME:-$HOME/.cache}/rterm/MacOSX14.5.sdk"
  fi
  zig="${ZIG_REAL:-$(command -v zig || true)}"
  if [[ -z "$zig" || ! -d "$sdk" ]]; then
    echo "mac-helpers-lib: needs zig and a macOS SDK (set MACOS_SDK)" >&2
    exit 1
  fi
  cc=("$zig" cc -target aarch64-macos.15.0 -isysroot "$sdk" \
    -I "$sdk/usr/include" -F "$sdk/System/Library/Frameworks" \
    -iframework "$sdk/System/Library/Frameworks" \
    -fobjc-arc -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=15.0)
  ar_bin=("$zig" ar)
fi

for i in "${!sources[@]}"; do
  "${cc[@]}" -c "${sources[$i]}" -o "${objects[$i]}"
done
"${ar_bin[@]}" rcs "$out/libvein_helpers.a" "${objects[@]}"
rm -f "${objects[@]}"
