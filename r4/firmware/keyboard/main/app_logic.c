#include "app_logic.h"
#include <string.h>
#include <math.h>

void logic_defaults(keypad_config_t *c) {
    memset(c, 0, sizeof(*c));
    for (unsigned i=0; i<4; ++i) c->mix[i]=KEYPAD_NEUTRAL;
    c->schema = 1; c->led_mode = LED_RIPPLE; c->brightness = 64;
    c->speed = 80; c->volume = 10; c->mic_gain = 2; c->sound = SOUND_PIANO;
    c->color[0] = 120; c->color[1] = 88; c->color[2] = 255;
    for (unsigned i = 0; i < 4; ++i) c->keycodes[i] = 0x68 + i; // F13..F16
}
uint8_t logic_volume_step(unsigned volume, bool up) { // Smaller steps where the ear notices them.
    if (up) { const unsigned step=volume<20?5:10; volume=(volume/step+1)*step; }
    else if (volume) { const unsigned step=volume<=20?5:10; volume=(volume-1)/step*step; }
    return volume>100?100:volume;
}
void logic_adjust(keypad_config_t *c, unsigned what, bool up) {
    if (what==ADJUST_VOLUME) c->volume=logic_volume_step(c->volume,up);
    else if (what==ADJUST_LIGHT) {
        int tenth=(c->brightness*10+127)/255+(up?1:-1);
        tenth=tenth<0?0:tenth>10?10:tenth;
        c->brightness=(tenth*255+5)/10;
    } else if (what==ADJUST_MIC && c->mic_gain!=(up?16:1)) c->mic_gain+=up?1:-1;
}
bool logic_config_valid(const keypad_config_t *c) {
    if (!c || c->schema != 1 || c->led_mode >= LED_MODE_COUNT || c->sound >= SOUND_COUNT ||
        c->speed < 20 || c->speed > 200 || c->volume > 100 || c->mic_gain < 1 || c->mic_gain > 16) return false;
    for (unsigned i = 0; i < 4; ++i)
        if (c->keycodes[i] && (c->keycodes[i] < 4 || c->keycodes[i] > 0x73)) return false;
    for (unsigned i=0; i<4; ++i) {
        const keypad_strip_t *m=&c->mix[i];
        if (m->source>SOUND_COUNT || m->level>100 || m->pitch>24 ||
            m->sustain>100 || m->reverb>100) return false;
    }
    return true;
}
void logic_hid_report(uint8_t down, const keypad_config_t *c, keypad_report_t *r) {
    memset(r, 0, sizeof(*r));
    unsigned count = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (!(down & (1U << i))) continue;
        r->modifiers |= c->modifiers[i];
        uint8_t code = c->keycodes[i];
        bool duplicate = false;
        for (unsigned j = 0; j < count; ++j) duplicate |= r->keys[j] == code;
        if (code && !duplicate) r->keys[count++] = code;
    }
}
int16_t logic_mic_pcm16(int32_t pcm24, unsigned gain) {
    int64_t value = (int64_t)pcm24 * gain / 256;
    if (value > 32767) value = 32767;
    if (value < -32768) value = -32768;
    return (int16_t)value;
}
static void le16(uint8_t *p, uint16_t n) { p[0] = n; p[1] = n >> 8; }
static void le32(uint8_t *p, uint32_t n) { for (unsigned i = 0; i < 4; ++i) p[i] = n >> (8 * i); }
void logic_wav_header(uint8_t h[44], uint32_t frames) {
    memset(h, 0, 44);
    memcpy(h, "RIFF", 4); le32(h + 4, 36 + frames * 2); memcpy(h + 8, "WAVEfmt ", 8);
    le32(h + 16, 16); le16(h + 20, 1); le16(h + 22, 1);
    le32(h + 24, CAPTURE_RATE); le32(h + 28, CAPTURE_RATE * 2);
    le16(h + 32, 2); le16(h + 34, 16); memcpy(h + 36, "data", 4); le32(h + 40, frames * 2);
}
uint32_t logic_crc32(uint32_t seed, const void *data, size_t length) {
    const uint8_t *bytes = data; uint32_t crc = ~seed;
    for (size_t i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1)));
    }
    return ~crc;
}
static const float notes[] = {261.626f, 329.628f, 391.995f, 523.251f};
#include "piano_pcm.h"

// Sound ID 2 stays compatible with all saved profiles. Play the recorded
// attack once, sustain while held, then damp the string on key-up.
enum { PIANO_MIN_HOLD = 3600, PIANO_RELEASE = 15360, PIANO_RESTRIKE = 288 };
void logic_voice_start(keypad_voice_t *v, unsigned key, unsigned effect) {
    const unsigned lengths[] = {0, 3360, KN_PIANO_FRAMES, 7200, 8640, 0};
    *v = (keypad_voice_t){.effect = effect < SOUND_COUNT ? effect : 0, .key = key % 4};
    v->length = lengths[v->effect];
    v->level = v->rate = 1.0f;
    v->release_frames = PIANO_RELEASE;
}
float logic_rate(unsigned pitch) {
    static const float rate[] = {0.50000000f, 0.52973155f, 0.56123102f, 0.59460356f, 0.62996052f, 0.66741993f, 0.70710678f, 0.74915354f, 0.79370053f, 0.84089642f, 0.89089872f, 0.94387431f, 1.00000000f, 1.05946309f, 1.12246205f, 1.18920712f, 1.25992105f, 1.33483985f, 1.41421356f, 1.49830708f, 1.58740105f, 1.68179283f, 1.78179744f, 1.88774863f, 2.00000000f};
    return rate[pitch<=24 ? pitch : 12];
}
void logic_voice_tune(keypad_voice_t *v, const keypad_strip_t *m) {
    v->level=m->level*0.01f;
    v->send=m->reverb*0.01f;
    v->rate=logic_rate(m->pitch);
    if (v->effect==SOUND_PIANO) {
        v->length=(unsigned)(KN_PIANO_FRAMES/v->rate);
        if (m->sustain) v->release_frames=m->sustain*576U;
    } else if (v->length && m->sustain) {
        v->length=PIANO_MIN_HOLD+m->sustain*576U;
    }
}
void logic_voice_release(keypad_voice_t *v) {
    if (v->effect != SOUND_PIANO || v->release_at || v->position >= v->length) return;
    v->release_at = v->position < PIANO_MIN_HOLD ? PIANO_MIN_HOLD : v->position;
    unsigned end = v->release_at + v->release_frames;
    if (end < v->length) v->length = end;
}
static inline float damper(const keypad_voice_t *v) {
    if (!v->release_at || v->position <= v->release_at) return 1.0f;
    float t = 1.0f - (v->position - v->release_at) * (1.0f / v->release_frames);
    return t*t*t;
}
void logic_voice_strike(keypad_voice_t *v, unsigned key, unsigned effect) {
    // The audio worker owns initialized voices. Keep a 6 ms piece of the
    // previous strike so re-articulation never truncates a live sample.
    unsigned tail = 0;
    float gain = 0.0f;
    if (effect == SOUND_PIANO && v->effect == SOUND_PIANO &&
        v->key == key && v->position < v->length) {
        if (!v->position) return;
        tail = v->position;
        gain = damper(v);
    }
    float previous_rate=v->rate;
    logic_voice_start(v,key,effect);
    v->tail_rate=previous_rate;
    v->tail_position = tail;
    v->tail_gain = gain;
}
static inline float piano_read(unsigned key, float p) {
    if (p >= KN_PIANO_FRAMES) return 0.0f;
    p *= 0.5f;
    unsigned n=(unsigned)p;
    const int16_t *s=piano_pcm[key]+n;
    return s[0]+(s[1]-s[0])*(p-n);
}
static inline float piano_tick(keypad_voice_t *v, float *weight) {
    unsigned p = v->position;
    float gain = damper(v);
    float sample = piano_read(v->key,p*v->rate)*gain;
    // The fading body of a note should not duck the next hammer attack.
    float w = p < 240 ? p*(1.0f/240) : p < 7200 ? 1.0f :
              p < 36000 ? (36000-p)*(1.0f/28800) : 0.0f;
    w *= gain;
    if (v->tail_gain > 0 && p < PIANO_RESTRIKE) {
        float f = 1.0f - p*(1.0f/PIANO_RESTRIKE);
        sample += piano_read(v->key,(v->tail_position+p)*v->tail_rate)*v->tail_gain*f;
        unsigned last = v->tail_position;
        float old = last < 240 ? last*(1.0f/240) : last < 7200 ? 1.0f :
                    last < 36000 ? (36000-last)*(1.0f/28800) : 0.0f;
        w = w*(1.0f-f) + old*v->tail_gain*f;
    }
    *weight = w;
    v->position++;
    return sample;
}
// A quiet track uses proportionately less headroom. Do not attenuate
// a single voice, or send the USB host's stream to the room.
void logic_bus_add(keypad_bus_t *b,float pcm,float weight,float level,float send) {
    pcm*=level;
    weight*=level;
    b->dry+=pcm;
    b->send+=pcm*send;
    b->total+=weight;
    if (weight>b->strongest) b->strongest=weight;
}
// Four delay lines with a damped, energy-preserving Householder reflection.
// Store at half scale to leave room for feedback inside the delay lines.
static float ambience(keypad_room_t *r,float input) {
    static const unsigned length[4]={1031,1217,1481,1777};
    if (input!=0) r->active=KEYPAD_RATE*2;
    if (!r->active) return 0;
    float sum=0;
    for (unsigned i=0;i<4;++i) {
        float y=r->delay[i][r->cursor[i]];
        r->damp[i]+=0.46f*(y-r->damp[i]);
        sum+=r->damp[i];
    }
    for (unsigned i=0;i<4;++i) {
        float x=input*0.36f + 0.68f*(r->damp[i]-0.5f*sum);
        r->delay[i][r->cursor[i]]=(int16_t)(x>32767?32767:x< -32767?-32767:x);
        if (++r->cursor[i]==length[i]) r->cursor[i]=0;
    }
    --r->active;
    return (r->damp[0]-r->damp[1]+r->damp[2]-r->damp[3])*0.52f;
}
int32_t logic_bus_finish(const keypad_bus_t *b,keypad_room_t *room,unsigned volume) {
    float gain=1.0f/(1.0f+(b->total-b->strongest));
    float wet=room?ambience(room,b->send*gain):0;
    return (int32_t)((b->dry*gain+wet)*((volume>100?100:volume)*0.01f));
}
void logic_sound_render(keypad_voice_t voices[4], keypad_bus_t *bus) {
    for (unsigned i = 0; i < 4; ++i) {
        keypad_voice_t *v = &voices[i];
        if (v->position >= v->length) continue;
        if (v->effect == SOUND_PIANO) {
            float weight;
            float pcm=piano_tick(v,&weight);
            logic_bus_add(bus,pcm,0.5f*weight,v->level,v->send);
            continue;
        }
        float t = v->position / (float)KEYPAD_RATE, freq = notes[v->key]*v->rate, wave;
        float envelope = fminf(1, fminf(v->position / 240.0f, (v->length - v->position) / 960.0f));
        float decay=t;
        if (v->effect==SOUND_CLICK) decay*=3360.0f/v->length;
        if (v->effect==SOUND_BUBBLE) decay*=8640.0f/v->length;
        if (v->effect == SOUND_CLICK) wave = sinf(6.2831853f * (freq * 4) * t) * expf(-50 * decay);
        else if (v->effect == SOUND_RETRO) {
            float phase = 6.2831853f * freq * (t < 0.075f ? 2 : 1) * t;
            wave = sinf(phase) > 0 ? 0.45f : -0.45f;
        } else wave = sinf(6.2831853f * (freq * t + 1400 * t * t)) * expf(-12 * decay);
        logic_bus_add(bus,16000.0f*wave*envelope,envelope,v->level,v->send);
        ++v->position;
    }
}
int32_t logic_sound_sample(keypad_voice_t voices[4], unsigned volume) {
    keypad_bus_t b={0};
    logic_sound_render(voices,&b);
    return logic_bus_finish(&b,NULL,volume);
}
int16_t logic_limit_sample(keypad_limiter_t *limiter, int32_t sample) {
    // Wide accumulation preserves overlapping waves. Immediate gain reduction
    // prevents overload; a 50 ms release avoids jumps as another voice ends.
    uint32_t magnitude=sample<0?(uint32_t)(-(int64_t)sample):(uint32_t)sample;
    const uint32_t ceiling=28000, unity=65536;
    uint32_t target=magnitude>ceiling?(uint32_t)(((uint64_t)ceiling*unity)/magnitude):unity;
    if(target<limiter->gain)limiter->gain=target;
    else limiter->gain+=(target-limiter->gain+2399)/2400;
    return (int16_t)(((int64_t)sample*limiter->gain)/unity);
}
static void hue(float h, uint8_t color[3]) {
    float x = 1 - fabsf(fmodf(h / 60, 2) - 1), r = 0, g = 0, b = 0;
    if (h < 60) { r = 1; g = x; } else if (h < 120) { r = x; g = 1; }
    else if (h < 180) { g = 1; b = x; } else if (h < 240) { g = x; b = 1; }
    else if (h < 300) { r = x; b = 1; } else { r = 1; b = x; }
    color[0] = r * 255; color[1] = g * 255; color[2] = b * 255;
}
void logic_led_frame(const keypad_config_t *c, uint64_t now, const uint64_t pulses[4],
                     uint8_t down, float mic_peak, uint8_t rgb[4][3]) {
    float phase = (float)fmod((double)now * c->speed / 250000.0, 1.0);
    for (unsigned i = 0; i < 4; ++i) {
        float level = 1;
        uint8_t color[3]; memcpy(color, c->color, 3);
        switch (c->led_mode) {
            case LED_OFF: level = 0; break;
            case LED_BREATHE: level = 0.08f + 0.92f * (1 - cosf(phase * 6.2831853f)) / 2; break;
            case LED_RAINBOW: hue(fmodf(phase * 360 + i * 75, 360), color); break;
            case LED_RIPPLE:
                level = 0.06f;
                for (unsigned j = 0; j < 4; ++j) {
                    if (!pulses[j] || now < pulses[j]) continue;
                    float age = (now - pulses[j]) * c->speed / 100.0f;
                    int distance = (int)i - (int)j; if (distance < 0) distance = -distance;
                    float delayed = age - distance * 75;
                    if (delayed >= 0 && delayed < 450) level = fmaxf(level, 1 - delayed / 450);
                }
                break;
            case LED_METER:
                level = fmaxf(0.03f, fminf(1, mic_peak * 4 - i));
                color[0] = i >= 3 ? 255 : 32; color[1] = i >= 3 ? 64 : 255; color[2] = 120;
                break;
            default: break;
        }
        if (c->led_mode != LED_OFF && (down & (1U << i))) level = 1;
        for (unsigned j = 0; j < 3; ++j) rgb[i][j] = (uint8_t)(color[j] * level);
    }
}
