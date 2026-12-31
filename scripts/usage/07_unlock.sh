#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."
if ! python3 -c 'import gi; gi.require_version("JavaScriptCore", "4.1"); from gi.repository import JavaScriptCore' >/dev/null 2>&1; then
  echo "skipped linux unlocker: python3-gi JavaScriptCore is missing"
  exit 0
fi
mkdir -p out
if [ ! -x out/vein ] || [ -n "$(find packages -type f \( -name '*.blood' -o -name '*.c' -o -name '*.h' \) -newer out/vein 2>/dev/null)" ]; then
  bash scripts/build-bin "$PWD/out/vein" >/dev/null 2>&1
fi
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT

refuses() {
  local status=0
  out/vein unlock "$@" >"$dir/said" 2>"$dir/why" || status=$?
  [ "$status" = 1 ] && [ ! -s "$dir/said" ] && [ "$(wc -l <"$dir/why")" = 1 ] || { echo "not refused in one line: $*"; exit 1; }
}

echo '_result.sig = s => `s:${s}`; _result.n = n => `n:${n}`' >"$dir/good.js"
echo '_result.sig = s => s; _result.n = n => undefined' >"$dir/half.js"
echo 'x{{{' >"$dir/broken.js"
printf '\xff\xfe' >"$dir/binary.js"
: >"$dir/empty.js"

[ "$(out/vein unlock unlock "$dir/good.js" abc xyz)" = $'s:abc\nn:xyz' ]
for name in half broken binary empty missing; do refuses unlock "$dir/$name.js" abc xyz; done
refuses prepare "$dir/broken.js" "$dir/out.js"
[ ! -e "$dir/out.js" ]

if [ "$(uname)" = Linux ]; then
  scripts/cc -std=c17 -O2 -Wall -Wextra -Werror -pthread -Ipackages/innertube/c \
    packages/innertube/c/jsc_unlock_linux.c scripts/jsc_unlock_linux_test.c -o "$dir/jsc_unlock_test"
  "$dir/jsc_unlock_test" "$dir"
  scripts/cc -std=c17 -O2 -Wall -Wextra -Werror -pthread -DTEST_MISSING_LIB -Ipackages/innertube/c \
    scripts/jsc_unlock_linux_test.c -o "$dir/missing_lib_test"
  "$dir/missing_lib_test" "$dir/good.js"
fi
echo "checked linux unlocker: native JSC, missing-library fallback, and broken scripts refused in one line"
