#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."
mkdir -p out
dir=$(mktemp -d out/audio.XXXXXX)
trap 'rm -rf "$dir"' EXIT
case "$(uname -m)" in
  x86_64 | amd64) arch=amd64 ;;
  aarch64 | arm64) arch=arm64 ;;
  *) arch=amd64 ;;
esac
ff="out/ffmpeg-linux-$arch"
[[ -d "$ff/include" ]] || scripts/ffmpeg "$arch" >/dev/null
build() { scripts/cc -std=c17 -Wall -Wextra -pthread -Ipackages/audio/c "$@"; }

build -I"$ff/include" scripts/engine_test.c packages/audio/c/chunk_io.c \
  -L"$ff/lib" -lavformat -lavcodec -lavutil -lswresample -lmbedtls -lm -ldl -o "$dir/engine_test"
if [ "$(uname)" = Darwin ]; then
  build -Iscripts/fakes scripts/sink_linux_test.c -o "$dir/sink_linux_test"
else
  build scripts/sink_linux_test.c -o "$dir/sink_linux_test"
fi
build -Iscripts/fakes scripts/sink_macos_test.c -o "$dir/sink_macos_test"
for name in engine_test sink_linux_test sink_macos_test; do
  timeout 30 "$dir/$name" "$dir" || { echo "$name failed"; exit 1; }
done
echo "checked output recovery, interruptible waits, pause and failure types"
