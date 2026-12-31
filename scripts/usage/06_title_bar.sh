#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."
[ "$(uname)" = Linux ] || { echo "skipped title bar: it is a Linux check"; exit 0; }
mkdir -p out
dir=$(mktemp -d out/title.XXXXXX)
trap 'rm -rf "$dir"' EXIT
scripts/cc -std=gnu17 -Wall -Wextra -Werror -Ipackages/gui/c scripts/title_bar_linux_test.c -o "$dir/title_bar_test"
"$dir/title_bar_test"
echo "checked title bar: XWayland only where Wayland offers no title bar and XWayland opens"
