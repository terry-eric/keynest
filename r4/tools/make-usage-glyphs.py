"""Draw the letters of the AI usage page, once for the firmware and once for the website.

The fonts inside the screen have no Chinese, so every letter becomes a few filled rectangles in seven
shades. The shapes come from Noto Sans TC (SIL Open Font License 1.1). Run again only to change the letters.
"""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
ASCII = "".join(map(chr, range(32, 127)))
CHINESE = "小時分天每週已重置等待電腦傳送用量資料讀不到請在執行音燈光麥克風增益後今昨剩餘"
# Name, size, weight (100 to 900), letters.
FONTS = (("small", 13, 400, ASCII + "".join(sorted(set(CHINESE)))),
         ("mid", 16, 500, "0123456789%"),
         ("name", 20, 500, ASCII),
         ("big", 25, 500, ".0123456789BKMT"))
ROWS = 40
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--font", type=Path, default=Path("C:/Windows/Fonts/NotoSansTC-VF.ttf"))
args = parser.parse_args()


def shape(font, letter, rows):
    """Returns the width and the rectangles (shade, x, y, w, h) of one letter."""
    width = round(font.getlength(letter))
    image = Image.new("L", (width, 80))
    ImageDraw.Draw(image).text((0, 0), letter, font=font, fill=255)
    if image.crop((0, rows, width, 80)).getbbox():
        raise SystemExit("Too tall: " + letter)
    shade = [[(image.getpixel((x, y)) * 14 + 255) // 510 for x in range(width)] for y in range(rows)]
    rects, open_runs = [], {}
    for y in range(rows + 1):
        runs, x = {}, 0
        while y < rows and x < width:
            level, start = shade[y][x], x
            while x < width and shade[y][x] == level:
                x += 1
            if level:
                runs[level, start, x - start] = y
        for run in runs:
            runs[run] = open_runs.pop(run, y)  # The same run as in the row above makes one taller rectangle.
        rects += [(level, x0, y0, w, y - y0) for (level, x0, w), y0 in open_runs.items()]
        open_runs = runs
    return width, sorted(rects, key=lambda r: (r[2], r[1]))


header = ["#pragma once", "// Made by r4/tools/make-usage-glyphs.py from Noto Sans TC, SIL Open Font License 1.1.",
          "#include <stdint.h>",
          "typedef struct { uint16_t code, first; uint8_t width, count; } usage_glyph_t;",
          "typedef struct { const usage_glyph_t *glyph; const uint8_t (*rect)[4]; uint16_t count; } usage_font_t;",
          "// One rectangle: shade*32+x, y, width, height."]
js = ['"use strict";', "// Made by r4/tools/make-usage-glyphs.py from Noto Sans TC, SIL Open Font License 1.1.",
      "// Each letter: width, then shade*32+x, y, width and height of every rectangle in hexadecimal.", "const KN_USAGE_FONTS = {"]
for name, size, weight, letters in FONTS:
    font = ImageFont.truetype(str(args.font), size)
    font.set_variation_by_axes([weight])
    glyphs, rects = [], []
    js.append(f"  {name}:{{letters:{{")
    for letter in sorted(letters):
        width, found = shape(font, letter, ROWS)
        packed = [(level * 32 + x, y, w, h) for level, x, y, w, h in found]
        if width > 31:
            raise SystemExit("Too wide: " + letter)
        glyphs.append((ord(letter), len(rects), width, len(packed)))
        rects += packed
        js.append(f'    {ord(letter)}:[{width}, "{b"".join(map(bytes, packed)).hex()}"],')
    js.append("  }},")
    flat = ["{%d,%d,%d,%d}" % r for r in rects]
    header.append(f"static const uint8_t usage_{name}_rects[][4] = {{")
    header += ["    " + ",".join(flat[i:i + 12]) + "," for i in range(0, len(flat), 12)]
    header.append("};")
    flat = ["{%d,%d,%d,%d}" % g for g in glyphs]
    header.append(f"static const usage_glyph_t usage_{name}_glyphs[] = {{")
    header += ["    " + ",".join(flat[i:i + 8]) + "," for i in range(0, len(flat), 8)]
    header.append("};")
    header.append(f"static const usage_font_t usage_{name} = {{usage_{name}_glyphs,usage_{name}_rects,{len(glyphs)}}};")
    print(f"{name}: {len(glyphs)} letters, {len(rects)} rectangles, {len(rects) * 4 + len(glyphs) * 6} bytes")
js += ["};", 'if (typeof module === "object" && module.exports) module.exports = KN_USAGE_FONTS;']
(ROOT / "r4/firmware/keyboard/main/usage_glyphs.h").write_text("\n".join(header) + "\n", encoding="utf-8", newline="\n")
(ROOT / "web-console/usage-glyphs.js").write_text("\n".join(js) + "\n", encoding="utf-8", newline="\n")
