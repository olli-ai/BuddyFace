#!/usr/bin/env bash
# The directions screen (main/nav_ui.c) on the host: one PPM per state, into $1.
# Uses the LVGL that sim/build.sh builds; run that once first. CC picks the compiler and
# FACE_ROT the glass's angle, as there.
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-sim/frames/nav}
[ -f sim/liblvgl.a ] || { echo "no sim/liblvgl.a: run sim/build.sh once" >&2; exit 1; }
mkdir -p "$out"
${CC:-cc} ${SYSROOT:+-isysroot $SYSROOT} -std=gnu11 -O1 -Wall \
    -DLV_CONF_INCLUDE_SIMPLE -I sim -I components/lvgl -I main -I main/generated \
    sim/nav_main.c main/nav.c main/nav_ui.c main/turned.c main/generated/nav_font.c \
    main/generated/nav_buddy.c \
    sim/liblvgl.a -lm -o sim/frames/navsim
./sim/frames/navsim "$out"
