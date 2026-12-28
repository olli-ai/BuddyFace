#!/usr/bin/env python3
"""Bake the Buddy in a helmet that waits for the phone: main/generated/nav_buddy.c.

    python tools/bake_nav_buddy.py [preview.png]      # needs Pillow

The same drawing as the logo of the Buddy Nav phone app: Sprout, in 900x900 units. It is
laid over black, because the directions screen is black, and stored at twice the size it
is shown at, because nav_ui.c turns it to the glass's angle.
"""
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parent.parent / "main/generated/nav_buddy.c"
PX = 180            # stored; shown at half of it
OVER = 8            # drawn this much larger, then averaged down
SCALE = 0.1 * PX / 90
MID = (450, 457)

EAR = [(95, "C2E768"), (430, "ADD552")]
INNER = [(165, "8FB244"), (340, "769931")]
BODY = [(230, "CBEB80"), (436, "BFE36C"), (643, "B4D961"), (820, "9BC14A")]
HELMET = [(140, "FF9A4D"), (400, "F0601E")]

# (paint, opacity, stroke width or 0 to fill, path); E is an ellipse: centre and radii
SHAPES = [
    (EAR, 1, 0, "M102,425C104,330 125,200 160,130C185,85 235,85 268,115C300,143 335,195 362,242L398,305L330,390L140,440"),
    (INNER, 1, 0, "M158,335C160,280 172,210 188,178C198,158 222,158 240,175C262,195 285,228 302,257C245,280 200,310 170,338C162,344 157,342 158,335"),
    (EAR, 1, 0, "M798,425C796,330 775,200 740,130C715,85 665,85 632,115C600,143 565,195 538,242L502,305L570,390L760,440"),
    (INNER, 1, 0, "M742,335C740,280 728,210 712,178C702,158 678,158 660,175C638,195 615,228 598,257C655,280 700,310 730,338C738,344 743,342 742,335"),
    (BODY, 1, 0, "M450,230C620,230 745,310 800,420C835,480 852,525 852,578C852,730 690,820 450,820C210,820 48,730 48,578C48,525 65,480 100,420C155,310 280,230 450,230"),
    ("C8E478", 1, 0, "E288,490 60,105"),
    ("C8E478", 1, 0, "E612,490 60,105"),
    ("C8E478", 1, 0, "E450,608 108,124"),
    (HELMET, 1, 0, "M84,414C84,225 240,140 450,140C660,140 816,225 816,414C700,352 580,330 450,330C320,330 200,352 84,414"),
    ("C9460F", 1, 34, "M88,408C204,346 322,322 450,322C578,322 696,346 812,408"),
    ("FFFFFF", .4, 20, "M178,300C210,248 262,212 322,194"),
    ("FFFFFF", 1, 0, "M450,170L508,288L450,261L392,288"),
    ("274018", 1, 0, "E288,490 60,67"),
    ("274018", 1, 0, "E612,490 60,67"),
    ("FFFFFF", 1, 0, "E308,466 17,17"),
    ("FFFFFF", 1, 0, "E632,466 17,17"),
    ("274018", 1, 22, "M388,563Q450,633 512,563"),
]


def rgb(text):
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


def at(x, y):
    """A point of the drawing, in pixels of the large picture."""
    k = SCALE * OVER
    return (x - MID[0]) * k + PX * OVER / 2, (y - MID[1]) * k + PX * OVER / 2


def points(path):
    out = []
    for op, args in re.findall(r"([MLCQ])([^MLCQ]*)", path):
        n = [float(v) for v in re.findall(r"[\d.]+", args)]
        ctrl = list(zip(n[::2], n[1::2]))
        if op in "ML":
            out += ctrl
            continue
        ctrl = [out[-1]] + ctrl
        for i in range(1, 65):
            row, t = ctrl, i / 64
            while len(row) > 1:
                row = [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for a, b in zip(row, row[1:])]
            out.append(row[0])
    return [at(*p) for p in out]


def mask(path, width):
    m = Image.new("L", (PX * OVER,) * 2)
    d = ImageDraw.Draw(m)
    if path[0] == "E":
        x, y, rx, ry = (float(v) for v in re.findall(r"[\d.]+", path))
        d.ellipse([*at(x - rx, y - ry), *at(x + rx, y + ry)], fill=255)
    elif width:
        r, line = width * SCALE * OVER / 2, points(path)
        for (x0, y0), (x1, y1) in zip(line, line[1:]):      # a round pen, drawn along the path
            for i in range(9):
                x, y = x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8
                d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    else:
        d.polygon(points(path), fill=255)
    return m


def paint(what):
    img = Image.new("RGB", (PX * OVER,) * 2)
    if isinstance(what, str):
        img.paste(rgb(what), [0, 0, *img.size])
        return img
    d = ImageDraw.Draw(img)
    stops = [(at(0, y)[1], rgb(c)) for y, c in what]
    for y in range(img.height):
        c = stops[0][1] if y <= stops[0][0] else stops[-1][1]
        for (y0, a), (y1, b) in zip(stops, stops[1:]):
            if y0 < y <= y1:
                c = tuple(round(u + (v - u) * (y - y0) / (y1 - y0)) for u, v in zip(a, b))
        d.line([0, y, img.width, y], fill=c)
    return img


def main():
    img = Image.new("RGB", (PX * OVER,) * 2)
    for what, opacity, width, path in SHAPES:
        img.paste(paint(what), mask=mask(path, width).point(lambda v, o=opacity: round(v * o)))
    img = img.resize((PX, PX), Image.BOX)
    if len(sys.argv) > 1:
        img.save(sys.argv[1])
    px = [(r >> 3) << 11 | (g >> 2) << 5 | b >> 3 for r, g, b in img.convert("RGB").get_flattened_data()]
    rows = ["    " + ",".join(f"0x{v:04x}" for v in px[i:i + 12]) + "," for i in range(0, len(px), 12)]
    OUT.write_text("\n".join([
        "/* Generated by tools/bake_nav_buddy.py; do not edit. RGB565 over black. */",
        '#include "nav_buddy.h"', "",
        "const uint16_t nav_buddy[NAV_BUDDY_PX * NAV_BUDDY_PX] = {", *rows, "};", ""]), newline="\n")
    OUT.with_suffix(".h").write_text("\n".join([
        "/* Generated by tools/bake_nav_buddy.py; do not edit. */", "#pragma once", "#include <stdint.h>", "",
        f"#define NAV_BUDDY_PX {PX}       /* twice the size it is shown at */",
        "extern const uint16_t nav_buddy[NAV_BUDDY_PX * NAV_BUDDY_PX];", ""]), newline="\n")


main()
