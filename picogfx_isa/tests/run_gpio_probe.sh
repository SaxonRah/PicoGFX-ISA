#!/bin/sh
set -eu
cd "$(dirname "$0")"
out="$(mktemp)"
trap 'rm -f "$out"' EXIT
for board in host daughter; do
    flag=
    if [ "$board" = daughter ]; then flag=-DPGFX_PROBE_DAUGHTER=1; fi
    ${CC:-cc} -std=c11 -O2 -Wall -Wextra -Werror -I mock_sdk $flag gpio_probe_test.c -o "$out"
    "$out"
done
