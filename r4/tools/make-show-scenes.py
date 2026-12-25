"""Draw the holiday scenes, once for the firmware and once for the website.

Everything here is drawn by this script. The lettering comes from Noto Sans TC and Noto Serif TC
(SIL Open Font License 1.1). The scene engine is show_scene.c, repeated by web-console/show-scene.js.
"""
import argparse
import base64
import math
import random
from pathlib import Path
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--fonts", type=Path, default=Path("C:/Windows/Fonts"))
args = parser.parse_args()
W, H, S = 240, 136, 6  # One cell is 2x2 screen pixels. S: drawn larger, then reduced for smooth edges.


# ---- Drawing ----
def rgb565(c):
    return c[0] >> 3 << 11 | c[1] >> 2 << 5 | c[2] >> 3


def blend(a, b, k):
    return tuple(round(x + (y - x) * k) for x, y in zip(a, b))


def font(name, size, weight):
    f = ImageFont.truetype(str(args.fonts / name), round(size * S))
    f.set_variation_by_name(weight)
    return f


class Art:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.image = Image.new("RGBA", (w * S, h * S))

    def on(self, draw, alpha=255):
        layer = Image.new("RGBA", self.image.size)
        draw(ImageDraw.Draw(layer))
        if alpha < 255:
            layer.putalpha(layer.getchannel("A").point(lambda v: v * alpha // 255))
        self.image.alpha_composite(layer)
        return self

    def poly(self, points, color, alpha=255):
        return self.on(lambda d: d.polygon([(x * S, y * S) for x, y in points], fill=color), alpha)

    def rect(self, x, y, w, h, color, alpha=255):
        return self.on(lambda d: d.rectangle((x * S, y * S, (x + w) * S - 1, (y + h) * S - 1), fill=color), alpha)

    def round(self, x, y, w, h, r, color):
        return self.on(lambda d: d.rounded_rectangle((x * S, y * S, (x + w) * S - 1, (y + h) * S - 1), r * S, fill=color))

    def oval(self, x, y, rx, ry, color, alpha=255):
        return self.on(lambda d: d.ellipse(((x - rx) * S, (y - ry) * S, (x + rx) * S, (y + ry) * S), fill=color), alpha)

    def disc(self, x, y, r, color, alpha=255):
        return self.oval(x, y, r, r, color, alpha)

    def arc(self, x, y, rx, ry, a, b, width, color, alpha=255):
        return self.on(lambda d: d.arc(((x - rx) * S, (y - ry) * S, (x + rx) * S, (y + ry) * S), a, b, fill=color, width=round(width * S)), alpha)

    def line(self, points, width, color):
        def draw(d):
            d.line([(x * S, y * S) for x, y in points], fill=color, width=max(1, round(width * S)), joint="curve")
            for x, y in points:
                r = width / 2
                d.ellipse(((x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S), fill=color)
        return self.on(draw)

    def text(self, x, y, value, f, color):
        return self.on(lambda d: d.text((x * S, y * S), value, font=f, fill=color, anchor="mm"))

    def sky(self, stops, y0=0, y1=None, band=4):  # Bands keep the number of rectangles small.
        y1 = y1 or self.h
        for y in range(y0, y1, band):
            k = (y - y0) / max(1, y1 - y0 - band)
            i = max(j for j, s in enumerate(stops) if s[0] <= k + 1e-9)
            a, b = stops[i], stops[min(i + 1, len(stops) - 1)]
            self.rect(0, y, self.w, min(band, y1 - y), blend(a[1], b[1], (k - a[0]) / (b[0] - a[0]) if b[0] > a[0] else 0))
        return self

    def paste(self, other, x, y, flip=False):
        image = other.image.transpose(Image.Transpose.FLIP_LEFT_RIGHT) if flip else other.image
        self.image.alpha_composite(image, (round(x * S), round(y * S))) if x >= 0 and y >= 0 else self.image.paste(image, (round(x * S), round(y * S)), image)
        return self

    def turned(self, angle):
        out = Art(self.w, self.h)
        out.image = self.image.rotate(angle, Image.Resampling.BICUBIC)
        return out

    def scaled(self, k):
        out = Art(max(1, round(self.w * k)), max(1, round(self.h * k)))
        out.image = self.image.resize(out.image.size, Image.Resampling.LANCZOS)
        return out

    def edged(self, color, r=1):  # A line around the shape, so it stands out from any background.
        mask = self.image.getchannel("A").filter(ImageFilter.MaxFilter(2 * round(r * S) // 2 * 2 + 1))
        out = Art(self.w, self.h)
        out.image = Image.new("RGBA", self.image.size, color + (255,))
        out.image.putalpha(mask)
        out.image.alpha_composite(self.image)
        return out


images, colors, data, names = [], [], bytearray(), {}


def fewer(codes, most):
    """Joins the pair of colours that is missed least, until "most" are left. Small bright details keep their own colour."""
    values, counts = np.unique(codes, return_counts=True)
    colour = np.stack([(values >> 11) * 8.2, (values >> 5 & 63) * 4.05, (values & 31) * 8.2], 1)
    weight, owner, alive = counts.astype(float), np.arange(len(values)), np.ones(len(values), bool)
    far = ((colour[:, None] - colour[None]) ** 2 * (.3, .59, .11)).sum(2)
    cost = far * np.minimum(weight[:, None], weight[None]) ** .6
    np.fill_diagonal(cost, np.inf)
    while alive.sum() > most:
        i, j = divmod(int(np.argmin(cost)), len(values))
        if weight[i] < weight[j]:
            i, j = j, i
        owner[owner == j] = i  # The more frequent colour stays as it is.
        weight[i] += weight[j]
        alive[j] = False
        cost[j], cost[:, j] = np.inf, np.inf
        row = np.where(alive, far[i] * np.minimum(weight[i], weight) ** .6, np.inf)
        row[i] = np.inf
        cost[i], cost[:, i] = row, row
    return {int(v): int(values[o]) for v, o in zip(values, owner)}


def add(name, art, most=24):
    """Reduces a drawing to cells with few colours and packs runs: colour number * 4 + 0, 1, 2 for 1 to 3 cells, or + 3 and a byte for 4 to 259."""
    small = art.image.convert("RGBa").resize((art.w, art.h), Image.Resampling.BOX).convert("RGBA")
    solid = small.getchannel("A").point(lambda v: 255 if v > 120 else 0)
    pixels = np.asarray(small.convert("RGB")).reshape(-1, 3)
    solid = np.asarray(solid).reshape(-1) > 0
    if (art.w, art.h) == (240, 136):  # A background has no holes: the keyboard paints every cell of it.
        assert solid.all(), name
    codes = np.array([rgb565(tuple(int(v) for v in p)) for p in pixels])
    near = fewer(codes[solid], most)
    used, cells = {}, []
    for code, a in zip(codes, solid):
        cells.append(used.setdefault(near[code], len(used) + 1) if a else 0)
    assert len(used) < 64
    names[name] = len(images)
    images.append((art.w, art.h, len(colors), len(data)))
    colors.extend(used)
    for y in range(art.h):
        row, x = cells[y * art.w:(y + 1) * art.w], 0
        while x < art.w:
            n = 1
            while x + n < art.w and n < 259 and row[x + n] == row[x]:
                n += 1
            data.extend([row[x] * 4 + n - 1] if n < 4 else [row[x] * 4 + 3, n - 4])
            x += n


def alias(name, of):
    names[name] = len(images)
    images.append(images[names[of]])


# ---- Shapes used more than once ----
GOLD, DEEP, CREAM = (255, 205, 70), (196, 120, 20), (255, 244, 200)


def heart(size, color, light=None):
    a = Art(size + 2, size + 2)
    c, r = (size + 2) / 2, size / 34
    points = [(c + 16 * math.sin(t) ** 3 * r, c - 1.5 * r - (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) * r) for t in (i * math.pi / 60 for i in range(120))]
    a.poly(points, color)
    if light:
        a.poly([(c + (x - c) * .72 - size * .03, c + (y - c) * .72 - size * .04) for x, y in points], blend(color, light, .35))
        a.oval(c - size * .24, c - size * .2, size * .1, size * .075, light)
    return a


def star(a, x, y, r, color, inner=.42, turn=-90, points=5):
    return a.poly([(x + math.cos(math.radians(turn + i * 180 / points)) * r * (inner if i % 2 else 1), y + math.sin(math.radians(turn + i * 180 / points)) * r * (inner if i % 2 else 1)) for i in range(points * 2)], color)


def lantern(size, label=None):  # Red paper lantern with a cord above and a tassel below.
    k = size / 26
    a = Art(round(30 * k), round(48 * k))
    c = 15 * k
    a.line([(c, 0), (c, 9 * k)], 1 * k, GOLD)
    for rx, color in ((14, (150, 14, 20)), (12.4, (206, 26, 30)), (9, (236, 52, 40)), (5, (255, 92, 60)), (1.6, (255, 150, 100))):
        a.oval(c, 21 * k, rx * k, 11 * k, color)
    a.round(c - 7 * k, 8 * k, 14 * k, 4 * k, 1 * k, GOLD).round(c - 7 * k, 30 * k, 14 * k, 4 * k, 1 * k, GOLD)
    a.line([(c, 34 * k), (c, 38 * k)], 1.4 * k, GOLD)
    for i in (-2, 0, 2):
        a.line([(c + i * k * .6, 38 * k), (c + i * k, 47 * k)], 1.1 * k, (255, 80, 50))
    if label:
        a.text(c, 21 * k, label, font("NotoSerifTC-VF.ttf", 14 * k, "Black"), GOLD)
    return a


def balloon(color):
    a = Art(20, 44)
    a.line([(10, 25), (8, 32), (11, 38), (9, 43)], .8, (230, 230, 240))
    a.poly([(10, 22), (7, 27), (13, 27)], blend(color, (0, 0, 0), .25))
    a.oval(10, 13, 9, 11.5, blend(color, (0, 0, 0), .22)).oval(9.3, 12.2, 8, 10.3, color).oval(6.6, 8, 2.1, 3.4, blend(color, (255, 255, 255), .75))
    return a


def cloud(w, color, shade):
    k = w / 50
    a = Art(w, round(22 * k))
    for dy, c in ((1.6, shade), (0, color)):
        for x, y, r in ((12, 13, 7), (22, 9, 8.6), (34, 11, 7.6), (42, 14, 5.4), (6, 15, 4.6)):
            a.disc(x * k, (y + dy) * k, r * k, c)
        a.round(3 * k, (11 + dy) * k, 44 * k, 8.4 * k, 4 * k, c)
    return a


def bird(wing, body, belly=None):  # Two frames: wings up and down.
    out = []
    for up in (True, False):
        a = Art(18, 13)
        a.poly([(1, 8), (6, 6), (13, 6), (17, 7.6), (13, 9.6), (6, 9.6)], body)
        if belly:
            a.oval(9, 9, 3.4, 1.2, belly)
        a.poly([(6, 7), (12, 7), (7, 0) if up else (6, 13)], wing)
        out.append(a)
    return out


def blossom(r, petal, core=GOLD):
    a = Art(2 * r + 2, 2 * r + 2)
    for i in range(5):
        t = math.radians(-90 + i * 72)
        a.disc(r + 1 + math.cos(t) * r * .56, r + 1 + math.sin(t) * r * .56, r * .47, petal)
    return a.disc(r + 1, r + 1, r * .27, core)


def carnation(r, color):
    a = Art(2 * r + 2, 2 * r + 2)
    c, rnd = r + 1, random.Random(r)
    for ring, k in ((1, 0), (.74, .22), (.48, .42), (.24, .62)):
        n = max(5, round(15 * ring))
        for i in range(n):
            t = i * 2 * math.pi / n + ring * 3
            a.disc(c + math.cos(t) * r * ring * .72, c + math.sin(t) * r * ring * .72, r * .24, blend(blend(color, (90, 0, 30), .35 - k * .5 if k < .7 else 0), (255, 255, 255), k * .55))
    for i in range(7):
        t = rnd.random() * 6.3
        a.line([(c + math.cos(t) * r * .25, c + math.sin(t) * r * .25), (c + math.cos(t) * r * .62, c + math.sin(t) * r * .62)], .6, blend(color, (110, 0, 40), .45))
    return a


def mountains(a, base, height, color, seed, step=20):
    rnd = random.Random(seed)
    xs = range(-step, W + step * 2, step)
    a.poly([(-step, H), *[(x + rnd.uniform(-5, 5), base - rnd.uniform(.35, 1) * height * (1 if i % 2 else .45)) for i, x in enumerate(xs)], (W + step, H)], color)


def hills(a, base, height, color, phase, wave=70):
    a.poly([(0, H), *[(x, base - height * (.5 + .5 * math.sin(x / wave * 2 * math.pi + phase))) for x in range(0, W + 1, 2)], (W, H)], color)


def dots(a, n, y1, seed, tints, y0=0):
    rnd = random.Random(seed)
    for _ in range(n):
        x, y = rnd.randrange(W), rnd.randrange(y0, y1)
        a.rect(x, y, 1, 1, rnd.choice(tints))


points, tints = [], []


def spots(list_):  # Positions of small lights. Returns their place in the table.
    at = len(points)
    points.extend((round(x), round(y)) for x, y in list_)
    return at, len(points) - at


def shades(*list_):
    at = len(tints)
    tints.extend(rgb565(c) for c in list_)
    return at, len(list_)


# ---- Scene lists ----
SPRITE, FALL, TWINKLE, LIGHTS, FIRE, SHOOT, TILE, TEXT, DIGIT = range(9)
FIELDS = 14
scenes, rows = [], []


def scene(name, base, *list_):
    first = len(rows)
    for row in list_:
        assert len(row) <= FIELDS, row
        rows.append([*row, *[0] * (FIELDS - len(row))])
    scenes.append((name, names[base], first, len(rows) - first))


def sprite(image, x, y, frames=1, ms=200, vx=0, vy=0, ax=0, ay=0, period=3000, phase=0, swing=0, gap=0, flip=False):
    return [SPRITE, names[image], frames, ms, x, y, vx, vy, ax, ay, period, phase, swing, gap * 2 + flip]


SQUARE, FLAKE, PETAL, PAPER, PICTURE = range(5)


def fall(count, style, size, tint, slow, fast, sway=4, x0=0, x1=W, seed=1, image=None, frames=1):
    return [FALL, count, style, size, *tint, slow, fast, sway, x0, x1, seed, names[image] if image else 0, frames]


def twinkle(count, y0, y1, tint, seed=1, x0=0, x1=W, period=2600):
    return [TWINKLE, count, x0, y0, x1, y1, *tint, period, seed]


def lights(at, tint, ms, size=1, mode=0):
    return [LIGHTS, *at, ms, *tint, size, mode]


def fire(count, tint, top=12, depth=30, ground=94, styles=63, radius=26, seed=1, x0=26, x1=214):
    return [FIRE, count, *tint, top, depth, ground, styles, radius, seed, x0, x1]


def shoot(period, tint, seed=1):
    return [SHOOT, period, *tint, seed]


def tile(image, y, vx, ay=0, period=2600, phase=0):
    return [TILE, names[image], 0, y, vx, ay, period, phase]


def text(cy, tops=((255, 252, 214), (255, 208, 64), (240, 138, 24)), edge=(96, 14, 6), shine=(255, 255, 255)):
    return [TEXT, cy, *shades(*tops, edge, shine)]


BALL, RING, WILLOW, HEART, FLOWER, PALM = 1, 2, 4, 8, 16, 32  # Shapes of fireworks.


# ---- City at night: fireworks, New Year's Eve and National Day ----
def city(sky, near, far, glow, beams=()):
    a = Art(W, H).sky(sky, 0, 100)
    dots(a, 70, 60, 4, ((150, 150, 200), (90, 90, 150)))
    for x, lean, color in beams:
        a.poly([(x - 1, 98), (x + 1, 98), (x + lean + 13, -4), (x + lean - 13, -4)], color, 60)
    rnd, windows = random.Random(11), []
    x = -4
    while x < W:
        w, h = rnd.randrange(12, 24), rnd.randrange(18, 40)
        a.rect(x, 98 - h, w, h, far)
        x += w + rnd.randrange(0, 3)
    x = -6
    while x < W:
        w, h = rnd.randrange(14, 26), rnd.randrange(12, 34)
        if not 144 < x + w / 2 < 178:
            a.rect(x, 98 - h, w, h, near)
            if rnd.random() < .4:
                a.rect(x + w / 2 - .5, 98 - h - 6, 1, 6, near)
            windows += [(cx, cy) for cx in range(x + 3, x + w - 2, 4) for cy in range(98 - h + 3, 94, 5) if 0 <= cx < W - 1 and rnd.random() < .7]
        x += w + rnd.randrange(1, 4)
    c = 161  # A tower of eight stacked cups.
    a.rect(c - 11, 80, 22, 18, near)
    for i in range(8):
        y = 80 - i * 6.2
        a.poly([(c - 6.4, y), (c + 6.4, y), (c + 9, y - 6), (c - 9, y - 6)], blend(near, glow, .16)).rect(c - 9, y - 6.4, 18, 1, blend(near, glow, .5))
        windows += [(c - 4, y - 3), (c + 3, y - 3)]
    a.rect(c - 4, 26, 8, 5, blend(near, glow, .3)).rect(c - 1, 8, 2, 19, blend(near, glow, .55))
    a.sky([(0, blend(near, glow, .2)), (1, blend(near, (0, 0, 0), .45))], 98, H)
    for i in range(46):  # The lights on the river.
        x, y = rnd.randrange(W), rnd.randrange(100, H - 1)
        a.rect(x, y, rnd.randrange(3, 10), 1, blend(near, glow, rnd.uniform(.25, .6)))
    return a, windows


back, windows = city([(0, (10, 10, 48)), (.25, (44, 22, 96)), (.45, (110, 36, 118)), (.62, (196, 66, 110)), (.8, (250, 130, 96))], (18, 14, 46), (70, 30, 92), (255, 196, 120))
add("city", back, 60)
panes = spots(windows)
warm = shades((255, 226, 130), (255, 190, 90), (40, 34, 66))
party = shades((255, 90, 90), (255, 200, 70), (110, 235, 140), (90, 200, 255), (255, 130, 220), (255, 255, 230))
back, windows = city([(0, (6, 10, 56)), (.3, (16, 36, 124)), (.55, (60, 64, 178)), (.8, (150, 110, 206))], (10, 14, 50), (34, 40, 116), (150, 190, 255),
                     ((40, -26, (120, 160, 255)), (92, 20, (255, 110, 120)), (206, -30, (255, 240, 220)), (232, 12, (120, 160, 255))))
add("capital", back, 60)

# Digits of the countdown.
for i in range(1, 6):
    a = Art(50, 66)
    f = font("NotoSansTC-VF.ttf", 86, "Black")
    for dx, dy, color in ((0, 2, (120, 20, 40)), (-1.6, 0, (120, 20, 40)), (1.6, 0, (120, 20, 40)), (0, -1.6, (120, 20, 40)), (0, 0, (255, 214, 80))):
        a.text(25 + dx, 27 + dy, str(i), f, color)
    lit = Art(50, 66).text(25, 27, str(i), f, (255, 250, 214))
    lit.image.paste((0, 0, 0, 0), (0, 30 * S, 50 * S, 66 * S))
    add(f"digit{i}", a.paste(lit, 0, 0), 12)

# ---- New Year's Day: the first sunrise ----
a = Art(W, H).sky([(0, (30, 40, 110)), (.35, (150, 70, 140)), (.65, (250, 120, 90)), (1, (255, 214, 110))], 0, 88)
for i in range(13):
    t = math.radians(-180 + i * 15)
    a.poly([(120, 84), (120 + math.cos(t - .05) * 190, 84 + math.sin(t - .05) * 190), (120 + math.cos(t + .05) * 190, 84 + math.sin(t + .05) * 190)], (255, 236, 160), 70)
a.disc(120, 82, 34, (255, 200, 90), 120).disc(120, 82, 27, (255, 232, 130)).disc(120, 82, 22, (255, 250, 206))
mountains(a, 90, 34, (120, 52, 104), 5, 24)
mountains(a, 92, 20, (76, 34, 86), 8, 16)
a.sky([(0, (240, 130, 90)), (.3, (150, 66, 110)), (1, (44, 26, 78))], 88, H)
rnd = random.Random(3)
for i in range(60):
    y = 89 + rnd.random() ** 1.6 * 44
    w = 5 + (y - 88) * .5
    a.rect(120 + rnd.uniform(-1, 1) * (14 + (y - 88) * .9) - w / 2, round(y), w, 1, blend((255, 226, 130), (190, 80, 110), (y - 88) / 50))
add("sunrise", a, 60)
for i, a in enumerate(bird((255, 255, 255), (250, 246, 255), (220, 210, 235))):
    add(f"dove{i}", a.edged((120, 60, 110), .5), 3)

# ---- Lunar New Year ----
night = Art(W, H).sky([(0, (36, 4, 24)), (.6, (118, 14, 30)), (1, (214, 60, 36))], 0, 100)
dots(night, 50, 60, 9, ((255, 190, 120), (170, 60, 60)))
wood, roof = (52, 10, 18), (24, 6, 16)
hills(night, 96, 16, (88, 12, 26), 1.2, 160)
door = []
for x, w, y in ((-14, 84, 74), (84, 72, 66), (170, 84, 74)):  # Three houses with curved eaves.
    night.rect(x + 8, y, w - 16, 40, wood)
    c = x + w / 2
    night.poly([(x - 6, y + 1), (x - 2, y - 3), (x + 10, y - 7), (c - 14, y - 15), (c + 14, y - 15), (x + w - 10, y - 7), (x + w + 2, y - 3), (x + w + 6, y + 1), (x + w - 6, y + 4), (x + 6, y + 4)], roof)
    night.rect(c - 15, y - 17, 30, 2.4, (120, 30, 24)).rect(x + 6, y + 3, w - 12, 1.4, (190, 120, 40))
    for i in range(-2, 3):
        if i:
            night.rect(c + i * 12 - 4, y + 9, 8, 11, (255, 186, 70)).rect(c + i * 12 - .5, y + 9, 1, 11, wood).rect(c + i * 12 - 4, y + 14, 8, 1, wood)
    night.rect(c - 7, y + 7, 14, 40, (170, 24, 24)).rect(c - .5, y + 7, 1, 40, (90, 10, 14))
night.sky([(0, (70, 12, 20)), (1, (30, 4, 14))], 100, H)
add("eve", night, 60)

red = Art(W, H).sky([(0, (176, 12, 22)), (.5, (214, 26, 28)), (1, (150, 8, 20))])
for y in range(-6, H, 20):  # Paper pattern of round waves.
    for x in range(-10 + y // 20 % 2 * 14, W + 20, 28):
        for r in (13, 9, 5):
            red.arc(x, y + 14, r, r, 180, 360, .9, (228, 62, 48))
red.poly([(120, 2), (170, 50), (120, 98), (70, 50)], (120, 6, 14)).poly([(120, 6), (166, 50), (120, 94), (74, 50)], GOLD).poly([(120, 10), (162, 50), (120, 90), (78, 50)], (206, 20, 24))
serif = font("NotoSerifTC-VF.ttf", 50, "Black")
red.text(121, 51, "春", serif, (110, 6, 10)).text(120, 49.4, "春", serif, (255, 214, 90))
for side in (False, True):
    branch = Art(84, 60)
    branch.line([(0, 6), (18, 12), (36, 11), (56, 22), (70, 24)], 2.4, (84, 34, 22)).line([(18, 12), (28, 26), (34, 42)], 1.8, (84, 34, 22)).line([(36, 11), (50, 6), (62, 7)], 1.6, (84, 34, 22))
    for x, y, r in ((18, 12, 7), (36, 11, 6), (54, 21, 8), (68, 25, 5), (28, 27, 6), (34, 42, 7), (50, 6, 5), (62, 7, 4), (4, 7, 6)):
        flower = blossom(r, (255, 190, 206) if r % 2 else (255, 236, 240))
        branch.paste(flower, max(0, x - r - 1), max(0, y - r - 1))
    red.paste(branch, W - 84 if side else 0, 0, side)
red.rect(0, 92, W, 44, (134, 6, 16), 120)
add("spring", red, 60)
add("lantern", lantern(26), 8)
add("lantern_luck", lantern(30, "福"), 8)
for i, (rx, face) in enumerate(((5, True), (3.4, False), (1.2, False), (3.4, False))):  # A turning coin.
    a = Art(12, 12).oval(6, 6, rx + .8, 5.6, (150, 80, 10)).oval(6, 6, rx, 4.9, GOLD)
    if rx > 2:
        a.rect(6 - rx * .3, 4.4, rx * .6, 3.2, (170, 90, 10))
    a.oval(6 - rx * .4, 3.4, rx * .24, .9, CREAM)
    add(f"coin{i}", a, 3)
for i in range(3):  # Firecrackers, burning from below.
    a = Art(20, 60).line([(10, 0), (10, 44 - i * 2)], 1, GOLD)
    for k in range(7):
        y = 5 + k * 5.6
        a.round(2, y, 7, 4.6, 1, (226, 30, 30) if (k + i) % 2 else (255, 74, 46)).round(11, y + 2, 7, 4.6, 1, (255, 74, 46) if (k + i) % 2 else (226, 30, 30))
        a.rect(2, y, 1.4, 4.6, GOLD).rect(16.6, y + 2, 1.4, 4.6, GOLD)
    star(a, 10, 50, 9.4, (255, 150, 40), .4, i * 24, 8), star(a, 10, 50, 6.4, (255, 240, 150), .45, i * 40, 7)
    add(f"cracker{i}", a, 6)

# ---- Lantern Festival: sky lanterns ----
a = Art(W, H).sky([(0, (6, 10, 40)), (.55, (22, 34, 92)), (1, (96, 74, 130))], 0, 96)
dots(a, 110, 80, 21, ((190, 200, 255), (110, 120, 190), (255, 240, 200)))
a.disc(196, 26, 21, (70, 80, 150), 110).disc(196, 26, 15, (255, 244, 206)).disc(191, 22, 3, (240, 220, 170)).disc(200, 31, 4, (240, 220, 170)).disc(201, 20, 2, (240, 220, 170))
mountains(a, 98, 40, (30, 30, 78), 3, 26)
mountains(a, 100, 24, (16, 18, 52), 14, 18)
a.sky([(0, (40, 40, 92)), (1, (8, 10, 34))], 98, H)
rnd = random.Random(8)
for _ in range(60):
    x, y = rnd.randrange(W), rnd.randrange(99, H)
    a.rect(x, y, rnd.randrange(2, 9), 1, rnd.choice(((90, 80, 130), (190, 120, 80), (60, 60, 120))))
add("lake", a, 60)
for name, size in (("sky_big", 26), ("sky_mid", 17), ("sky_small", 10)):
    k = size / 26
    for i in range(2):
        a = Art(round(24 * k) + 1, round(32 * k) + 1)
        shape = [(3, 5), (7, 1), (17, 1), (21, 5), (18.6, 27), (5.4, 27)]
        a.poly([(x * k, y * k) for x, y in shape], (206, 70, 24))
        a.poly([(12 * k + (x - 12) * .86 * k, y * k) for x, y in shape], (246, 124, 34)).poly([(12 * k + (x - 12) * .5 * k, (6 + y * .8) * k) for x, y in shape], (255, 178, 64))
        a.oval(12 * k, 22 * k, (5 + i) * k, (5.4 + i) * k, (255, 226, 130)).oval(12 * k, 24.6 * k, 2.8 * k, 3 * k, (255, 252, 224))
        a.rect(5.4 * k, 27 * k, 13.2 * k, 1.6 * k, (140, 40, 20))
        add(f"{name}{i}", a, 6)

# ---- Valentine's Day ----
a = Art(W, H).sky([(0, (58, 4, 50)), (.5, (150, 20, 84)), (1, (246, 96, 128))])
rnd = random.Random(6)
for _ in range(26):
    r = rnd.randrange(3, 13)
    a.disc(rnd.randrange(W), rnd.randrange(H), r, (255, 150, 190), 46)
for side in (False, True):
    rose = Art(70, 62)
    rose.line([(18, 60), (24, 40)], 2, (30, 90, 50)).line([(40, 60), (42, 48)], 2, (30, 90, 50))
    for x, y, t in ((32, 52, -30), (8, 50, 200), (52, 56, -20)):
        rose.oval(x, y, 8, 3.6, (46, 130, 70)).line([(x - 7, y), (x + 7, y)], .7, (24, 86, 44))
    for x, y, r in ((22, 34, 15), (45, 45, 12), (6, 50, 11)):
        rose.disc(x, y, r, (120, 4, 30)).disc(x - r * .1, y - r * .12, r * .86, (196, 14, 46))
        for j, k in enumerate((.78, .56, .36, .18)):
            rose.arc(x + (j % 2 - .5) * r * .16, y - r * .06, r * k, r * k, j * 95 + 20, j * 95 + 250, r * .12, (255, 96, 116) if j % 2 else (112, 2, 26))
    a.paste(rose, 0 if not side else W - 70, 34, side)
add("love", a, 60)
for i, k in enumerate((.9, 1, 1.1)):
    add(f"beat{i}", heart(round(70 * k), (236, 24, 66), (255, 220, 230)).edged((120, 0, 40), .8), 6)
for i, j in enumerate((0, 1, 2, 1, 0, 1, 2, 1, 0, 0, 0, 0)):  # Two beats and a rest.
    alias(f"pulse{i}", f"beat{j}")
for i, (size, color) in enumerate(((9, (255, 120, 160)), (13, (255, 80, 120)), (7, (255, 200, 220)), (17, (240, 40, 90)))):
    add(f"float{i}", heart(size, color, (255, 240, 245)), 3)

# ---- Children's Day ----
a = Art(W, H).sky([(0, (50, 150, 240)), (1, (206, 240, 255))], 0, 112)
for i, color in enumerate(((255, 84, 84), (255, 160, 60), (255, 226, 80), (100, 214, 110), (80, 170, 255), (160, 110, 240))):
    a.arc(120, 104, 100 - i * 6, 92 - i * 6, 180, 360, 6.4, color)
a.disc(26, 24, 22, (255, 240, 150), 120)
for i in range(12):
    t = math.radians(i * 30)
    a.poly([(26 + math.cos(t - .16) * 16, 24 + math.sin(t - .16) * 16), (26 + math.cos(t + .16) * 16, 24 + math.sin(t + .16) * 16), (26 + math.cos(t) * 24, 24 + math.sin(t) * 24)], (255, 196, 40))
a.disc(26, 24, 15, (255, 222, 70)).disc(21, 21, 1.8, (110, 60, 10)).disc(31, 21, 1.8, (110, 60, 10)).arc(26, 24, 7, 7, 25, 155, 1.6, (110, 60, 10)).disc(17.6, 27, 2.2, (255, 160, 90)).disc(34.4, 27, 2.2, (255, 160, 90))
hills(a, 104, 16, (120, 206, 92), .6, 130)
hills(a, 114, 14, (74, 176, 76), 3.2, 170)
rnd = random.Random(5)
for _ in range(34):
    x, y = rnd.randrange(W), rnd.randrange(112, H - 2)
    a.rect(x, y, 2, 2, rnd.choice(((255, 255, 255), (255, 222, 90), (255, 150, 190))))
add("field", a, 60)
for i in range(4):  # A turning pinwheel.
    a = Art(34, 58).line([(17, 17), (17, 57)], 2, (240, 240, 250))
    for k, color in enumerate(((255, 80, 90), (255, 200, 60), (70, 180, 255), (120, 220, 110))):
        t = math.radians(k * 90 + i * 22.5)
        u = lambda r, d: (17 + math.cos(t + d) * r, 17 + math.sin(t + d) * r)
        a.poly([(17, 17), u(16, 0), u(12, .75)], color).poly([(17, 17), u(12, .75), u(8, .8)], blend(color, (0, 0, 0), .28))
    add(f"wheel{i}", a.disc(17, 17, 2.4, (255, 255, 255)), 9)
add("cloud", cloud(52, (255, 255, 255), (196, 220, 244)), 2)
add("cloud_small", cloud(34, (255, 255, 255), (206, 228, 248)), 2)
for name, color in (("balloon_red", (246, 60, 70)), ("balloon_gold", (255, 196, 50)), ("balloon_blue", (60, 150, 255)), ("balloon_pink", (255, 120, 190)), ("balloon_green", (80, 206, 120))):
    add(name, balloon(color), 5)

# ---- Mother's Day ----
a = Art(W, H).sky([(0, (255, 214, 220)), (.5, (255, 188, 204)), (1, (240, 128, 160))])
for i in range(16):
    t = math.radians(i * 22.5)
    a.poly([(120, 48), (120 + math.cos(t - .1) * 180, 48 + math.sin(t - .1) * 180), (120 + math.cos(t + .1) * 180, 48 + math.sin(t + .1) * 180)], (255, 240, 236), 90)
leaf = (70, 150, 96)
for side in (False, True):
    bunch = Art(92, 100)
    for x, y in ((14, 96), (36, 98), (60, 98)):
        bunch.line([(x, y), (x + 6, 40)], 1.8, leaf)
    for x, y, t in ((30, 70, 30), (52, 80, -30), (10, 74, 40), (68, 86, -20)):
        l = Art(28, 28).oval(14, 14, 12, 3.6, leaf).line([(3, 14), (25, 14)], .7, (40, 110, 66)).turned(t)
        bunch.paste(l, max(0, x - 14), y - 14)
    for x, y, r, color in ((22, 40, 19, (232, 30, 70)), (52, 58, 17, (255, 110, 150)), (10, 72, 14, (255, 150, 176)), (36, 80, 14, (214, 20, 60)), (66, 82, 12, (255, 190, 204))):
        bunch.paste(carnation(r, color), max(0, x - r - 1), y - r - 1)
    a.paste(bunch, W - 92 if side else 0, 0 if side else 6, side)
add("mother", a, 60)
for i, wide in enumerate((1, .45)):
    a = Art(18, 16)
    for s in (-1, 1):
        a.oval(9 + s * 4.6 * wide, 5.6, 4.2 * wide, 4.8, (120, 70, 200)).oval(9 + s * 4.4 * wide, 5.6, 3 * wide, 3.4, (190, 140, 255)).oval(9 + s * 3.4 * wide, 11.4, 3 * wide, 3.2, (150, 100, 230))
    add(f"butterfly{i}", a.line([(9, 3), (9, 13)], 1.3, (60, 30, 90)), 4)
add("mum", heart(44, (236, 40, 84), (255, 230, 236)).edged((255, 255, 255), 1.2), 7)

# ---- Dragon Boat Festival ----
a = Art(W, H).sky([(0, (90, 190, 210)), (.6, (190, 236, 220)), (1, (255, 240, 190))], 0, 84)
a.disc(196, 26, 20, (255, 244, 190), 120).disc(196, 26, 13, (255, 236, 130))
for base, height, color, seed, step in ((84, 52, (130, 200, 190), 4, 30), (86, 36, (84, 168, 156), 7, 24), (88, 20, (48, 130, 120), 12, 18)):
    mountains(a, base, height, color, seed, step)
a.sky([(0, (70, 176, 190)), (1, (10, 84, 120))], 84, H)
for side in (False, True):
    bamboo = Art(80, 52)
    bamboo.line([(0, 4), (30, 6), (66, 14)], 1.6, (50, 110, 50))
    for x, y, t in ((14, 6, -60), (26, 8, -50), (38, 10, -75), (50, 13, -45), (62, 15, -65), (20, 5, 20), (44, 9, 15), (68, 15, -20), (6, 5, -80)):
        t = math.radians(-t)
        a1, b1 = (x + math.cos(t) * 24, y + math.sin(t) * 24), (x + math.cos(t + .22) * 12, y + math.sin(t + .22) * 12)
        bamboo.poly([(x, y), b1, a1, (x + math.cos(t - .22) * 12, y + math.sin(t - .22) * 12)], (64, 160, 72) if x % 4 else (100, 190, 90))
    a.paste(bamboo, W - 80 if side else 0, 0, side)
add("river", a, 60)
for i in range(3):  # Rowing: the paddles go round.
    a = Art(132, 52)
    for k in range(6):
        x, t = 34 + k * 12.6, math.radians((64, 92, 122)[i])
        a.line([(x + 4, 22), (x + 4 + math.cos(t) * 24, 22 + math.sin(t) * 24)], 1.6, (150, 90, 40)).oval(x + 4 + math.cos(t) * 24, 22 + math.sin(t) * 24, 2.2, 3, (190, 120, 60))
        lean = (-2, 0, 2)[i]
        a.round(x - 3 + lean / 2, 16, 8, 14, 3, (255, 214, 60) if k % 2 else (240, 70, 50)).disc(x + 1.6 + lean, 12.6, 4, (246, 196, 150)).rect(x - 2.4 + lean, 9, 8, 2.4, (220, 30, 40))
    a.poly([(12, 26), (24, 30), (104, 30), (118, 25), (110, 40), (98, 43), (28, 43), (18, 38)], (206, 34, 36)).poly([(14, 29), (24, 32), (104, 32), (116, 28), (114, 32), (104, 35.4), (24, 35.4)], GOLD)
    for k in range(9):
        a.arc(30 + k * 8.6, 41, 4.2, 4.2, 180, 360, 1, (255, 150, 70))
    a.poly([(106, 32), (110, 20), (114, 12), (124, 8), (130, 13), (131, 18), (122, 19), (118, 24), (118, 34)], (40, 160, 96)).poly([(113, 13), (108, 4), (117, 9)], GOLD).poly([(118, 10), (117, 1), (122, 8)], GOLD)
    a.disc(121, 12.4, 2, (255, 255, 255)).disc(121.6, 12.6, 1, (20, 20, 20)).line([(121, 19), (130, 17.6)], 1, (255, 255, 255)).line([(128, 13), (132, 6)], .8, GOLD).poly([(108, 30), (102, 22), (109, 24), (105, 15), (112, 20)], (250, 130, 40))
    a.poly([(14, 30), (4, 18), (0, 20), (3, 10), (9, 14), (12, 8), (20, 28)], (40, 160, 96)).line([(26, 28), (26, 6)], 1, (150, 90, 40)).poly([(26, 5), (13, 8), (26, 13)], (255, 80, 60))
    add(f"boat{i}", a, 13)
for name, colors_, seed in (("wave_back", ((120, 210, 214), (46, 146, 170)), 0), ("wave_front", ((170, 232, 232), (22, 112, 150)), 1)):
    a = Art(48, 14)
    a.poly([(0, 14), *[(x, 4 + 3 * math.cos(x / 24 * math.pi * (1 + seed))) for x in range(0, 49)], (48, 14)], colors_[0])
    a.poly([(0, 14), *[(x, 6.2 + 3 * math.cos(x / 24 * math.pi * (1 + seed))) for x in range(0, 49)], (48, 14)], colors_[1])
    add(name, a, 2)
a = Art(40, 40)
for x, y in ((11, 24), (28, 26), (20, 16)):  # Rice dumplings on strings.
    a.line([(20, 0), (x, y - 8)], .9, (230, 220, 170))
    a.poly([(x, y - 10), (x + 9.4, y + 7), (x - 9.4, y + 7)], (46, 116, 58)).poly([(x, y - 10), (x + 9.4, y + 7), (x + 1, y + 7)], (76, 154, 78)).line([(x - 6, y + 1), (x + 6, y + 1)], 1.1, (250, 240, 200)).line([(x - 3, y - 4.4), (x + 4, y + 7)], .9, (250, 240, 200))
add("dumplings", a, 6)

# ---- Father's Day ----
a = Art(W, H).sky([(0, (10, 28, 84)), (1, (40, 110, 200))])
for i in range(20):
    t = math.radians(i * 18)
    a.poly([(120, 48), (120 + math.cos(t - .08) * 190, 48 + math.sin(t - .08) * 190), (120 + math.cos(t + .08) * 190, 48 + math.sin(t + .08) * 190)], (110, 176, 255), 74)
for s in (-1, 1):  # Laurel on both sides.
    for i in range(9):
        t = math.radians(118 - i * 17)
        x, y = 120 + s * math.cos(t) * 50 * -1, 48 + math.sin(t) * 40
        l = Art(24, 24).oval(12, 12, 8, 3.2, (246, 190, 60)).line([(5, 12), (19, 12)], .7, (170, 104, 16)).turned(s * (40 - i * 20))
        a.paste(l, x - 12, y - 12)
a.disc(120, 46, 38, (255, 236, 160), 60)
c = 120
a.arc(c - 19, 32, 11, 12, 60, 300, 4, DEEP).arc(c + 19, 32, 11, 12, 240, 120, 4, DEEP)
a.poly([(c - 22, 12), (c + 22, 12), (c + 19, 34), (c + 9, 50), (c - 9, 50), (c - 19, 34)], (226, 150, 30)).poly([(c - 20, 14), (c + 10, 14), (c + 8, 34), (c + 2, 48), (c - 8, 48), (c - 17, 33)], GOLD).poly([(c - 16, 16), (c - 8, 16), (c - 8, 42), (c - 14, 32)], CREAM)
a.oval(c, 12, 22, 3.6, (255, 236, 150)).oval(c, 12, 17, 2.2, (190, 116, 20)).rect(c - 4, 49, 8, 12, (226, 150, 30)).rect(c - 4, 49, 3, 12, CREAM).round(c - 15, 60, 30, 6, 1.4, GOLD).round(c - 20, 66, 40, 13, 1.4, (110, 44, 20)).round(c - 13, 69, 26, 7, 1, GOLD)
a.text(c + 1, 30, "爸", font("NotoSerifTC-VF.ttf", 24, "Black"), (150, 60, 6))
a.rect(0, 92, W, 44, (8, 24, 76), 130)
add("father", a, 60)

# ---- Qixi ----
a = Art(W, H).sky([(0, (14, 8, 50)), (.6, (62, 24, 110)), (1, (150, 60, 140))])
rnd = random.Random(17)
for _ in range(90):  # The Milky Way.
    x = rnd.uniform(-10, 250)
    a.oval(x, 66 - x * .22 + rnd.gauss(0, 9), rnd.uniform(5, 18), rnd.uniform(3, 7), rnd.choice(((150, 120, 230), (220, 140, 220), (110, 130, 240))), 26)
for _ in range(210):
    x = rnd.uniform(0, W)
    y = 66 - x * .22 + rnd.gauss(0, 13)
    if 0 <= y < H:
        a.rect(int(x), int(y), 1, 1, rnd.choice(((255, 255, 255), (220, 200, 255), (255, 220, 240), (160, 150, 230))))
a.disc(208, 22, 13, (255, 240, 190)).disc(202.5, 19, 11.4, (38, 16, 80))
arch = lambda x: 88 - 26 * math.sin((x - 30) / 180 * math.pi) if 30 <= x <= 210 else 88
a.poly([(24, 94), *[(x, arch(x) + 1) for x in range(30, 211, 3)], (216, 94), *[(x, arch(x) + 8) for x in range(210, 29, -3)]], (34, 14, 66))
for s, robe, sash in ((-1, (90, 170, 240), (250, 250, 255)), (1, (255, 130, 170), (255, 230, 120))):  # The two lovers.
    x = 120 + s * 8.5
    a.poly([(x - 4, 44), (x + 4, 44), (x + 7.4, 66), (x - 7.4, 66)], robe).rect(x - 4, 50, 8, 1.8, sash).disc(x, 40, 4.4, (255, 220, 194)).on(lambda d: d.pieslice(((x - 5) * S, 34.6 * S, (x + 5) * S, 44 * S), 180, 360, fill=(30, 14, 40)))
    a.disc(x + (0 if s < 0 else 2.6), 34.6, 2.2, (30, 14, 40)).line([(x - s * 3, 48), (120, 52)], 2, robe)
add("milky", a, 60)
for i, a in enumerate(bird((40, 60, 120), (20, 20, 40), (240, 240, 255))):
    add(f"magpie{i}", a.edged((140, 120, 210), .4), 4)

# ---- Mid-Autumn Festival ----
a = Art(W, H).sky([(0, (8, 12, 48)), (.6, (24, 34, 96)), (1, (70, 60, 130))])
dots(a, 80, 110, 31, ((180, 190, 240), (100, 110, 180)))
for r, alpha in ((62, 40), (55, 50), (49, 70)):
    a.disc(120, 46, r, (255, 226, 150), alpha)
a.disc(120, 46, 43, (255, 240, 184)).disc(116, 43, 38, (255, 248, 214))
for x, y, r in ((100, 26, 6), (142, 34, 8), (96, 60, 5), (134, 18, 4), (148, 58, 5)):
    a.disc(x, y, r, (246, 224, 160))
branch = Art(96, 58).line([(0, 8), (26, 14), (52, 12), (84, 24)], 2, (70, 44, 30)).line([(26, 14), (40, 30), (46, 46)], 1.5, (70, 44, 30))
rnd = random.Random(2)
for x, y, t in ((14, 10, 40), (34, 13, -30), (48, 12, 35), (64, 17, -20), (80, 22, 20), (36, 26, 50), (44, 38, -40), (22, 13, -60)):
    branch.paste(Art(22, 22).oval(11, 11, 9, 3.4, (40, 110, 70)).line([(3, 11), (19, 11)], .6, (110, 180, 110)).turned(t), max(0, x - 11), max(0, y - 11))
for _ in range(46):
    x, y = rnd.choice(((14, 12), (34, 16), (52, 14), (68, 19), (82, 24), (38, 28), (46, 44)))
    branch.disc(x + rnd.gauss(0, 3.4), y + rnd.gauss(0, 3), 1.1, rnd.choice(((255, 190, 60), (255, 222, 110))))
a.paste(branch, 0, 0)
hills(a, 140, 34, (20, 24, 66), 2.4, 220)
for x, y, r in ((28, 82, 11), (52, 84, 9), (208, 84, 10)):  # Pomelo and moon cakes.
    if x == 28:
        a.oval(x, y, r, r * 1.02, (150, 190, 70)).oval(x - 2, y - 2, r * .7, r * .7, (190, 220, 100)).poly([(x, y - r - 5), (x + 8, y - r - 7), (x + 1, y - r + 2)], (60, 140, 70))
    else:
        for k in range(10):
            t = k * math.pi / 5
            a.disc(x + math.cos(t) * r, y + math.sin(t) * r * .5, r * .3, (150, 80, 24))
        a.oval(x, y, r, r * .55, (190, 110, 40)).oval(x, y - 1, r * .78, r * .4, (240, 170, 80)).oval(x, y - 1, r * .4, r * .18, (200, 120, 50))
add("moon", a, 60)
for i in range(2):  # The jade rabbit with its mortar.
    a = Art(44, 36)
    ink = (116, 84, 70)
    a.oval(12, 24, 8.4, 9.4, ink).disc(17, 11.6, 5.8, ink).oval(14, 3.8, 1.7, 5.6, ink).oval(19, 3.4, 1.7, 5.4, ink).oval(9, 33, 8, 2.6, ink).disc(4, 27, 2.6, ink)
    a.line([(15, 18), (28, 14 + i * 3)], 2.6, ink).line([(29, 5 + i * 5), (30, 24 + i * 3)], 2.2, (150, 96, 50)).round(26.6, 3 + i * 5, 5.6, 6, 2, (150, 96, 50))
    a.poly([(23, 25), (38, 25), (35, 34), (26, 34)], (150, 96, 50)).rect(22, 23.6, 17, 2, (190, 130, 70)).disc(19, 11, .9, (255, 240, 200))
    add(f"rabbit{i}", a, 4)
add("mist", cloud(76, (112, 120, 184), (76, 84, 150)), 2)
add("mist_small", cloud(48, (142, 148, 206), (96, 104, 170)), 2)

# ---- Halloween ----
a = Art(W, H).sky([(0, (22, 6, 44)), (.5, (92, 24, 96)), (1, (255, 122, 30))], 0, 112)
dots(a, 50, 50, 12, ((200, 170, 240), (120, 90, 170)))
a.disc(184, 34, 29, (255, 190, 90), 70).disc(184, 34, 24, (255, 222, 130)).disc(176, 28, 4, (244, 196, 100)).disc(192, 42, 5, (244, 196, 100)).disc(193, 26, 3, (244, 196, 100))
ink = (18, 6, 28)
hills(a, 106, 22, (44, 12, 52), 1, 190)
hills(a, 112, 12, ink, 4.4, 150)
house = []
a.rect(52, 52, 36, 48, ink).poly([(46, 54), (70, 30), (94, 54)], ink).rect(38, 62, 16, 38, ink).poly([(34, 64), (46, 44), (58, 64)], ink).rect(86, 40, 12, 60, ink).poly([(82, 42), (92, 20), (102, 42)], ink).rect(58, 32, 5, 14, ink)
for x, y, w, h in ((57, 60, 7, 9), (75, 60, 7, 9), (43, 70, 5, 8), (89.5, 50, 5, 8), (57, 78, 7, 9)):
    a.rect(x, y, w, h, (255, 196, 60)).rect(x + w / 2 - .5, y, 1, h, ink).rect(x, y + h / 2 - .5, w, 1, ink)
    house.append((x + w / 2, y + h / 2))
a.round(74, 80, 9, 20, 4, (120, 40, 20))
a.line([(222, 104), (220, 78), (210, 62), (212, 50)], 4, ink).line([(220, 80), (230, 66), (228, 54)], 2.6, ink).line([(210, 64), (200, 58), (196, 48)], 2, ink).line([(230, 66), (238, 60)], 1.6, ink).line([(212, 54), (218, 44)], 1.6, ink)
for x in range(110, 200, 12):
    a.rect(x, 92, 1.6, 14, ink).poly([(x - 1, 92), (x + .8, 88), (x + 2.6, 92)], ink)
a.rect(106, 95, 96, 1.4, ink).rect(106, 101, 96, 1.4, ink).rect(0, 106, W, 30, ink)
add("haunted", a, 60)
for i in range(2):
    a = Art(42, 36)
    for x, rx in ((9, 8), (33, 8), (14, 9), (28, 9), (21, 9)):
        a.oval(x, 21, rx, 13, blend((236, 104, 16), (150, 50, 4), abs(x - 21) / 22))
    a.oval(17, 18, 3, 9, (255, 150, 50)).poly([(18, 9), (17, 2), (22, 0), (24, 9)], (74, 110, 40))
    fire_ = ((255, 226, 90), (255, 176, 40))[i]
    a.poly([(9, 18), (17, 18), (13, 11.6)], fire_).poly([(25, 18), (33, 18), (29, 11.6)], fire_).poly([(19.6, 21.4), (22.4, 21.4), (21, 18.6)], fire_)
    a.poly([(7, 22), (13, 24.6), (15, 23), (18, 26), (24, 26), (27, 23), (29, 24.6), (35, 22), (30, 30), (21, 32), (12, 30)], fire_)
    add(f"pumpkin{i}", a, 10)
for i, y in enumerate((-1, .2, 1)):
    a = Art(28, 15)
    a.oval(14, 7.4, 2.6, 3.6, ink).poly([(12, 4.6), (12.4, 1.4), (14, 4)], ink).poly([(16, 4.6), (15.6, 1.4), (14, 4)], ink)
    for s in (-1, 1):
        a.poly([(14, 6), (14 + s * 6, 5 + y * 3), (14 + s * 13, 5.4 + y * 4.6), (14 + s * 10, 8 + y * 3), (14 + s * 7, 8.4 + y * 1.4), (14 + s * 4, 10), (14, 10)], ink)
    add(f"bat{i}", a.edged((150, 60, 130), .4), 2)
a = Art(26, 32).on(lambda d: d.pieslice((2 * S, 1 * S, 24 * S, 25 * S), 180, 360, fill=(244, 244, 255))).rect(2, 12.6, 22, 13, (244, 244, 255))
for k in range(4):
    a.disc(4.8 + k * 5.5, 26, 2.8, (244, 244, 255))
a.oval(9.4, 12.6, 2, 3, (30, 10, 50)).oval(17, 12.6, 2, 3, (30, 10, 50)).oval(13.2, 19.4, 2.4, 3.2, (30, 10, 50)).disc(6, 17.4, 1.8, (255, 180, 200)).disc(20.4, 17.4, 1.8, (255, 180, 200))
add("ghost", a, 4)

# ---- Christmas ----
a = Art(W, H).sky([(0, (6, 16, 52)), (.6, (18, 62, 104)), (1, (110, 160, 190))], 0, 100)
dots(a, 90, 70, 41, ((220, 235, 255), (130, 160, 210)))
a.disc(204, 24, 17, (200, 220, 250), 60).disc(204, 24, 12, (250, 250, 230))
for x, y, k, color in ((14, 96, .7, (18, 74, 84)), (52, 94, .55, (24, 86, 96)), (190, 95, .6, (24, 86, 96)), (226, 97, .8, (18, 74, 84)), (170, 93, .45, (30, 98, 108))):
    for i in range(3):
        a.poly([(x, y - (46 - i * 11) * k), (x - (9 + i * 5) * k, y - (22 - i * 11) * k), (x + (9 + i * 5) * k, y - (22 - i * 11) * k)], color)
hills(a, 100, 12, (206, 226, 246), 2, 180)
a.rect(20, 74, 34, 22, (110, 58, 34)).poly([(14, 76), (37, 58), (60, 76)], (236, 244, 255)).poly([(19, 76), (37, 62), (55, 76)], (140, 40, 36)).rect(46, 58, 5, 12, (120, 70, 50)).rect(45, 56, 7, 3, (240, 246, 255))
a.rect(25, 80, 8, 8, (255, 214, 100)).rect(28.6, 80, .9, 8, (110, 58, 34)).rect(25, 83.6, 8, .9, (110, 58, 34)).round(39, 80, 9, 17, 1, (70, 34, 22))
hills(a, 112, 16, (240, 247, 255), 4.4, 230)
a.sky([(0, (232, 242, 254)), (1, (150, 184, 222))], 108, H)
a.rect(116, 88, 8, 12, (96, 54, 30))
for i in range(5):  # The big tree, from below.
    y, w = 92 - i * 15.4, 38 - i * 7
    shape = [(120 - w, y), *[(120 - w + k * w / 4, y + (3 if k % 2 else 0)) for k in range(1, 8)], (120 + w, y), (120, y - 25)]
    a.poly(shape, (8, 74, 44)).poly([(120 - w * .8, y - 1), (120 + w * .45, y - 1), (120, y - 25)], (20, 116, 62)).poly([(120 - w * .72, y - 2), (120 - w * .2, y - 2), (120, y - 25)], (52, 156, 84))
bulbs = []
for i in range(5):
    y, w = 86 - i * 15.4, 34 - i * 6.6
    bulbs += [(120 - w + k * w / 3.4 + (i % 2) * 3, y - abs(k - 3.4) * -.9 - 3) for k in range(7) if i < 4 or k in (2, 3, 4)]
for x, y, w, h, color, band in ((88, 90, 17, 13, (226, 40, 50), GOLD), (137, 88, 15, 15, (60, 110, 230), (255, 255, 255)), (104, 96, 13, 10, (246, 190, 50), (220, 40, 50)), (152, 94, 13, 10, (160, 70, 210), GOLD)):
    a.round(x, y, w, h, 1, color).rect(x + w / 2 - 1.2, y, 2.4, h, band).rect(x, y + h * .4, w, 2, band).disc(x + w / 2 - 2.6, y - 1.2, 2, band).disc(x + w / 2 + 2.6, y - 1.2, 2, band)
snowman = (196, 92)
a.disc(196, 92, 11, (250, 252, 255)).disc(197.6, 93, 9, (222, 234, 250)).disc(196, 91, 9.6, (252, 254, 255)).disc(196, 76, 7.6, (252, 254, 255)).rect(188, 67, 16, 2.4, (30, 30, 50)).rect(191, 58, 10, 10, (30, 30, 50)).rect(191, 64, 10, 2, (220, 40, 50))
a.disc(193.4, 74.6, 1.1, (20, 20, 30)).disc(198.6, 74.6, 1.1, (20, 20, 30)).poly([(196, 76), (204, 78), (196, 78.6)], (255, 140, 40)).round(188.6, 81, 15, 3.6, 1.6, (220, 40, 50)).rect(200, 83, 3.6, 10, (220, 40, 50)).disc(196, 88, 1.1, (20, 20, 30)).disc(196, 93, 1.1, (20, 20, 30)).line([(186, 86), (177, 78)], 1.2, (90, 54, 34)).line([(206, 86), (214, 79)], 1.2, (90, 54, 34))
add("christmas", a, 60)
baubles = spots(bulbs)
for i in range(2):
    a = Art(23, 23)
    if i:
        star(a, 11.5, 11.5, 11, (255, 246, 190), .2, -90, 4)
    add(f"top{i}", star(star(a, 11.5, 12, 8.6, (226, 140, 20)), 11.5, 12, 7, (255, 226, 90)), 5)
for i in range(2):
    a = Art(94, 26)
    red_, brown = (220, 36, 46), (150, 92, 50)
    for k in range(2):  # Two reindeer pull the sleigh.
        x = 52 + k * 21
        a.oval(x + 7, 13, 6.4, 3.2, brown).line([(x + 12, 12), (x + 15, 6.6)], 2.4, brown).oval(x + 17, 6, 2.8, 1.9, brown).line([(x + 15, 4.6), (x + 14, .8), (x + 12, 1.4)], .8, (210, 170, 110)).line([(x + 16, 4.4), (x + 17, .8)], .8, (210, 170, 110))
        d = 3 if (i + k) % 2 else -2
        for lx in (3, 11):
            a.line([(x + lx, 15), (x + lx + d, 21)], 1.2, brown)
        a.disc(x + 19.8, 6.2, .9, (255, 60, 50) if k else (40, 20, 20))
    a.line([(38, 12), (92, 11)], .7, GOLD)
    a.poly([(8, 9), (12, 17), (38, 17), (42, 10), (36, 11), (32, 13), (20, 13), (14, 5), (7, 4)], red_).line([(8, 21.4), (38, 21.4), (43, 18)], 1.2, GOLD).line([(14, 17), (14, 21)], 1, GOLD).line([(32, 17), (32, 21)], 1, GOLD)
    a.disc(11, 6, 5, (150, 96, 50)).oval(26, 9.4, 5, 5.4, red_).disc(27, 4, 2.9, (255, 214, 184)).oval(27.6, 6.2, 2.8, 2.2, (255, 255, 255)).poly([(23.4, 3), (30, 2.4), (22, -1)], red_).rect(23.6, 2.2, 6.6, 1.3, (255, 255, 255)).disc(21.6, .9, 1.3, (255, 255, 255)).line([(29, 9), (36, 11)], 1.8, red_)
    add(f"sleigh{i}", a.edged((14, 30, 70), .4), 5)

# ---- Party: birthdays and own days ----
a = Art(W, H).sky([(0, (44, 16, 92)), (.6, (116, 36, 140)), (1, (226, 84, 150))])
for x, lean in ((30, 40), (120, 0), (210, -40)):
    a.poly([(x - 3, -2), (x + 3, -2), (x + lean + 30, H), (x + lean - 30, H)], (255, 220, 255), 34)
for _ in range(1):
    a.arc(60, -16, 66, 28, 10, 170, .9, (255, 255, 255)).arc(180, -16, 66, 28, 10, 170, .9, (255, 255, 255))
for i in range(14):  # Bunting.
    x = 7 + i * 17.4
    half = (x % 120 - 60) / 66
    y = -16 + 28 * math.sqrt(max(0, 1 - half * half))
    a.poly([(x - 5.4, y), (x + 5.4, y), (x, y + 11)], ((255, 90, 100), (255, 206, 70), (90, 210, 255), (130, 230, 130))[i % 4])
c = 120  # The cake.
a.oval(c, 128, 62, 7, (70, 20, 90), 120).oval(c, 126, 56, 6, (240, 240, 252)).oval(c, 124.6, 50, 4.6, (206, 210, 236))
for y, w, h, body, cream in ((98, 88, 27, (255, 176, 196), (255, 246, 250)), (76, 60, 24, (255, 224, 160), (255, 120, 150))):
    a.round(c - w / 2, y, w, h, 5, body).round(c - w / 2, y, w * .16, h, 4, blend(body, (255, 255, 255), .5)).oval(c, y + 2, w / 2, 4.6, cream)
    n = w // 10
    for k in range(n + 1):
        a.round(c - w / 2 + k * (w - 6) / n, y + 1, 6, (8, 12, 6)[k % 3], 3, cream)
    for k in range(n):
        a.disc(c - w / 2 + 8 + k * (w - 16) / (n - 1), y + h - 5, 2, ((255, 80, 100), (255, 255, 255), (110, 190, 255))[k % 3])
for i, color in enumerate(((255, 90, 110), (90, 190, 255), (255, 214, 80), (130, 230, 130), (220, 130, 255))):
    a.rect(c - 23 + i * 11, 62, 3.4, 15, color).rect(c - 23 + i * 11, 66, 3.4, 1.6, (255, 255, 255)).rect(c - 23 + i * 11, 71, 3.4, 1.6, (255, 255, 255))
add("party", a, 60)
for i, (dx, tall) in enumerate(((0, 1), (.8, 1.12), (-.7, .92))):
    a = Art(9, 13)
    a.poly([(4.5 + dx, 12 - 11 * tall), (8, 8), (6.4, 12), (2.6, 12), (1, 8)], (255, 130, 30)).disc(4.5, 9, 3.3, (255, 130, 30)).oval(4.5, 9.4, 2, 2.9, (255, 226, 100)).oval(4.5, 10.4, 1, 1.5, (255, 255, 240))
    add(f"flame{i}", a, 3)

# ---- What moves, from back to front ----
gold = shades((255, 220, 100), (255, 180, 50), (255, 246, 200))
snow = shades((255, 255, 255), (210, 230, 250))
star_ = shades((255, 255, 255), (255, 236, 180), (170, 200, 255))
lucky = shades((255, 210, 80), (255, 120, 60), (255, 244, 190), (255, 90, 70))
taiwan = shades((255, 70, 80), (255, 255, 255), (90, 150, 255), (255, 210, 90))
sweet = shades((255, 190, 210), (255, 255, 255), (255, 130, 170))
bulb = shades((255, 70, 70), (255, 220, 80), (90, 200, 255), (255, 255, 255), (120, 240, 120), (255, 130, 220))
paper = shades((255, 90, 100), (255, 206, 70), (90, 210, 255), (130, 230, 130), (255, 255, 255), (220, 130, 255))
warmth = shades((255, 226, 110), (255, 150, 40), (120, 50, 10))
blue = dict(tops=((255, 255, 255), (190, 230, 255), (90, 170, 255)), edge=(6, 26, 84))
rose = dict(tops=((255, 255, 255), (255, 226, 236), (255, 160, 190)), edge=(130, 4, 54))
LINE = 114
scene("party", "party", twinkle(16, 4, 60, star_, 3), fall(26, PAPER, 4, paper, 14, 34, 7, seed=5),
      sprite("balloon_red", 6, 40, ay=4, ax=2, period=4200, swing=1), sprite("balloon_blue", 28, 62, ay=5, ax=2, period=5100, phase=90, swing=1), sprite("balloon_gold", 44, 38, ay=4, ax=2, period=4600, phase=170, swing=1),
      sprite("balloon_green", 176, 40, ay=4, ax=2, period=4900, phase=30, swing=1), sprite("balloon_pink", 194, 62, ay=5, ax=2, period=4300, phase=120, swing=1), sprite("balloon_blue", 214, 38, ay=4, ax=2, period=5300, phase=200, swing=1),
      *[sprite("flame0", 94 + i * 11, 50, 3, 130 + i * 17) for i in range(5)], text(34, edge=(90, 6, 70)), fall(12, PAPER, 5, paper, 26, 44, 9, seed=9))
scene("count", "city", lights(panes, warm, 1700, 1, 1), twinkle(18, 2, 50, star_, 2), [DIGIT, names["digit1"], 120, 62, 54, *shades((255, 214, 80), (70, 60, 110), (255, 255, 255))])
scene("city", "city", lights(panes, warm, 1700, 1, 1), twinkle(14, 2, 50, star_, 2), fire(4, party, 16, 30, radius=36, seed=3), text(LINE))
scene("new_year", "sunrise", sprite("dove0", 20, 26, 2, 170, vx=17, ay=4, period=3800, gap=20), sprite("dove0", 70, 40, 2, 150, vx=20, ay=5, period=3100, phase=80, gap=40), sprite("dove0", 160, 18, 2, 190, vx=14, ay=3, period=4400, phase=160, gap=10),
      fire(2, gold, 10, 26, 88, BALL | WILLOW | PALM, 32, 7), twinkle(26, 90, 134, gold, 4, period=1700), fall(18, PAPER, 3, gold, 12, 26, 6, seed=2), text(LINE))
scene("eve", "eve", twinkle(12, 2, 40, star_, 6), fire(3, lucky, 12, 26, 70, BALL | WILLOW | FLOWER | PALM, 28, 5, 50, 190),
      sprite("lantern_luck", 30, -2, ax=0, swing=5, period=3300), sprite("lantern_luck", 175, -2, swing=5, period=3700, phase=90), sprite("lantern", 72, -8, swing=4, period=2900, phase=40), sprite("lantern", 138, -8, swing=4, period=3100, phase=150),
      sprite("cracker0", 4, 24, 3, 200, swing=2, period=2600), sprite("cracker0", 216, 24, 3, 230, swing=2, period=2900, phase=70), fall(10, SQUARE, 1, lucky, 30, 60, 5, 0, 28, 3), fall(10, SQUARE, 1, lucky, 30, 60, 5, 212, 240, 4), text(LINE))
scene("spring", "spring", fall(5, PICTURE, 0, gold, 14, 24, 3, seed=4, image="coin0", frames=4), sprite("lantern_luck", 18, 36, swing=5, period=3300), sprite("lantern_luck", 188, 36, swing=5, period=3500, phase=100),
      fall(16, PETAL, 3, sweet, 9, 20, 8, seed=6), twinkle(18, 4, 92, gold, 5, period=1900), fire(2, lucky, 14, 40, 92, BALL | RING | FLOWER, 27, 9), text(LINE))
scene("lanterns", "lake", twinkle(24, 2, 60, star_, 8), sprite("sky_small0", 40, 60, 2, 340, vy=-5, ax=4, period=6100), sprite("sky_small0", 96, 20, 2, 300, vy=-4, ax=3, period=5300, phase=60), sprite("sky_small0", 150, 84, 2, 280, vy=-5, ax=4, period=5700, phase=130), sprite("sky_small0", 214, 50, 2, 310, vy=-4, ax=3, period=6400, phase=200),
      sprite("sky_mid0", 18, 90, 2, 260, vy=-8, ax=5, period=5200, phase=20), sprite("sky_mid0", 74, 56, 2, 230, vy=-9, ax=4, period=4700, phase=90), sprite("sky_mid0", 170, 30, 2, 250, vy=-8, ax=5, period=5500, phase=160),
      sprite("sky_big0", 108, 74, 2, 220, vy=-11, ax=6, period=6300, phase=40), sprite("sky_big0", 46, 10, 2, 240, vy=-12, ax=5, period=5900, phase=110), sprite("sky_big0", 196, 100, 2, 210, vy=-11, ax=6, period=6700, phase=190), twinkle(18, 100, 134, gold, 12, period=1500), text(LINE))
scene("valentine", "love", fall(7, PICTURE, 0, sweet, -18, -8, 4, seed=3, image="float0", frames=0), sprite("pulse0", 84, 10, 12, 110), twinkle(22, 4, 100, sweet, 7, period=1700), fall(14, PETAL, 3, sweet, 10, 22, 9, seed=8), text(LINE, **rose))
scene("children", "field", sprite("cloud", 30, 6, vx=6, gap=10), sprite("cloud_small", 150, 22, vx=9, gap=30), sprite("cloud", 190, 34, vx=5, gap=60),
      sprite("balloon_red", 58, 100, vy=-9, ax=4, period=4300, swing=1), sprite("balloon_gold", 100, 40, vy=-8, ax=4, period=5100, phase=80, swing=1), sprite("balloon_pink", 152, 80, vy=-10, ax=4, period=4700, phase=150, swing=1), sprite("balloon_blue", 196, 10, vy=-8, ax=4, period=5300, phase=210, swing=1),
      sprite("wheel0", 2, 72, 4, 200), sprite("wheel0", 204, 70, 4, 200), fall(14, PAPER, 3, paper, 12, 26, 7, seed=7), text(LINE, tops=((255, 255, 255), (255, 240, 120), (255, 176, 40)), edge=(20, 70, 130)))
scene("mother", "mother", sprite("mum", 97, 18, ay=4, period=2600), fall(24, PETAL, 3, shades((240, 70, 110), (255, 150, 180), (255, 255, 255)), 9, 24, 9, seed=5), sprite("butterfly0", 70, 14, 2, 140, vx=9, ay=9, period=3100, gap=10), sprite("butterfly0", 160, 50, 2, 120, vx=-7, ay=8, period=2700, phase=100, gap=20), twinkle(18, 4, 96, shades((255, 255, 255), (255, 240, 200), (255, 255, 255)), 9, period=1600), text(LINE, **rose))
scene("dragon", "river", sprite("dumplings", 6, -2, swing=5, period=3300), sprite("dumplings", 194, -2, swing=5, period=3700, phase=100), tile("wave_back", 80, 5, 1, 3300), sprite("boat0", 54, 42, 3, 260, ax=5, ay=1, period=5200), tile("wave_front", 88, 7, 1, 3900, 90), fall(12, PETAL, 4, shades((90, 180, 80), (140, 210, 100), (60, 150, 70)), 10, 22, 9, seed=3), twinkle(20, 98, 134, star_, 5, period=1400), text(LINE, tops=((255, 255, 255), (255, 240, 130), (255, 180, 40)), edge=(4, 56, 80)))
scene("father", "father", twinkle(24, 4, 90, gold, 3, period=1700), fire(2, shades((255, 214, 90), (140, 200, 255), (255, 255, 255)), 16, 30, 90, BALL | RING | FLOWER, 28, 4), fall(26, PAPER, 4, shades((255, 210, 80), (120, 190, 255), (255, 255, 255), (70, 130, 240)), 14, 32, 7, seed=6), text(LINE, edge=(6, 20, 70)))
scene("qixi", "milky", twinkle(34, 2, 100, star_, 11, period=1900), shoot(2600, star_, 3), *[sprite("magpie0", round(x - 9), round(arch(x) - 4), 2, 150 + i * 13, ay=2, period=1500 + i * 70, phase=i * 37, flip=x > 120) for i, x in enumerate(range(32, 210, 19))],
      sprite("magpie0", 40, 12, 2, 130, vx=22, ay=5, period=2600, gap=50), fall(16, PETAL, 3, sweet, 8, 18, 9, seed=9), text(LINE, tops=((255, 255, 255), (240, 214, 255), (255, 160, 210)), edge=(50, 8, 90)))
scene("moon", "moon", twinkle(24, 2, 90, star_, 13), sprite("rabbit0", 100, 34, 2, 420), sprite("mist", 10, 62, vx=7, gap=20), sprite("mist_small", 150, 10, vx=10, gap=40), sprite("mist_small", 60, 78, vx=5, gap=60), sprite("lantern", 206, -6, swing=5, period=3600), fall(22, SQUARE, 1, gold, 8, 20, 9, seed=4), text(LINE))
scene("national", "capital", lights(panes, warm, 1500, 1, 1), fire(5, taiwan, 10, 32, 94, BALL | RING | FLOWER | WILLOW, 36, 8), text(LINE, tops=((255, 255, 255), (255, 226, 130), (255, 170, 50)), edge=(110, 8, 30)))
scene("halloween", "haunted", lights(spots(house), warmth, 420, 3, 1), sprite("bat0", 10, 12, 3, 80, vx=26, ay=6, period=2300, gap=10), sprite("bat0", 120, 30, 3, 95, vx=21, ay=7, period=2900, phase=90, gap=50), sprite("bat0", 200, 6, 3, 88, vx=-23, ay=5, period=2500, phase=170, gap=30), sprite("ghost", 118, 52, ax=12, ay=5, period=6800),
      sprite("pumpkin0", 2, 72, 2, 330), sprite("pumpkin0", 196, 74, 2, 270), fall(16, SQUARE, 1, warmth, -22, -8, 6, seed=5), text(LINE, tops=((255, 244, 180), (255, 160, 40), (240, 80, 10)), edge=(60, 10, 80)))
scene("christmas", "christmas", twinkle(18, 2, 56, star_, 15), sprite("sleigh0", 0, 8, 2, 330, vx=15, ay=2, period=5600, gap=10), lights(baubles, bulb, 460, 2), sprite("top0", 109, -5, 2, 420), fall(44, FLAKE, 2, snow, 10, 26, 7, seed=7), text(LINE, tops=((255, 255, 255), (255, 226, 120), (255, 150, 40)), edge=(150, 10, 24)), fall(10, FLAKE, 3, snow, 24, 34, 9, seed=8))

# ---- Greetings, in the order of the built-in holidays from New Year's Day ----
GREETINGS = ("新年快樂", "除夕快樂", "新春快樂", "元宵快樂", "情人節快樂", "兒童節快樂", "母親節快樂", "端午安康", "父親節快樂", "七夕快樂", "中秋快樂", "國慶快樂", "萬聖節快樂", "聖誕快樂")


def letters(value, size=38):
    f = ImageFont.truetype(str(args.fonts / "NotoSansTC-VF.ttf"), size * 4)
    f.set_variation_by_name("Black")
    image = Image.new("L", (size * 4 * (len(value) + 1), size * 8))
    ImageDraw.Draw(image).text((size * 2, size), value, font=f, fill=255)
    image = image.crop(image.getbbox())
    image = image.resize((round(image.width / 4), round(image.height / 4)), Image.Resampling.BOX).point(lambda v: 255 if v > 116 else 0)
    w, h = image.size
    assert w <= 224 and h <= 46, value
    bits = [image.getpixel((x, y)) > 0 for y in range(h) for x in range(w)]
    return w, h, bytes(sum(bits[y * w + x + i] << (7 - i) for i in range(min(8, w - x))) for y in range(h) for x in range(0, w, 8))


words = [letters(value) for value in GREETINGS]

# ---- Output ----
c = ["#pragma once", "// Made by r4/tools/make-show-scenes.py. The lettering comes from Noto Sans TC and Noto Serif TC, SIL Open Font License 1.1.", "#include <stdint.h>",
     "typedef char scenes_are_in_order[" + " && ".join(f"SCENE_{name.upper()}=={i + 1}" for i, (name, *_) in enumerate(scenes)) + f" && SCENE_END=={len(scenes) + 1} ? 1 : -1];"]


def table(kind, name, values, wide=24):
    values = [str(v) for v in values]
    c.append(f"static const {kind} {name}[] = {{")
    c.extend("    " + ",".join(values[i:i + wide]) + "," for i in range(0, len(values), wide))
    c.append("};")


c.append("static const struct { uint8_t w, h; uint16_t color; uint32_t data; } scene_images[] = {" + ",".join("{%d,%d,%d,%d}" % v for v in images) + "};")
c.append("static const struct { uint8_t base, first, count; } scene_list[] = {" + ",".join("{%d,%d,%d}" % v[1:] for v in scenes) + "};")
c.append(f"#define SCENE_FIELDS {FIELDS}")
table("int16_t", "scene_rows", [v if v < 32768 else v - 65536 for row in rows for v in row], FIELDS)
table("uint8_t", "scene_points", [v for p in points for v in p], 40)
table("uint16_t", "scene_tints", tints)
table("uint16_t", "scene_colors", colors)
table("uint8_t", "scene_data", data, 48)
for i, (w, h, bits) in enumerate(words):
    table("uint8_t", f"scene_word{i}", bits, 48)
c.append("static const show_text_t scene_words[] = {" + ",".join(f"{{{w},{h},scene_word{i}}}" for i, (w, h, _) in enumerate(words)) + "};")
(ROOT / "r4/firmware/keyboard/main/show_scenes.h").write_text("\n".join(c) + "\n", encoding="utf-8", newline="\n")
assert len(rows) < 256 and len(images) < 256 and all(0 <= v < 256 for p in points for v in p)
js = ['"use strict";', "// Made by r4/tools/make-show-scenes.py. The lettering comes from Noto Sans TC and Noto Serif TC, SIL Open Font License 1.1.", "const KN_SHOW_SCENES = {",
      "  names:" + str([s[0] for s in scenes]).replace("'", '"') + ",", "  images:" + str([list(v) for v in images]).replace(" ", "") + ",", "  scenes:" + str([list(v[1:]) for v in scenes]).replace(" ", "") + ",",
      "  rows:[\n" + ",\n".join("    " + str(r).replace(" ", "") for r in rows) + "],", "  points:" + str([v for p in points for v in p]).replace(" ", "") + ",", "  tints:" + str(tints).replace(" ", "") + ",", "  colors:" + str(colors).replace(" ", "") + ",",
      '  data:"' + base64.b64encode(bytes(data)).decode() + '",', "  words:[" + ", ".join(f'[{w}, {h}, "{base64.b64encode(b).decode()}"]' for w, h, b in words) + "],", "};",
      "if (typeof module === \"object\" && module.exports) module.exports = KN_SHOW_SCENES;"]
(ROOT / "web-console/show-scenes.js").write_text("\n".join(js) + "\n", encoding="utf-8", newline="\n")
print(f"{len(images)} images, {len(rows)} rows, {len(points)} lights, {len(colors)} colours, {len(data)} bytes of pictures")
