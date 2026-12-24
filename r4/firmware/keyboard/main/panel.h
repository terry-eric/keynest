#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// Page 0, landscape, ASCII font 0. All coordinates are in 480x272 pixels.
typedef struct {
    unsigned volume, brightness, rec;
    bool usb, sd, dirty;
    uint8_t profile, keys, macro, code[4], mod[4];
} panel_view_t;

typedef struct { uint8_t pos, page; } panel_decoder_t;

// sendme returns 66 <page> FF FF FF. Ignore unsolicited command responses.
static inline bool panel_byte(panel_decoder_t *d, uint8_t byte) {
    if (!d->pos) d->pos = byte == 0x66;
    else if (d->pos == 1) { d->page = byte; d->pos = 2; }
    else if (byte != 0xff) d->pos = byte == 0x66;
    else if (++d->pos == 5) { d->pos = 0; return true; }
    return false;
}
static inline void panel_label(const panel_view_t *v, unsigned i, char out[12]) {
    unsigned k = v->code[i];
    if (v->macro & (1u << i)) snprintf(out,12,"MACRO");
    else if (!k && !v->mod[i]) snprintf(out,12,"OFF");
    else if (v->mod[i]) snprintf(out,12,"COMBO");
    else if (k >= 104 && k <= 115) snprintf(out,12,"F%u",k - 91);
    else if (k >= 58 && k <= 69) snprintf(out,12,"F%u",k - 57);
    else if (k >= 4 && k <= 29) snprintf(out,12,"%c",(int)('A'+k-4));
    else snprintf(out,12,"HID %02X",k);
}

typedef void (*panel_send_t)(const char *format, ...);
static inline void panel_draw(panel_send_t send, const panel_view_t *v, const panel_view_t *old) {
    if (!old) send("cls 2180");
    if (!old || old->profile!=v->profile) {
        const char *mode=v->profile==1?"MEETING":v->profile==2?"MEDIA":"DAILY";
        send("xstr 16,8,200,44,0,65535,2180,0,1,1,\"KEYNEST  %s\"",mode);
        send("fill 16,54,448,2,13899");
    }
    if (!old || old->usb != v->usb || old->sd != v->sd)
        send("xstr 216,8,248,44,0,30681,2180,2,1,1,\"%s   %s\"",
             v->usb ? "USB ON":"USB --",v->sd ? "SD ON":"SD --");
    for (unsigned i=0; i<4; ++i) {
        unsigned x=16+114*i, bit=1u<<i;
        if (!old || v->code[i]!=old->code[i] || v->mod[i]!=old->mod[i] || ((old->macro^v->macro)&bit)) {
            char name[12];
            panel_label(v,i,name);
            send("xstr %u,78,106,40,0,33842,6472,1,1,1,\"0%u\"",x,i+1);
            send("xstr %u,118,106,64,0,65535,6472,1,1,1,\"%s\"",x,name);
        }
        if (!old || ((old->keys^v->keys)&bit))
            send("fill %u,182,106,12,%u",x,(v->keys&bit)?30681u:12976u);
    }
    if (!old || old->volume!=v->volume || old->brightness!=v->brightness ||
        old->dirty!=v->dirty || old->rec!=v->rec) {
        const char *mode = v->rec==4 ? "REC ERR" : v->rec ? "REC" : v->dirty ? "UNSAVED":"READY";
        send("xstr 16,210,448,48,0,%u,2180,1,1,1,\"VOL %u   RGB %u%%   %s\"",
             v->rec ? 64168u:50744u, v->volume, (v->brightness*100+127)/255,mode);
    }
}
