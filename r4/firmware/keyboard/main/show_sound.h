#pragma once
#include "show_sounds.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Sounds for the screen programs: short effects and melodies made from notes, and the sound of an
// uploaded clip. Integer arithmetic only: web-console/show-sound.js makes the same samples.
#define SOUND_VOICES 12
#define SOUND_PARTS 6
#define SOUND_TICK 480 // 10 ms at 48 kHz.
typedef struct { uint32_t phase, step, age, left, scale, random; int32_t slide; int16_t from, to; uint8_t wave, level; } sound_voice_t;
typedef struct { uint8_t id; int8_t shift; uint16_t next; uint32_t tick; } sound_part_t;
typedef struct {
    sound_voice_t voices[SOUND_VOICES];
    sound_part_t parts[SOUND_PARTS]; // The first one is the melody, which repeats.
    unsigned within; // Samples since the last tick.
} show_mixer_t;
// SHOW_FX_STOP ends everything. shift moves an effect by semitones.
void show_sound_start(show_mixer_t *m, unsigned id, int shift);
void show_sound_render(show_mixer_t *m, int32_t *mix, size_t count, unsigned volume); // Adds to mix.

// The sound of a clip: blocks of 256 bytes at 12 kHz. Each block starts with one plain sample and the
// decoder position, then holds 504 samples of 4 bits (IMA ADPCM).
#define SHOW_TRACK_RATE 12000
#define SHOW_TRACK_BLOCK 256
#define SHOW_TRACK_SAMPLES 505 // In each block.
#define SHOW_TRACK_RING 8192
typedef struct {
    uint8_t *ring;
    volatile uint32_t head, tail, start; // Bytes written and read since power on. One task writes, the other reads.
    volatile uint8_t wanted;
    uint8_t seen;
    unsigned at, phase;
    int value, index, from, to;
    uint8_t byte;
    bool high;
} show_track_t;
void show_track_begin(show_track_t *t); // Drop what is still waiting. The next byte written starts a new sound.
size_t show_track_room(const show_track_t *t);
void show_track_write(show_track_t *t, const uint8_t *bytes, size_t count);
void show_track_render(show_track_t *t, int32_t *mix, size_t count, unsigned volume);
