#pragma once
#include "show.h"

// Saved per profile. 0 means nothing.
typedef struct { uint8_t schema, keys[4], idle, minutes, seconds, button; } show_prefs_t;
enum { SHOW_BY_WEB, SHOW_BY_KEY, SHOW_BY_IDLE, SHOW_BY_BUTTON };
#define SHOW_QUIT_MS 1200 // Hold keys 1 and 4 to leave a game.
#define SHOW_GAME_IDLE_MS 45000

typedef struct {
    uint8_t playing, origin, blocked, serial; // serial changes for every new start or stop.
    bool ready, timed;
    uint32_t until, quiet, touched, chord, held;
} show_control_t;
typedef struct { uint32_t now; uint8_t down, pressed; bool online, button; } show_input_t;

void show_prefs_defaults(show_prefs_t *p);
bool show_prefs_valid(const show_prefs_t *p);
// Games and the picker need the four keys, so shortcuts pause while they run.
bool show_takes_keys(unsigned id);
// id SHOW_STOP stops. seconds 0 plays until something else stops it.
void show_control_play(show_control_t *c, unsigned id, unsigned seconds, unsigned origin, uint32_t now);
// Returns the keys that may still reach the computer.
uint8_t show_control_tick(show_control_t *c, const show_prefs_t *p, const show_input_t *in);
