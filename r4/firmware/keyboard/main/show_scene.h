#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Holiday scenes: a painted picture with moving parts, in 240x136 cells of 2x2 screen pixels.
// Integer arithmetic only: web-console/show-scene.js repeats every command for the preview.
// The pictures and what moves in them come from r4/tools/make-show-scenes.py.
enum { SCENE_PARTY=1, SCENE_COUNT, SCENE_CITY, SCENE_NEW_YEAR, SCENE_EVE, SCENE_SPRING, SCENE_LANTERNS, SCENE_VALENTINE, SCENE_CHILDREN,
    SCENE_MOTHER, SCENE_DRAGON, SCENE_FATHER, SCENE_QIXI, SCENE_MOON, SCENE_NATIONAL, SCENE_HALLOWEEN, SCENE_CHRISTMAS, SCENE_END };
#define SCENE_W 240
#define SCENE_H 136
#define SCENE_CELLS (SCENE_W*SCENE_H)
#define SCENE_INK_W 224
#define SCENE_INK_H 46
#define SCENE_CANVAS (3*SCENE_CELLS*sizeof(uint16_t)+SCENE_INK_W*SCENE_INK_H) // Bytes of memory for one scene.

typedef struct { uint8_t w, h; const uint8_t *bits; } show_text_t; // Rows of bits, high bit first. w 0 is blank.
typedef struct {
    void *to;
    void (*rect)(void *to, int x, int y, int w, int h, unsigned color); // Screen pixels.
    void (*ring)(void *to, unsigned sound, int shift);
} scene_out_t;
typedef struct {
    uint16_t *base, *want, *have; // The painted picture, with the moving parts, and what the screen shows.
    uint8_t *ink;                 // The greeting, one byte for each cell.
    uint32_t at, fired[5];
    int16_t image;                // -1: nothing painted yet.
    uint8_t id, ink_w, ink_h, row, late, rate;
    bool done, painted;
    // The part of each row that moving parts have touched, and the part that may differ from the screen.
    uint8_t lo[SCENE_H], hi[SCENE_H], from[SCENE_H], to[SCENE_H];
} scene_t;

const show_text_t *scene_word(unsigned id); // The greeting of a holiday scene, NULL for the others.
// Paints again only when the scene has a different picture. The screen must be black for the first one.
void scene_begin(scene_t *u, void *canvas, unsigned id, const show_text_t *word);
// budget: like show_frame. most: how many rectangles may be sent now.
void scene_frame(scene_t *u, uint32_t t, int budget, int most, const scene_out_t *out);
