#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The page's UPI engine (web/lib/upi/): the suite's own (music-suite packages/upi/src, CC0), copied as it is so the
# page parses, shapes and previews rhythms exactly as the suite and core/upi.c (checked against it) do. Run after the
# suite's engine changes:  sh tools/sync_upi.sh [path/to/music-suite]
set -eu
cd "$(dirname "$0")/.."
SUITE=${1:-${MTILT_SUITE:-${MUSIC_SUITE:-}}}
if [ -z "$SUITE" ]; then SUITE=../mtilt-suite; [ -d "$SUITE" ] || SUITE=../music-suite; fi
SRC="$SUITE/packages/upi/src"
REV=$(git -C "$SUITE" rev-parse --short HEAD 2>/dev/null || echo unknown)
mkdir -p web/lib/upi
for f in upi.js rhythm.js progressive.js rng.js; do
  { echo "// Copied from music-suite packages/upi/src/$f at $REV (CC0-1.0) by tools/sync_upi.sh: do not edit here."
    cat "$SRC/$f"; } > "web/lib/upi/$f"
done
echo "web/lib/upi: upi.js rhythm.js progressive.js rng.js from music-suite $REV"
