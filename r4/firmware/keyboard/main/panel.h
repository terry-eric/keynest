#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// Page 0, landscape, ASCII font 0. All coordinates are in 480x272 pixels. PANEL_USAGE (Codex) and
// the two after it are in panel_usage.h.
enum { PANEL_KEYS, PANEL_MIC, PANEL_MIX, PANEL_NOTE, PANEL_USAGE, PANEL_USAGE_CLAUDE, PANEL_USAGE_BOTH, PANEL_LAYOUTS };
enum { PANEL_TOP=1, PANEL_LIT=2, PANEL_FOOT=4, PANEL_ALL=7 };
enum { PANEL_MIC_IDLE, PANEL_MIC_ON, PANEL_MIC_MUTED };
#define PANEL_THEMES 5
#define PANEL_NAME 8
#define PANEL_NOTE_MAX 16
// Saved per profile. Empty key names fall back to the automatic label.
typedef struct {
    uint8_t schema, layout, theme, dim, show;
    char names[4][PANEL_NAME+1], note[PANEL_NOTE_MAX+1];
} panel_style_t;
typedef struct {
    unsigned volume, brightness, mic_gain, rec, hint; // hint: 1 volume, 2 light, 3 microphone, 0 none.
    bool usb, sd, dirty;
    uint8_t profile, keys, macro, code[4], mod[4];
    uint8_t mic, source[4], level[4];
    panel_style_t style;
} panel_view_t;

static inline void panel_defaults(panel_style_t *s, unsigned profile) {
    memset(s,0,sizeof(*s));
    s->schema=1;
    s->layout=profile==1?PANEL_MIC:profile==2?PANEL_MIX:PANEL_KEYS;
    s->dim=100;
    s->show=PANEL_ALL;
}
// The screen protocol quotes text, so quotes and backslashes are refused.
static inline bool panel_text_valid(const char *text, size_t size) {
    size_t n=0;
    for (; n<size && text[n]; ++n)
        if (text[n]<32 || text[n]>126 || text[n]=='"' || text[n]=='\\') return false;
    return n<size;
}
static inline bool panel_style_valid(const panel_style_t *s) {
    if (s->schema!=1 || s->layout>=PANEL_LAYOUTS || s->theme>=PANEL_THEMES ||
        s->dim<10 || s->dim>100 || s->show>PANEL_ALL) return false;
    for (unsigned i=0;i<4;++i) if (!panel_text_valid(s->names[i],sizeof(s->names[i]))) return false;
    return panel_text_valid(s->note,sizeof(s->note));
}
static inline void panel_label(const panel_view_t *v, unsigned i, char out[12]) {
    unsigned k = v->code[i];
    if (v->style.names[i][0]) snprintf(out,12,"%s",v->style.names[i]);
    else if (v->macro & (1u << i)) snprintf(out,12,"MACRO");
    else if (!k && !v->mod[i]) snprintf(out,12,"OFF");
    else if (v->mod[i]) snprintf(out,12,"COMBO");
    else if (k >= 104 && k <= 115) snprintf(out,12,"F%u",k - 91);
    else if (k >= 58 && k <= 69) snprintf(out,12,"F%u",k - 57);
    else if (k >= 4 && k <= 29) snprintf(out,12,"%c",(int)('A'+k-4));
    else snprintf(out,12,"HID %02X",k);
}

typedef void (*panel_send_t)(const char *format, ...);
static inline void panel_draw_mix(panel_send_t send, const panel_view_t *v, const panel_view_t *old, unsigned accent) {
    static const char *const sources[]={"OFF","CLICK","PIANO","RETRO","BUBBLE","CUSTOM"};
    for (unsigned i=0;i<4;++i) {
        unsigned x=16+114*i, level=v->level[i]>100?100:v->level[i], width=82*level/100;
        if (!old || v->source[i]!=old->source[i])
            send("xstr %u,78,106,40,0,33842,6472,1,1,1,\"%s\"",x,sources[v->source[i]<6?v->source[i]:0]);
        if (!old || v->level[i]!=old->level[i]) {
            send("xstr %u,118,106,64,0,65535,6472,1,1,1,\"%u%%\"",x,level);
            if (width) send("fill %u,166,%u,8,%u",x+12,width,accent);
            if (width<82) send("fill %u,166,%u,8,12976",x+12+width,82-width);
        }
    }
}
static inline void panel_draw(panel_send_t send, const panel_view_t *v, const panel_view_t *old) {
    static const uint16_t accents[PANEL_THEMES]={30681,23903,64904,64469,63390};
    const panel_style_t *s=&v->style;
    const unsigned accent=accents[s->theme<PANEL_THEMES?s->theme:0];
    if (old && memcmp(&old->style,s,sizeof(*s))) old=NULL; // Repaint everything for a new style.
    if (!old) {
        send("dim=%u",(unsigned)s->dim);
        send("cls 2180");
    }
    if (s->show&PANEL_TOP) {
        if (!old || old->profile!=v->profile) {
            const char *mode=v->profile==1?"MEETING":v->profile==2?"MEDIA":"DAILY";
            send("xstr 16,8,200,44,0,65535,2180,0,1,1,\"KEYNEST  %s\"",mode);
            send("fill 16,54,448,2,%u",accent);
        }
        if (!old || old->usb != v->usb || old->sd != v->sd)
            send("xstr 216,8,248,44,0,%u,2180,2,1,1,\"%s   %s\"",accent,
                 v->usb ? "USB ON":"USB --",v->sd ? "SD ON":"SD --");
    }
    if (s->layout==PANEL_MIC) {
        if (!old || old->mic!=v->mic) {
            const char *text=v->mic==PANEL_MIC_MUTED?"MIC MUTED":v->mic==PANEL_MIC_ON?"MIC ON":"MIC IDLE";
            const unsigned ink=v->mic==PANEL_MIC_ON?2180u:65535u;
            const unsigned back=v->mic==PANEL_MIC_MUTED?49511u:v->mic==PANEL_MIC_ON?accent:6472u;
            send("xstr 16,78,448,104,0,%u,%u,1,1,1,\"%s\"",ink,back,text);
        }
    } else if (s->layout==PANEL_MIX) panel_draw_mix(send,v,old,accent);
    else if (s->layout==PANEL_NOTE) {
        if (!old) send("xstr 16,78,448,104,0,%u,6472,1,1,1,\"%s\"",accent,s->note[0]?s->note:"KEYNEST");
    }
    for (unsigned i=0; i<4; ++i) {
        unsigned x=16+114*i, bit=1u<<i;
        if (s->layout==PANEL_KEYS &&
            (!old || v->code[i]!=old->code[i] || v->mod[i]!=old->mod[i] || ((old->macro^v->macro)&bit))) {
            char name[12];
            panel_label(v,i,name);
            send("xstr %u,78,106,40,0,33842,6472,1,1,1,\"0%u\"",x,i+1);
            send("xstr %u,118,106,64,0,65535,6472,1,1,1,\"%s\"",x,name);
        }
        if ((s->show&PANEL_LIT) && (!old || ((old->keys^v->keys)&bit)))
            send("fill %u,182,106,12,%u",x,(v->keys&bit)?accent:12976u);
    }
    const unsigned light=(v->brightness*100+127)/255;
    if (v->hint) { // A key has just changed this value, so it takes the whole row for a moment.
        if (!old || old->hint!=v->hint || old->volume!=v->volume || old->brightness!=v->brightness || old->mic_gain!=v->mic_gain) {
            char text[24];
            if (v->hint==3) snprintf(text,sizeof(text),"MIC GAIN  %u / 16",v->mic_gain);
            else snprintf(text,sizeof(text),"%s  %u%%",v->hint==1?"VOLUME":"LIGHT",v->hint==1?v->volume:light);
            send("xstr 16,210,448,48,0,%u,6472,1,1,1,\"%s\"",accent,text);
        }
    } else if (!(s->show&PANEL_FOOT)) {
        if (old && old->hint) send("fill 16,210,448,48,2180");
    } else if (!old || old->hint || old->volume!=v->volume || old->brightness!=v->brightness ||
        old->dirty!=v->dirty || old->rec!=v->rec) {
        const char *mode = v->rec==4 ? "REC ERR" : v->rec ? "REC" : v->dirty ? "UNSAVED":"READY";
        send("xstr 16,210,448,48,0,%u,2180,1,1,1,\"VOL %u   RGB %u%%   %s\"",
             v->rec ? 64168u:50744u, v->volume, light,mode);
    }
}
