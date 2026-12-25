#pragma once
#include "show.h"
#include <stddef.h>

// Days on which a program plays by itself. The settings store this order, so only append.
#define DAY_OWN 4 // Days the user adds, such as birthdays. They come first.
enum { DAY_COUNTDOWN=DAY_OWN, DAY_NEW_YEAR, DAY_EVE, DAY_SPRING, DAY_LANTERN, DAY_VALENTINE, DAY_CHILDREN, DAY_MOTHER, DAY_DRAGON,
    DAY_FATHER, DAY_QIXI, DAY_MOON, DAY_NATIONAL, DAY_HALLOWEEN, DAY_CHRISTMAS, DAY_COUNT };
// DAY_SOUND_CLIP+n is the sound of clip n, DAY_SOUND_TUNE+n a melody.
enum { DAY_SOUND_MATCH, DAY_SOUND_OFF, DAY_SOUND_CLIP, DAY_SOUND_TUNE=DAY_SOUND_CLIP+SHOW_FILES, DAY_SOUND_COUNT=DAY_SOUND_TUNE+SHOW_SOUNDS-SHOW_TUNE_FIRST };
typedef struct {
    uint8_t schema, volume;     // The volume is for every program, 0 to 100.
    uint8_t hourly, from, to;   // Once after the clock is set, or every hour from "from" until before "to".
    uint8_t seconds;
    uint8_t show[DAY_COUNT];    // 0: this day is off.
    uint8_t sound[DAY_COUNT];
    uint8_t month[DAY_OWN], date[DAY_OWN]; // Month 0: not set.
    uint32_t mine;              // One bit for each day: play the user's own clip, as soon as there is one.
} show_days_t;
#define SHOW_DAYS_SAVED offsetof(show_days_t,mine) // "mine" is saved apart, so older firmware still reads the rest.

void show_days_defaults(show_days_t *p);
bool show_days_valid(const show_days_t *p);
int show_day_first(const show_days_t *p, unsigned day, int year); // Days since 1970, or -1.
unsigned show_days_today(const show_days_t *p, uint32_t local);   // Which day is it? DAY_COUNT for none.
// The day whose program must start now, or DAY_COUNT. "done" remembers what has played.
unsigned show_days_due(uint32_t *done, const show_days_t *p, uint32_t local);
unsigned show_day_seconds(const show_days_t *p, unsigned day);
uint32_t show_day_clip_ms(const show_days_t *p, const show_media_t *clip); // A clip always plays to its end, a short one more than once.
// What is heard with the program of this day. "audio": that program is a clip with its own sound.
typedef struct { uint8_t tune; int8_t clip; bool effects, track; } show_day_music_t; // clip -1: none.
show_day_music_t show_day_music(const show_days_t *p, unsigned day, bool audio);
const show_theme_t *show_day_theme(unsigned day);           // NULL: the normal colours.
unsigned show_day_scene(unsigned day, unsigned show);       // The scene that this day plays instead of its built-in program, or 0.
const show_text_t *show_day_greeting(unsigned day);         // NULL for the days of the user.
