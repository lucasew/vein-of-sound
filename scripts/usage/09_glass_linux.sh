#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."
[ "$(uname)" = Linux ] || { echo "skipped linux visibility: it is a Linux check"; exit 0; }
mkdir -p out
dir=$(mktemp -d out/glass.XXXXXX)
trap 'rm -rf "$dir"' EXIT
scripts/cc -std=gnu17 -Wall -Wextra -Werror -pthread -Ipackages/gui/c scripts/glass_linux_test.c -ldl -o "$dir/glass_test"
"$dir/glass_test"
echo "checked linux visibility: X11 hidden states, and always visible on Wayland"
