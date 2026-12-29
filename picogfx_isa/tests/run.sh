#!/bin/sh
set -eu
cd "$(dirname "$0")"
# Optionally pass the source root of a MicroRender checkout under test.
MR_SRC=${1:-../../shared/src}
test -f "$MR_SRC/gfx.c" || { echo "MicroRender shared/src not found: $MR_SRC"; exit 1; }
out="$(mktemp)"
trap 'rm -f "$out"' EXIT
${CC:-cc} -std=c11 -O2 -Wall -Wextra -Werror ${SANITIZE:-} -I../common -I"$MR_SRC" \
  test.c ../common/pgfx_commands.c ../common/pgfx_screen.c ../common/pgfx_3d.c ../common/pgfx_tri.c "$MR_SRC"/gfx.c "$MR_SRC"/gfx_triangle.c "$MR_SRC"/gfx_font5x7.c -lm -o "$out"
"$out"
"$out" sync | "${PYTHON:-python3}" video_sim.py
${CC:-cc} -std=gnu11 -O2 -Wall -Wextra -Werror ${SANITIZE:-} -I../common pack_test.c ../common/pgfx_screen.c -o "$out"
"$out"
${CC:-cc} -std=gnu11 -O2 -Wall -Wextra -Werror ${SANITIZE:-} -I../common test_3d.c ../common/pgfx_3d.c ../common/pgfx_tri.c -lm -o "$out"
"$out"
${CC:-cc} -std=gnu11 -O2 -Wall -Wextra -Werror ${SANITIZE:-} -I../common test_tri.c ../common/pgfx_tri.c ../common/pgfx_3d.c -lm -o "$out"
for part in 1 2 3 4; do "$out" $part & pids="${pids:-} $!"; done
for p in $pids; do wait "$p"; done
