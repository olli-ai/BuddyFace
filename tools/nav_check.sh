#!/usr/bin/env bash
# The packet and trip rules of drive mode (main/nav.c), on the host. CC picks the compiler.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CC:-cc} -std=gnu11 -Wall -Wextra -g -O1 ${CFLAGS:-} -Imain tools/nav_check.c main/nav.c -o "$out/nav_check"
"$out/nav_check"
# And the trip tools/nav_sim.py plays, in the pieces it would send.
for py in python3 python; do
  "$py" -c '' 2>/dev/null || continue
  "$py" tools/nav_sim.py --dry-run | "$out/nav_check" -
  break
done
