#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// A single UAC1 function, following the existing CDC (0,1) and HID (2).
// AC header + speaker IT/FU/OT + microphone IT/FU/OT = 71 bytes.
// 48 kHz signed LE16, one full-speed USB frame per packet.
#define KN_AC 3
#define KN_SP 4
#define KN_MIC 5
#define KN_OUT 0x04
#define KN_IN 0x84
#define KN_USB_FRAMES 48
#define KN_OUT_BYTES 192
#define KN_IN_BYTES 96
#define KN_AS(itf,str,terminal,ch,ep,sync,bytes) \
    9,4,itf,0,0,1,2,0,str, \
    9,4,itf,1,1,1,2,0,str, \
    7,0x24,1,terminal,1,1,0, \
    11,0x24,2,1,ch,2,16,1,0x80,0xbb,0, \
    9,5,ep,sync,bytes,0,1,0,0, \
    7,0x25,1,0,0,0,0
#define KN_AUDIO_DESC \
    8,11,KN_AC,3,1,1,0,2, \
    9,4,KN_AC,0,0,1,1,0,2, \
    10,0x24,1,0,1,71,0,2,KN_SP,KN_MIC, \
    12,0x24,2,1,1,1,0,2,3,0,0,0, \
    10,0x24,6,2,1,1,3,0,0,0, \
    9,0x24,3,3,1,3,0,2,6, \
    12,0x24,2,4,1,2,0,1,0,0,0,7, \
    9,0x24,6,5,4,1,3,0,0, \
    9,0x24,3,6,1,1,0,5,0, \
    KN_AS(KN_SP,6,1,2,KN_OUT,0x09,KN_OUT_BYTES), \
    KN_AS(KN_MIC,7,6,1,KN_IN,0x0d,KN_IN_BYTES)
#define KN_AUDIO_LENGTH (8+9+71+52+52)

typedef struct {
    bool active, muted;
    int16_t db256;
    uint32_t packets, gaps;
} kn_stream_status_t;
void kn_audio_status(kn_stream_status_t channels[2]);
void kn_audio_process(const int16_t *mic, int32_t *mix, size_t count, unsigned volume);
