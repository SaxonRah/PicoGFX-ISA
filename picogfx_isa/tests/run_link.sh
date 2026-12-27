#!/bin/sh
set -eu
cd "$(dirname "$0")"
out="$(mktemp)"
trap 'rm -f "$out"' EXIT
${CC:-cc} -std=c11 -Wall -Wextra -Werror -O2 -I mock_sdk -I ../common link_test.c -o "$out"
"$out"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -DGFX_LINK_ONLY=1 -I mock_sdk -I ../common -fsyntax-only ../host/main.c
echo "PASS: host link bench native syntax check (mock Pico SDK)"
