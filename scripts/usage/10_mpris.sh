#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."
[ "$(uname)" = Linux ] || { echo "skipped mpris: it is a Linux check"; exit 0; }
if ! command -v dbus-run-session >/dev/null; then
  echo "skipped mpris: dbus-run-session is missing"
  exit 0
fi
mkdir -p out
dir=$(mktemp -d out/mpris.XXXXXX)
trap 'rm -rf "$dir"' EXIT
scripts/cc -std=gnu17 -g -Wall -Wextra -Werror -pthread -Ipackages/gui/c \
  packages/gui/c/now_playing_linux.c scripts/mpris_test.c -ldl -o "$dir/mpris_test"
dbus-run-session -- "$dir/mpris_test"
