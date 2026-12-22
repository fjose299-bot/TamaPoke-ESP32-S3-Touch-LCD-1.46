#!/usr/bin/env bash
# Build the experimental Waveshare ESP32-S3-Touch-LCD-1.46 variant.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/out146}"

mkdir -p "$OUT"
trap 'rm -f "$ROOT/partitions.csv"' EXIT
cp "$ROOT/boards/146/partitions.csv" "$ROOT/partitions.csv"
arduino-cli compile \
  --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=custom" \
  --build-property "compiler.cpp.extra_flags=-DBOARD_AMOLED_146=1" \
  --build-path "$OUT" \
  "$ROOT"
