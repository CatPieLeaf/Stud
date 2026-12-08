#!/usr/bin/env python3
"""Writes ui/resources/stud-title.svg: "Stud" in Boblox Classic, with a gradient outline.

The glyphs become plain paths, so the font is needed only to run this, never by Stud.
Stud draws the file itself (logo.cpp) and swaps in the colours chosen in Settings, so keep
its shape: one <path id="letters"> in <defs>, a <linearGradient id="outline">, then two
<use>s of the letters, the outline first and the text over it.

    tools/make-logo.py path/to/BobloxClassic.ttf
"""

import sys
from pathlib import Path

from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

WORD = "Stud"
TEXT = "#1e1e1e"
# Left to right across the word, as the old title had them.
STOPS = ["#e2dc5c", "#84e0c6", "#b2c6f2", "#a462e2", "#e65cab"]
# The outline's width as a share of the letters' height, measured on the old title.
OUTLINE = 0.0627


def main() -> None:
    font = TTFont(sys.argv[1])
    glyphs = font.getGlyphSet()
    cmap = font.getBestCmap()

    # Set the word on one line, y down, and find its bounds.
    pen = SVGPathPen(glyphs)
    bounds = BoundsPen(glyphs)
    x = 0
    for char in WORD:
        name = cmap[ord(char)]
        flip = (1, 0, 0, -1, x, 0)
        glyphs[name].draw(TransformPen(pen, flip))
        glyphs[name].draw(TransformPen(bounds, flip))
        x += font["hmtx"][name][0]
    left, top, right, bottom = bounds.bounds
    width = OUTLINE * (bottom - top)
    pad = width * 1.5
    view = (left - pad, top - pad, right - left + 2 * pad, bottom - top + 2 * pad)

    stops = "\n".join(
        f'      <stop offset="{i / (len(STOPS) - 1):g}" stop-color="{c}"/>' for i, c in enumerate(STOPS)
    )
    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="{' '.join(f'{v:g}' for v in view)}">
  <defs>
    <path id="letters" d="{pen.getCommands()}"/>
    <linearGradient id="outline" gradientUnits="userSpaceOnUse" x1="{left:g}" y1="{top:g}" x2="{right:g}" y2="{bottom:g}">
{stops}
    </linearGradient>
  </defs>
  <use xlink:href="#letters" fill="url(#outline)" stroke="url(#outline)" stroke-width="{2 * width:g}" stroke-linejoin="round"/>
  <use xlink:href="#letters" fill="{TEXT}"/>
</svg>
"""
    out = Path(__file__).resolve().parent.parent / "ui" / "resources" / "stud-title.svg"
    out.write_text(svg)
    print(out)


if __name__ == "__main__":
    main()
