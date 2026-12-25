#define SHOW_SOUND_DATA
#include "show_sound.h"
#include <string.h>

enum { SINE, BELL, LEAD, SQUARE, NOISE };
enum { ATTACK=96 };
static int sine(uint32_t phase) {
    const int16_t *p=sound_sine+(phase>>24);
    return p[0]+((p[1]-p[0])*(int)(phase>>16&255)>>8);
}
static uint32_t step_of(int note) {
    if (note<0) note=0;
    if (note>131) note=131;
    return sound_top[note%12]>>(10-note/12);
}
static void strike(show_mixer_t *m, const sound_note_t *n, int shift) {
    sound_voice_t *v=m->voices;
    for (unsigned i=1;i<SOUND_VOICES;++i) if (m->voices[i].left<v->left) v=&m->voices[i];
    const uint32_t samples=n->length*SOUND_TICK, from=step_of(n->from+shift), to=step_of(n->to+shift);
    *v=(sound_voice_t){.step=from,.left=samples,.scale=(32767u<<10)/samples,.random=1,.wave=n->wave,.level=n->level,
        .slide=to<from ? -(int32_t)((from-to)/samples) : (int32_t)((to-from)/samples)};
}
void show_sound_start(show_mixer_t *m, unsigned id, int shift) {
    if (id>=SHOW_SOUNDS) return;
    if (id==SHOW_FX_STOP) { memset(m,0,sizeof(*m)); return; }
    sound_part_t *p=m->parts;
    if (id<SHOW_TUNE_FIRST) {
        ++p; // Take a free place, or the one that has played longest.
        for (unsigned i=1;i<SOUND_PARTS;++i) {
            sound_part_t *q=&m->parts[i];
            if (p->id && (!q->id || q->tick>p->tick)) p=q;
        }
    }
    *p=(sound_part_t){.id=id,.shift=shift};
}
static void tick(show_mixer_t *m) {
    for (unsigned i=0;i<SOUND_PARTS;++i) {
        sound_part_t *p=&m->parts[i];
        if (!p->id) continue;
        if (sound_list[p->id].length && p->tick>=sound_list[p->id].length) p->tick=p->next=0;
        const sound_note_t *notes=sound_notes+sound_list[p->id].first;
        while (p->next<sound_list[p->id].count && notes[p->next].at<=p->tick) strike(m,&notes[p->next++],p->shift);
        ++p->tick;
        if (!sound_list[p->id].length && p->next>=sound_list[p->id].count) p->id=0; // Its voices play on.
    }
}
static int sample(sound_voice_t *v) {
    const uint32_t p=v->phase;
    int s;
    switch (v->wave) {
        case SINE: s=sine(p); break;
        case BELL: s=(sine(p)*5+sine(p*4)*2+sine(p*7))>>3; break;
        case LEAD: s=(sine(p)*4+sine(p*2)*2+sine(p*3)+sine(p*5))>>3; break;
        case SQUARE: s=p>>31?-12000:12000; break;
        default: s=v->from+((v->to-v->from)*(int)(p>>17)>>15);
    }
    v->phase=p+v->step;
    if (v->wave==NOISE && v->phase<p) {
        v->random=v->random>>1^(v->random&1?0xa3000000u:0);
        v->from=v->to; v->to=(int)(v->random&0x7fff)-16384;
    }
    v->step+=v->slide;
    int gain=v->left*v->scale>>10;
    gain=gain*gain>>15; // A plucked sound: quick at first, silent at the end.
    if (v->age<ATTACK) gain=gain*(int)v->age++/ATTACK;
    --v->left;
    return (s*gain>>15)*v->level>>8;
}
void show_sound_render(show_mixer_t *m, int32_t *mix, size_t count, unsigned volume) {
    while (count) {
        if (!m->within) tick(m);
        size_t n=SOUND_TICK-m->within;
        if (n>count) n=count;
        for (unsigned i=0;i<SOUND_VOICES;++i) {
            sound_voice_t *v=&m->voices[i];
            for (size_t j=0;j<n && v->left;++j) mix[j]+=sample(v)*(int)volume/100;
        }
        mix+=n; count-=n;
        m->within=(m->within+n)%SOUND_TICK;
    }
}

static const int8_t moves[8]={-1,-1,-1,-1,2,4,6,8};
static const int16_t steps[89]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,
    190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,
    3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
void show_track_begin(show_track_t *t) {
    t->start=t->head;
    __sync_synchronize();
    ++t->wanted; // The reader does the rest, so both tasks never change the same number.
}
size_t show_track_room(const show_track_t *t) { return t->ring ? SHOW_TRACK_RING-(t->head-t->tail) : 0; }
void show_track_write(show_track_t *t, const uint8_t *bytes, size_t count) {
    for (size_t i=0;i<count;++i) t->ring[(t->head+i)%SHOW_TRACK_RING]=bytes[i];
    __sync_synchronize(); // The other core may only see the new end after the bytes.
    t->head+=count;
}
static int track_byte(show_track_t *t) {
    if (t->tail==t->head) return -1;
    __sync_synchronize();
    const int v=t->ring[t->tail%SHOW_TRACK_RING];
    ++t->tail;
    t->at=(t->at+1)%SHOW_TRACK_BLOCK;
    return v;
}
// The next sample at 12 kHz. False: nothing is waiting.
static bool track_next(show_track_t *t) {
    if (!t->at && !t->high) {
        if (t->head-t->tail<4) return false;
        const int low=track_byte(t), high=track_byte(t);
        t->value=(int16_t)(low|high<<8);
        t->index=track_byte(t);
        track_byte(t);
        if (t->index>88) t->index=88;
        return true;
    }
    int code;
    if (t->high) { code=t->byte>>4; t->high=false; }
    else {
        const int v=track_byte(t);
        if (v<0) return false;
        t->byte=v; t->high=true; code=v&15;
    }
    const int step=steps[t->index];
    int change=step>>3;
    if (code&1) change+=step>>2;
    if (code&2) change+=step>>1;
    if (code&4) change+=step;
    t->value+=code&8?-change:change;
    if (t->value>32767) t->value=32767;
    if (t->value<-32768) t->value=-32768;
    t->index+=moves[code&7];
    if (t->index<0) t->index=0;
    if (t->index>88) t->index=88;
    return true;
}
void show_track_render(show_track_t *t, int32_t *mix, size_t count, unsigned volume) {
    if (!t->ring) return;
    if (t->seen!=t->wanted) {
        t->seen=t->wanted;
        __sync_synchronize();
        t->tail=t->start; t->at=0; t->high=false;
    }
    for (size_t i=0;i<count;++i) {
        if (!t->phase) {
            t->from=t->to;
            if (track_next(t)) t->to=t->value;
            else if (t->to) t->to-=t->to/16?t->to/16:t->to; // Fade out instead of a click.
        }
        mix[i]+=(t->from+(t->to-t->from)*(int)t->phase/4)*(int)volume/100;
        t->phase=(t->phase+1)%4;
    }
}
