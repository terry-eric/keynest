"""Write the show sound effects and melodies, once for the firmware and once for the website.

Every melody is either in the public domain (Happy Birthday, Jingle Bells, Auld Lang Syne, Pachelbel's Canon)
or was made for KeyNest. Run again after changing a sound.
"""
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SINE, BELL, LEAD, SQUARE, NOISE = range(5)
STEPS = {name: i for i, name in enumerate(("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"))}


def pitch(name):
    return STEPS[name[:-1]] + 12 * int(name[-1]) + 12


def tune(beat, *parts, gap=0):
    """parts: (wave, level, ring, text). Text holds "note:beats"; - is a rest. Notes ring for beats*ring."""
    notes, end = [], 0
    for wave, level, ring, text in parts:
        at = 0
        for word in text.split():
            names, _, beats = word.partition(":")
            beats = float(beats or 1)
            for name in names.split("+"):
                if name != "-":
                    n = pitch(name)
                    notes.append((round(at * beat), wave, n, n, min(255, max(4, round(beats * beat * ring))), level))
            at += beats
        end = max(end, round(at * beat))
    return sorted(notes), end + gap


def drum(level, beats, text):
    """x is a low drum, o a rim and G a gong, one letter for each half beat."""
    notes = []
    for i, letter in enumerate(text * beats):
        at = i * 15
        if letter == "x":
            notes += [(at, SINE, 57, 40, 22, level), (at, NOISE, 84, 60, 7, level // 2)]
        elif letter == "o":
            notes += [(at, NOISE, 112, 100, 5, level // 2)]
        elif letter == "G":
            notes += [(at, BELL, 50, 49, 200, level // 2), (at, BELL, 57, 56, 160, level // 3), (at, NOISE, 110, 90, 60, level // 5)]
    return notes


def with_drums(result, notes):
    return sorted(result[0] + [n for n in notes if n[0] < result[1]]), result[1]


# time (10 ms), wave, first note, last note, length (10 ms), level
EFFECTS = {
    "LAUNCH": [(0, SINE, 72, 96, 42, 34), (0, NOISE, 100, 118, 42, 16)],
    "BOOM": [(0, NOISE, 108, 70, 90, 150), (0, SINE, 62, 38, 40, 110), (6, NOISE, 122, 112, 60, 30)],
    "BEEP": [(0, LEAD, 81, 81, 16, 120)],
    "GO": [(0, LEAD, 93, 93, 55, 130), (0, LEAD, 81, 81, 55, 70)],
    "TICK": [(0, SQUARE, 98, 98, 2, 40)],
    "DING": [(0, BELL, 84, 84, 60, 130)],
    "WIN": [(0, SQUARE, 72, 72, 10, 80), (9, SQUARE, 76, 76, 10, 80), (18, SQUARE, 79, 79, 10, 80), (27, SQUARE, 84, 84, 45, 90), (27, BELL, 88, 88, 70, 90)],
    "FAIL": [(0, LEAD, 67, 66, 26, 120), (24, LEAD, 64, 63, 26, 120), (48, LEAD, 60, 54, 70, 130)],
    "TADA": [(0, LEAD, 67, 67, 14, 100), (0, LEAD, 72, 72, 14, 90), (15, LEAD, 72, 72, 90, 100), (15, LEAD, 76, 76, 90, 90), (15, LEAD, 79, 79, 90, 90), (15, BELL, 96, 96, 90, 60)],
    "ERROR": [(0, LEAD, 76, 76, 20, 110), (16, LEAD, 69, 69, 45, 120)],
    "BLIP": [(0, SQUARE, 84, 84, 3, 36), (4, SQUARE, 91, 91, 3, 30)],
    "SQUEAK": [(0, SINE, 88, 97, 7, 90), (7, SINE, 97, 85, 9, 90)],
    "BOING": [(0, LEAD, 55, 74, 12, 110), (10, LEAD, 74, 62, 16, 80)],
    "POP": [(0, SINE, 70, 90, 6, 110)],
    "HIT": [(0, NOISE, 112, 88, 9, 110), (0, SQUARE, 79, 91, 11, 80)],
    "MISS": [(0, SQUARE, 52, 47, 18, 80)],
    "NOTE": [(0, BELL, 72, 72, 50, 130)],
    "EAT": [(0, NOISE, 104, 96, 4, 90), (0, SQUARE, 76, 83, 7, 70)],
    "SNORE": [(0, NOISE, 80, 92, 80, 60), (0, LEAD, 41, 46, 80, 60)],
}
FESTIVE = tune(30, (LEAD, 105, 1.3, "C5:.5 D5:.5 E5 G5 E5 A5 G5 E5:2 D5:.5 E5:.5 G5 E5:.5 D5:.5 C5 D5 A4 C5:2 G5:.5 A5:.5 C6 A5 G5 E5 G5 D5:2 E5:.5 G5:.5 A5:.5 G5:.5 E5 D5 C5 D5 C5:2"),
               (BELL, 60, 2, "C4 - G3 - A3 - E3 - G3 - C4 - G3 - C4 - A3 - E3 - G3 - D3 - C4 - G3 - G3 - C4 -"))
TUNES = {
    "BIRTHDAY": tune(40, (LEAD, 110, 1.25, "G4:.75 G4:.25 A4 G4 C5 B4:2 G4:.75 G4:.25 A4 G4 D5 C5:2 G4:.75 G4:.25 G5 E5 C5 B4 A4 F5:.75 F5:.25 E5 C5 D5 C5:3"),
                     (BELL, 55, 2, "- C3 E3+G3 E3+G3 G3 B3+D4 B3+D4 G3 B3+F4 B3+F4 C3 E3+G3 E3+G3 C3 E3+G3 E3+G3 F3 A3+C4 A3+C4 C3 E3+G3 G3+B3 C3+E3+G3"), gap=60),
    "JINGLE": tune(29, (BELL, 125, 2.2, "E5 E5 E5:2 E5 E5 E5:2 E5 G5 C5:1.5 D5:.5 E5:4 F5 F5 F5:1.5 F5:.5 F5 E5 E5 E5:.5 E5:.5 G5 G5 F5 D5 C5:4"),
                   (LEAD, 45, 0.8, "C3 E3+G3 C3 E3+G3 C3 E3+G3 C3 E3+G3 C3 E3+G3 C3 E3+G3 C3 E3+G3 C3 E3+G3 F3 A3+C4 F3 A3+C4 C3 E3+G3 C3 E3+G3 G3 B3+D4 G3 B3+D4 C3 E3+G3 C3+E3+G3"),
                   (NOISE, 14, 0.5, "C9 " * 30), gap=30),
    "AULD": tune(42, (LEAD, 110, 1.3, "G4 C5:1.5 C5:.5 C5 E5 D5:1.5 C5:.5 D5 E5 C5:1.5 C5:.5 E5 G5 A5:3 A5 G5:1.5 E5:.5 E5 C5 D5:1.5 C5:.5 D5 E5 C5:1.5 A4:.5 A4 G4 C5:3"),
                 (BELL, 55, 3, "- C3+G3:2 E3+C4:2 G3+D4:2 G3+B3:2 C3+G3:2 C3+E3:2 F3+C4:2 F3+A3:2 C3+G3:2 C3+E3:2 G3+B3:2 G3+D4:2 F3+C4:2 G3+B3:2 C3+E3+G3:3"), gap=80),
    "FESTIVE": with_drums(FESTIVE, drum(110, 16, "x-ox") + drum(110, 1, "G")),
    "CANON": tune(40, (BELL, 120, 2.5, "E5:2 D5:2 C5:2 B4:2 A4:2 G4:2 A4:2 B4:2 C5 E5 D5 B4 C5 E4 G4 B4 A4 F4 G4 E4 F4 A4 G4 B4"),
                  (SINE, 60, 2.5, "C4:.5 E4:.5 G4:.5 E4:.5 G3:.5 B3:.5 D4:.5 B3:.5 A3:.5 C4:.5 E4:.5 C4:.5 E3:.5 G3:.5 B3:.5 G3:.5 F3:.5 A3:.5 C4:.5 A3:.5 C3:.5 E3:.5 G3:.5 E3:.5 F3:.5 A3:.5 C4:.5 A3:.5 G3:.5 B3:.5 D4:.5 B3:.5 " * 2)),
    "MOON": tune(46, (BELL, 120, 2.5, "E5 G5 A5:2 G5 E5 D5:2 E5 D5 C5 A4 C5:4 A4 C5 D5:2 E5 G5 E5:2 D5 C5 A4 C5 G4:2 C5:2"),
                 (SINE, 70, 3, "C4:2 G4:2 A3:2 G3:2 C4:2 A3:2 F3:2 G3:2 A3:2 D4:2 C4:2 A3:2 F3:2 A3:2 G3:2 C4:2"), gap=40),
    "SPOOKY": (sorted([(0, SINE, 69, 76, 120, 90), (110, SINE, 76, 75, 60, 95), (165, SINE, 75, 70, 110, 90), (280, SINE, 70, 72, 60, 85), (330, SINE, 72, 63, 150, 90)]
                      + [(t, BELL, 45, 45, 180, 90) for t in (0, 240, 480)] + [(t, BELL, 51, 51, 160, 60) for t in (120, 360)]
                      + [(500 + i * 14, SQUARE, n, n, 12, 50) for i, n in enumerate((81, 84, 87, 90, 87, 84, 81, 78))]), 640),
}
names = ["STOP", *EFFECTS] + list(TUNES)
sounds = [([], 0)] + [(sorted(notes), 0) for notes in EFFECTS.values()] + list(TUNES.values())
for name, (notes, _) in zip(names, sounds):
    assert notes == sorted(notes) and all(0 <= at < 65536 and 0 <= a < 132 and 0 <= b < 132 and 0 < n < 256 and 0 < v < 256 for at, _, a, b, n, v in notes), name
flat = [n for notes, _ in sounds for n in notes]
top = [round(440 * 2 ** ((n - 69) / 12) / 48000 * 2 ** 32) for n in range(120, 132)]
table = [round(32767 * math.sin(2 * math.pi * i / 256)) for i in range(257)]


def wrap(values, size=16):
    return ["    " + ",".join(map(str, values[i:i + size])) + "," for i in range(0, len(values), size)]


c = ["#pragma once", "// Made by r4/tools/make-show-sounds.py.", "#include <stdint.h>",
     "// The settings store the melodies as an offset from SHOW_TUNE_FIRST, so only append.",
     "enum { " + ", ".join(f"SHOW_{'FX' if i <= len(EFFECTS) else 'TUNE'}_{name}" for i, name in enumerate(names)) + ", SHOW_SOUNDS };",
     f"#define SHOW_TUNE_FIRST SHOW_TUNE_{next(iter(TUNES))}",
     "#ifdef SHOW_SOUND_DATA", "typedef struct { uint16_t at; uint8_t wave, from, to, length, level; } sound_note_t; // Times in 10 ms.",
     "static const sound_note_t sound_notes[] = {"]
c += ["    " + ",".join("{%d,%d,%d,%d,%d,%d}" % n for n in flat[i:i + 8]) + "," for i in range(0, len(flat), 8)]
c += ["};", "// First note, number of notes, and the length after which a melody starts again.", "static const struct { uint16_t first, count, length; } sound_list[SHOW_SOUNDS] = {"]
at, rows = 0, []
for notes, length in sounds:
    rows.append("{%d,%d,%d}" % (at, len(notes), length)); at += len(notes)
c += ["    " + ",".join(rows[i:i + 10]) + "," for i in range(0, len(rows), 10)]
c += ["};", "static const uint32_t sound_top[12] = { // Phase steps of the highest octave at 48 kHz.", *(row.replace(",", "u,") for row in wrap(top, 6)), "};",
      "static const int16_t sound_sine[257] = {", *wrap(table), "};", "#endif"]
(ROOT / "r4/firmware/keyboard/main/show_sounds.h").write_text("\n".join(c) + "\n", encoding="utf-8", newline="\n")

js = ['"use strict";', "// Made by r4/tools/make-show-sounds.py: [name, length, [time, wave, first note, last note, length, level] ...], times in 10 ms.", "const KN_SHOW_SOUNDS = ["]
js += [f'  ["{name}", {length}, {",".join(str(v) for n in notes for v in n) or 0}],' .replace(", 0],", "],") for name, (notes, length) in zip(names, sounds)]
js += ["];", 'if (typeof module === "object" && module.exports) module.exports = KN_SHOW_SOUNDS;']
(ROOT / "web-console/show-sounds.js").write_text("\n".join(js) + "\n", encoding="utf-8", newline="\n")
print(len(sounds), "sounds,", len(flat), "notes,", len(flat) * 8 + 1100, "bytes;", ", ".join(f"{n} {l / 100:.1f}s" for n, (_, l) in zip(names, sounds) if l))
