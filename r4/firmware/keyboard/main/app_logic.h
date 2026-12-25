#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define KEYPAD_RATE 48000U
#define CAPTURE_RATE 16000U
#define FLASH_CAPTURE_FRAMES 32768U
#define KEYPAD_KEYS 4
enum { LED_OFF, LED_SOLID, LED_BREATHE, LED_RAINBOW, LED_RIPPLE, LED_METER, LED_MODE_COUNT };
enum { SOUND_OFF, SOUND_CLICK, SOUND_PIANO, SOUND_RETRO, SOUND_BUBBLE, SOUND_CUSTOM, SOUND_COUNT };
// Wire layout per key: SOUND_COUNT follows the profile, pitch 12 = unison.
typedef struct { uint8_t source, level, pitch, sustain, reverb; } keypad_strip_t;
#define KEYPAD_NEUTRAL ((keypad_strip_t){SOUND_COUNT,100,12,0,0})
typedef struct {
    uint32_t schema;
    uint8_t led_mode, brightness, speed, volume, mic_gain, sound;
    uint8_t color[3], keycodes[4], modifiers[4];
    uint8_t legacy_pad[3];
    keypad_strip_t mix[KEYPAD_KEYS];
} keypad_config_t;
typedef char check_layout[(sizeof(keypad_config_t)==44 && sizeof(keypad_strip_t)==5)?1:-1];
typedef struct { uint8_t modifiers, reserved, keys[6]; } keypad_report_t;
typedef struct {
    unsigned position, length;
    uint8_t effect, key;
    unsigned release_at, tail_position;
    float tail_gain, rate, tail_rate, level, send;
    unsigned release_frames;
} keypad_voice_t;

typedef struct { float dry, send, total, strongest; } keypad_bus_t;
typedef struct {
    int16_t delay[4][1777];
    unsigned cursor[4], active;
    float damp[4];
} keypad_room_t;
float logic_rate(unsigned pitch);
void logic_voice_tune(keypad_voice_t *v, const keypad_strip_t *strip);
void logic_sound_render(keypad_voice_t voices[4], keypad_bus_t *bus);
void logic_bus_add(keypad_bus_t *bus, float pcm, float weight, float level, float send);
int32_t logic_bus_finish(const keypad_bus_t *bus, keypad_room_t *room, unsigned volume);
typedef struct { uint32_t gain; } keypad_limiter_t;
void logic_defaults(keypad_config_t *config);
// What a key can turn up or down.
enum { ADJUST_VOLUME, ADJUST_LIGHT, ADJUST_MIC, ADJUST_COUNT };
uint8_t logic_volume_step(unsigned volume, bool up);
void logic_adjust(keypad_config_t *config, unsigned what, bool up);
bool logic_config_valid(const keypad_config_t *config);
void logic_hid_report(uint8_t down, const keypad_config_t *config, keypad_report_t *report);
int16_t logic_mic_pcm16(int32_t pcm24, unsigned gain);
void logic_wav_header(uint8_t header[44], uint32_t frames);
uint32_t logic_crc32(uint32_t seed, const void *data, size_t length);
void logic_voice_start(keypad_voice_t *voice, unsigned key, unsigned effect);
void logic_voice_strike(keypad_voice_t *voice, unsigned key, unsigned effect);
void logic_voice_release(keypad_voice_t *voice);
int32_t logic_sound_sample(keypad_voice_t voices[4], unsigned volume);
int16_t logic_limit_sample(keypad_limiter_t *limiter, int32_t sample);
void logic_led_frame(const keypad_config_t *config, uint64_t now_ms,
                     const uint64_t pulses[4], uint8_t down, float mic_peak, uint8_t rgb[4][3]);
