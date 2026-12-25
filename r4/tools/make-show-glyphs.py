"""Draw the built-in show words as small bitmaps, once for the firmware and once for the website.

The shapes come from Noto Sans TC (SIL Open Font License 1.1). Run again only to change the words.
"""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
WORDS = ("生日快樂", "火鍋", "拉麵", "便當", "壽司", "咖哩", "披薩", "騙你的")
# In the order of the built-in holidays in show_days.h, from New Year's Day.
GREETINGS = ("新年快樂", "除夕快樂", "新春快樂", "元宵快樂", "情人節快樂", "兒童節快樂", "母親節快樂", "端午安康", "父親節快樂", "七夕快樂", "中秋快樂", "國慶快樂", "萬聖節快樂", "聖誕快樂")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--font", type=Path, default=Path("C:/Windows/Fonts/NotoSansTC-VF.ttf"))
args = parser.parse_args()


def shape(text, size, weight):
    font = ImageFont.truetype(str(args.font), size)
    font.set_variation_by_name(weight)
    image = Image.new("L", (size * (len(text) + 1), size * 2))
    ImageDraw.Draw(image).text((size // 2, size // 4), text, font=font, fill=255)
    image = image.point(lambda v: 255 if v > 118 else 0)
    image = image.crop(image.getbbox())
    w, h = image.size
    rows = [[1 if image.getpixel((x, y)) else 0 for x in range(w)] for y in range(h)]
    data = [sum(bit << (7 - i) for i, bit in enumerate(row[x:x + 8])) for row in rows for x in range(0, w, 8)]
    return w, h, data


glyphs = [(f"word{i}", text, shape(text, 22, "Bold")) for i, text in enumerate(WORDS)]
glyphs += [(f"digit{i}", str(i), shape(str(i), 27, "Black")) for i in range(10)]
glyphs.append(("sad", ":(", shape(":(", 24, "Black")))
glyphs += [(f"greeting{i}", text, shape(text, 22, "Bold")) for i, text in enumerate(GREETINGS)]

c = ["#pragma once", "// Made by r4/tools/make-show-glyphs.py from Noto Sans TC, SIL Open Font License 1.1.", "#include <stdint.h>"]
for name, text, (w, h, data) in glyphs:
    c.append(f"static const uint8_t glyph_{name}[] = {{ // {text}")
    c += ["    " + ",".join(f"0x{v:02x}" for v in data[i:i + 24]) + "," for i in range(0, len(data), 24)]
    c.append("};")
c.append("static const show_text_t show_words[] = {" + ",".join(f"{{{g[0]},{g[1]},glyph_{n}}}" for n, _, g in glyphs[:8]) + "};")
c.append("static const show_text_t show_digits[] = {" + ",".join(f"{{{g[0]},{g[1]},glyph_{n}}}" for n, _, g in glyphs[8:18]) + "};")
c.append("static const show_text_t show_sad = {%d,%d,glyph_sad};" % glyphs[18][2][:2])
c.append("static const show_text_t show_greetings[] = {" + ",".join(f"{{{g[0]},{g[1]},glyph_{n}}}" for n, _, g in glyphs[19:]) + "};")
(ROOT / "r4/firmware/keyboard/main/show_glyphs.h").write_text("\n".join(c) + "\n", encoding="utf-8", newline="\n")

js = ['"use strict";', "// Made by r4/tools/make-show-glyphs.py from Noto Sans TC, SIL Open Font License 1.1.", "const KN_SHOW_GLYPHS = ["]
js += [f'  [{g[0]}, {g[1]}, "{bytes(g[2]).hex()}"], // {text}' for _, text, g in glyphs]
js += ["];", "if (typeof module === \"object\" && module.exports) module.exports = KN_SHOW_GLYPHS;"]
(ROOT / "web-console/show-glyphs.js").write_text("\n".join(js) + "\n", encoding="utf-8", newline="\n")
print(", ".join(f"{name} {g[0]}x{g[1]}" for name, _, g in glyphs), "|", sum(len(g[2]) for *_, g in glyphs), "bytes")
