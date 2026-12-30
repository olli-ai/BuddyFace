#!/usr/bin/env bash
# Drive mode's rules on the host: packets and trips (main/nav.c), what a turn is and what is
# said when (nav_turn.c, nav_say.c, nav_clip.c). CC picks the compiler.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
flags="-std=gnu11 -Wall -Wextra -g -O1 ${CFLAGS:-} -Imain"
${CC:-cc} $flags tools/nav_check.c main/nav.c -o "$out/nav_check" &
${CC:-cc} $flags tools/nav_say_check.c main/nav.c main/nav_turn.c main/nav_say.c main/nav_clip.c -lm -o "$out/nav_say_check"
wait $!
"$out/nav_check"
"$out/nav_say_check" main/generated/nav_voice.bin
# And the trip tools/nav_sim.py plays, in the pieces it would send.
for py in python3 python; do
  "$py" -c '' 2>/dev/null || continue
  "$py" tools/nav_sim.py --dry-run | "$out/nav_check" -
  break
done
