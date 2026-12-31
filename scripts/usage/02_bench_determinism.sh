#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."

a="$(./out/vein --bench fixtures 50)"
b="$(./out/vein --bench fixtures 50)"
if [ "$a" != "$b" ]; then
  echo "non-deterministic bench output:"
  echo "run 1: $a"
  echo "run 2: $b"
  exit 1
fi
echo "checked determinism: 50-iter bench output identical across runs"
