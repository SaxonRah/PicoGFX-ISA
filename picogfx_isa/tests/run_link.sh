#!/bin/sh
set -eu
cd "$(dirname "$0")"
out="$(mktemp)"
trap 'rm -f "$out"' EXIT
s="${1:-../../shared/src}"
flags="-std=gnu11 -Wall -Wextra -Werror -O2 -I mock_sdk -I ../common ${SANITIZE:-}"
${CC:-cc} $flags fw_test.c -o "$out"
"$out"
${CC:-cc} $flags -Wno-unused-function -I mock_dos -I "$s" mailbox_test.c ../host/mailbox.c ../daughter/turns.c ../common/pgfx_commands.c ../common/pgfx_screen.c ../common/pgfx_3d.c ../common/pgfx_tri.c \
    "$s/gfx.c" "$s/gfx_triangle.c" "$s/gfx_font5x7.c" -lm -lpthread -o "$out"
"$out"
${CC:-cc} $flags -Wno-unused-function -I "$s" show_test.c -o "$out"
"$out"
"${PYTHON:-python3}" link_sim.py
