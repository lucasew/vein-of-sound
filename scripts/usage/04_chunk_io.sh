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
scripts/cc -std=c17 -pthread -Ipackages/audio/c -I"$ff/include" scripts/chunk_io_test.c \
  -L"$ff/lib" -lavformat -lavcodec -lswresample -lavutil -lmbedtls -lm -ldl -o "$dir/chunk_io_test"
"$dir/chunk_io_test"
echo "checked truncated stream retries, refill after stalls, interruptible reads and normal EOF"
