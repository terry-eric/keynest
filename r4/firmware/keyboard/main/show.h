#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "show_sounds.h"
#include "show_scene.h"

// Programs for the 480x272 CN4 screen, drawn only with cls, fill, cirs and xstr.
// Integer arithmetic only: web-console/show-engine.js repeats every command for the preview.
// Settings store these numbers, so only append.
enum { SHOW_STOP, SHOW_FIREWORKS, SHOW_CONFETTI, SHOW_COUNTDOWN, SHOW_JACKPOT, SHOW_CRASH, SHOW_UPDATE,
    SHOW_EYES, SHOW_MATRIX, SHOW_BOUNCE, SHOW_WHACK, SHOW_RHYTHM, SHOW_SNAKE, SHOW_DUEL, SHOW_CLOCK,
    SHOW_PET, SHOW_DECIDE, SHOW_SHUFFLE, SHOW_MEDIA };
#define SHOW_FILES 4 // Clips for any use. After them comes one clip for each day in show_days.h.
#define SHOW_SLOTS (SHOW_FILES+19)
#define SHOW_COUNT (SHOW_MEDIA+SHOW_SLOTS)
#define SHOW_CHOICES (SHOW_MEDIA+SHOW_FILES) // Settings name only programs below this number.
#define SHOW_IS_GAME(id) ((id)>=SHOW_WHACK && (id)<=SHOW_DUEL)

// Word 0 is the greeting, 1 to 6 are choices and 7 ends the crash prank.
#define SHOW_WORDS 8
#define SHOW_WORD_W 220
#define SHOW_WORD_H 24
#define SHOW_WORD_BYTES ((SHOW_WORD_W+7)/8*SHOW_WORD_H)

// A clip holds "frames" lists of changed runs, then one more list back to the first frame.
// List: count, then position, length and colour of each run. All little endian.
#define SHOW_CELLS (120*68)
#define SHOW_RUN_BYTES 5
typedef struct { uint8_t w, h; uint16_t ms; uint32_t frames, bytes, audio; } show_media_t; // audio: bytes of sound after the lists.
typedef struct { uint16_t back, colors[6]; } show_theme_t;

typedef struct {
    void (*send)(void *to, const char *command);
    void *to;
    show_text_t words[SHOW_WORDS];
    uint32_t local; // Local seconds since 1970, 0 until the website sets the clock.
    bool (*media)(unsigned slot, show_media_t *info);
    bool (*read)(unsigned slot, uint32_t offset, void *out, size_t count);
    uint16_t *grid; // 2*SHOW_CELLS, or NULL when there is no memory for clips.
    // Everything below may stay 0: normal colours and no sound.
    const show_theme_t *theme;
    void *canvas; // SCENE_CANVAS bytes. Without them fireworks, confetti and the countdown are plain.
    uint8_t scene; // The scene of this holiday, instead of the program.
    uint8_t tune; // A melody for a holiday, instead of the program's own music.
    void (*sound)(void *to, unsigned id, int shift);
    void (*track)(void *to, unsigned slot, bool repeat); // Start the sound of a clip from the beginning. SHOW_SLOTS: none.
} show_host_t;

typedef struct { int16_t x, y, vx, vy; uint16_t color; uint8_t life, size, on; } show_spark_t;
typedef struct { int16_t x, y, to; uint16_t color; } show_rocket_t;
typedef struct { show_spark_t list[150]; show_rocket_t up[4]; uint32_t next; uint8_t count, rockets; } show_sparks_t;
typedef struct { int16_t x, y, v, ox, oy; uint16_t color; uint8_t w, h, phase, on; } show_piece_t;
typedef struct { uint32_t born; int16_t y; uint8_t lane, dead; } show_note_t;
typedef struct {
    const show_host_t *host;
    uint32_t rng, t0, now, since; // since: when the scene began.
    uint8_t id, run, word;
    scene_t scene;
    bool first;
    struct { uint8_t list[SHOW_COUNT], left; uint32_t until; } mix;
    union {
        struct { show_sparks_t sky; uint32_t last; uint8_t hue; } fire;
        struct { show_piece_t list[110]; uint8_t count; int16_t top, bottom; } confetti;
        struct { show_sparks_t sky; uint32_t last; uint8_t left; } count;
        struct { uint32_t last, win; uint8_t value[3], done[3]; } jackpot;
        struct { uint32_t last; uint8_t percent; } crash;
        struct { uint32_t last; int spin; uint16_t percent; } update;
        struct { uint32_t next, blink; int16_t x, y, tx, ty, px, py; uint8_t shut, seen; } eyes;
        struct { int8_t y[30]; uint8_t length[30], at; } matrix;
        struct { int16_t x, y, vx, vy; uint8_t hue; } bounce;
        struct { uint32_t at, next, end; int8_t up, last, flash; uint8_t over, dirty, said; int16_t score, left; } whack;
        struct { show_note_t list[24]; uint32_t next, glow[4]; uint16_t combo, best; uint8_t count, said; } rhythm;
        struct { uint8_t body[420][2]; uint32_t last, end; uint16_t length, score; uint8_t food[2], dir, want, over; } snake;
        struct { uint32_t at, go; uint8_t mode, out; } duel;
        struct { int32_t second, day; int8_t digit[4]; uint8_t known; } clock;
        struct { uint32_t since, blink; int face, step; int16_t ox, oy; uint8_t mode, shut, has, joy, status; } pet;
        struct { uint32_t next; uint16_t gap, stop; uint8_t at, end; } decide;
        struct { show_media_t info; uint32_t offset, loop, next, frame; uint8_t row; } media;
    } u;
    bool playing; // Snake keeps its attract mode until a key is pressed.
} show_t;

void show_start(show_t *s, const show_host_t *host, unsigned id, uint32_t now, uint32_t seed);
// budget: about how many commands fit in this frame. keys: edges since the last frame, pressed at when[].
void show_frame(show_t *s, uint32_t now, int budget, unsigned keys, const uint32_t when[4]);
