#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/tools/sdcard/mons"
STAGING="$ROOT/tools/build/spritefs146"
OUT="${1:-$ROOT/tools/build/storage146.littlefs.bin}"
COUNT="${2:-75}"
IMG_SIZE=$((0xCEF000))

MKLITTLEFS=""
for c in \
  "$HOME/.arduino15/packages/esp32/tools/mklittlefs/"*/mklittlefs \
  "$(command -v mklittlefs || true)"; do
  if [[ -x "$c" ]]; then MKLITTLEFS="$c"; break; fi
done
if [[ -z "$MKLITTLEFS" || ! -x "$MKLITTLEFS" ]]; then
  echo "mklittlefs not found" >&2
  exit 1
fi

rm -rf "$STAGING"
mkdir -p "$STAGING/mons" "$(dirname "$OUT")"
for n in $(seq 1 "$COUNT"); do
  f=$(printf "p%03d.bin" "$n")
  if [[ -f "$SRC/$f" ]]; then
    cp "$SRC/$f" "$STAGING/mons/$f"
  else
    echo "missing $f" >&2
    exit 1
  fi
done
python3 "$ROOT/tools/make_thumbs.py" --count "$COUNT" --out "$STAGING/mons/thumbs.bin"
"$MKLITTLEFS" -c "$STAGING" -b 4096 -p 256 -s "$IMG_SIZE" "$OUT"
ls -l "$OUT"
