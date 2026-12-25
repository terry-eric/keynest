#include "../firmware/keyboard/main/app_logic.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#undef assert
#define assert(condition) do { if (!(condition)) { fprintf(stderr, "FAIL at line %d: %s\n", __LINE__, #condition); return 1; } } while (0)

static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
int main(void) {
    keypad_config_t c; logic_defaults(&c); assert(logic_config_valid(&c));
    keypad_config_t legacy=c;
    legacy.sound=SOUND_RETRO;legacy.keycodes[1]=20;
    memcpy(&c,&legacy,24);
    assert(logic_config_valid(&c) && c.sound==3 && c.keycodes[1]==20);
    for(unsigned k=0;k<4;++k){
        assert(!memcmp(&c.mix[k],&KEYPAD_NEUTRAL,5));
        for(unsigned j=0;j<5;++j){
            ((uint8_t*)&c.mix[k])[j]=255;
            assert(!logic_config_valid(&c));
            c.mix[k]=KEYPAD_NEUTRAL;
        }
    }
    logic_defaults(&c);
    static keypad_room_t room;
    keypad_bus_t b={0};
    logic_bus_add(&b,10000,1,1,1);
    assert(logic_bus_finish(&b,&room,100)==10000);
    memset(&b,0,sizeof(b));
    unsigned echoes=0;
    for(unsigned p=0;p<100000;++p) {
        int32_t x=logic_bus_finish(&b,&room,100);
        if(x)++echoes;
        if(p<1030 || p>96000)assert(x==0);
    }
    assert(echoes>100);
    for(unsigned pitch=0;pitch<=24;++pitch){
        keypad_voice_t note[4]={0}; keypad_strip_t m={2,100,pitch,100,0};
        logic_voice_start(note,0,SOUND_PIANO);logic_voice_tune(note,&m);
        if(pitch==24)assert(note->length==62400);
        if(pitch==0)assert(note->length==249600);
        logic_voice_release(note);assert(note->length==61200);
        for(unsigned j=0;j<61200;++j)logic_sound_sample(note,100);
        assert(logic_sound_sample(note,100)==0);
    }
    puts("PASS: legacy profile, bounds, room decay, all 25 pitches and key-up");
    keypad_report_t report;
    for (unsigned mask = 0; mask < 16; ++mask) {
        logic_hid_report(mask, &c, &report); unsigned count = 0;
        for (unsigned i = 0; i < 4; ++i) if (mask & (1U << i)) assert(report.keys[count++] == 104 + i);
        for (unsigned i = count; i < 6; ++i) assert(report.keys[i] == 0);
    }
    c.keycodes[0] = c.keycodes[1] = 4; c.modifiers[0] = 1; c.modifiers[1] = 2;
    logic_hid_report(3, &c, &report); assert(report.modifiers == 3 && report.keys[0] == 4 && report.keys[1] == 0);
    logic_hid_report(0, &c, &report); assert(report.modifiers == 0 && report.keys[0] == 0);
    c.keycodes[0] = 0; logic_hid_report(1, &c, &report); assert(report.modifiers == 1 && report.keys[0] == 0);
    // Keys that turn something up or down: the ends hold, and every step is a valid setting.
    static const uint8_t steps[]={0,5,10,15,20,30,40,50,60,70,80,90,100};
    for(unsigned i=0;i<13;++i){assert(logic_volume_step(steps[i],true)==steps[i<12?i+1:12]);assert(logic_volume_step(steps[i],false)==steps[i?i-1:0]);}
    assert(logic_volume_step(17,true)==20 && logic_volume_step(17,false)==15 && logic_volume_step(95,true)==100 && logic_volume_step(95,false)==90 && logic_volume_step(23,false)==20);
    for(unsigned what=0;what<ADJUST_COUNT;++what){
        keypad_config_t a=c, up, down;
        for(unsigned i=0;i<20;++i){logic_adjust(&a,what,true);assert(logic_config_valid(&a));} up=a;
        for(unsigned i=0;i<20;++i){logic_adjust(&a,what,false);assert(logic_config_valid(&a));} down=a;
        assert(what!=ADJUST_VOLUME || (up.volume==100 && down.volume==0));
        assert(what!=ADJUST_LIGHT || (up.brightness==255 && down.brightness==0));
        assert(what!=ADJUST_MIC || (up.mic_gain==16 && down.mic_gain==1));
        a.volume=c.volume;a.brightness=c.brightness;a.mic_gain=c.mic_gain;assert(!memcmp(&a,&c,sizeof(c))); // Nothing else changes.
    }
    keypad_config_t light=c;light.brightness=163;logic_adjust(&light,ADJUST_LIGHT,true);assert(light.brightness==179);logic_adjust(&light,ADJUST_LIGHT,false);assert(light.brightness==153);
    c.keycodes[0] = 3; assert(!logic_config_valid(&c)); c.keycodes[0] = 116; assert(!logic_config_valid(&c));
    logic_defaults(&c); c.speed = 19; assert(!logic_config_valid(&c)); c.speed = 200; assert(logic_config_valid(&c));
    assert(logic_mic_pcm16(-8388608, 1) == -32768 && logic_mic_pcm16(8388607, 1) == 32767);
    assert(logic_mic_pcm16(8388607, 16) == 32767 && logic_mic_pcm16(-8388608, 16) == -32768);
    uint8_t header[44]; logic_wav_header(header, 32768);
    assert(!memcmp(header, "RIFF", 4) && !memcmp(header + 8, "WAVEfmt ", 8));
    assert(le32(header + 4) == 65572 && le32(header + 24) == 16000 && le32(header + 28) == 32000 && le32(header + 40) == 65536);
    assert(logic_crc32(0, "123456789", 9) == 0xcbf43926U);
    assert(logic_crc32(logic_crc32(0, "1234", 4), "56789", 5) == 0xcbf43926U);
    for (unsigned effect = 0; effect < SOUND_COUNT; ++effect) {
        keypad_voice_t voices[4]; for (unsigned i = 0; i < 4; ++i) logic_voice_start(&voices[i], i, effect);
        int initial = logic_sound_sample(voices, 100);
        if (initial) fprintf(stderr, "Effect %u starts at %d\n", effect, initial);
        assert(initial == 0);
        bool audible = false;
        keypad_limiter_t limiter={65536};
        for (unsigned i = 0; i < 125000; ++i) { int sample = logic_limit_sample(&limiter,logic_sound_sample(voices, 100)); assert(sample >= -28000 && sample <= 28000); audible |= sample != 0; }
        assert(audible == (effect != SOUND_OFF && effect != SOUND_CUSTOM)); assert(logic_sound_sample(voices, 100) == 0);
        logic_voice_start(&voices[0], 0, effect); for (unsigned i = 0; i < 1000; ++i) assert(logic_sound_sample(voices, 0) == 0);
    }
    // Piano ID 2 must remain compatible with saved v16 profiles.
    assert(SOUND_PIANO==2);
    for (int k=0;k<4;k++) {
        keypad_voice_t short_note[4]={0}, held[4]={0};
        logic_voice_strike(&short_note[k],k,SOUND_PIANO);
        logic_voice_strike(&held[k],k,SOUND_PIANO);
        int late=0;
        for (int i=0;i<124800;i++) {
            if(i>=1200 && i%128==0)logic_voice_release(&short_note[k]);
            int a=logic_sound_sample(short_note,100), b=logic_sound_sample(held,100);
            if(i<3600)assert(a==b);
            if(i>=18960)assert(a==0);
            if(i>=24000 && i<48000 && abs(b)>100)late++;
            if(i==124799)assert(b==0);
        }
        assert(late>500 && held[k].length==124800);
        // A new hammer strike starts at the previous note's next sample.
        for(int offset=480;offset<=24000;offset+=1397){
            keypad_voice_t test[4]={0},reference[4]={0};
            logic_voice_strike(&test[k],k,SOUND_PIANO);
            for(int n=0;n<offset;n++){
                if(n==3000 && offset<17000)logic_voice_release(&test[k]);
                logic_sound_sample(test,100);
            }
            reference[k]=test[k];
            logic_voice_strike(&test[k],k,SOUND_PIANO);
            assert(abs(logic_sound_sample(test,100)-logic_sound_sample(reference,100))<=1);
            assert(logic_sound_sample(test,0)==0);
        }
    }
    int total=0,peak[5]={0},max_jump=0,sync_peak=0;
    // All subsets, both orders, up to 40 ms between strikes.
    for(int mask=1;mask<=15;mask++)for(int lag=0;lag<=1920;lag+=128)
    for(int rev=0;rev<=(lag?1:0);rev++){
        keypad_voice_t v[4]={0}; int n=0,prev=0;
        for(int i=0;i<48000;i++){
            for(int j=0;j<4;j++){
                int k=rev?3-j:j;
                if((mask&(1<<k)) && !v[k].length && i==n*lag){logic_voice_strike(&v[k],k,SOUND_PIANO);n++;}
                if(i==14000+3100*k)logic_voice_release(&v[k]);
            }
            int x=logic_sound_sample(v,100);
            if(abs(x)>peak[n])peak[n]=abs(x);
            if(n==2 && !lag && abs(x)>sync_peak)sync_peak=abs(x);
            if(abs(x-prev)>max_jump)max_jump=abs(x-prev);
            assert(abs(x)<20000);prev=x;
        }
        assert(prev==0);total++;
    }
    assert(total==465 && sync_peak<16000 && max_jump<5600);
    for(int n=1;n<=4;n++)assert(peak[n]>6000);
    printf("Piano: %d mixes, peaks %d/%d/%d/%d, sync pair %d, largest step %d\n",total,peak[1],peak[2],peak[3],peak[4],sync_peak,max_jump);
    keypad_limiter_t limiter={65536};
    assert(logic_limit_sample(&limiter,12000)==12000); // Quiet signals retain their amplitude.
    assert(logic_limit_sample(&limiter,120000)>27990); // Four full-scale voices stay bounded.
    assert(limiter.gain<65536);
    uint32_t reduced=limiter.gain;
    for(unsigned i=0;i<1000;++i) {
        int sample=logic_limit_sample(&limiter,i%2?-131072:131068);
        assert(sample>=-28000 && sample<=28000);
    }
    uint32_t before=limiter.gain;logic_limit_sample(&limiter,12000);
    assert(limiter.gain>before && limiter.gain-before<30); // No abrupt gain jump when voices end.
    for(unsigned i=0;i<48000;++i)logic_limit_sample(&limiter,0);
    assert(limiter.gain==65536);assert(logic_limit_sample(&limiter,12000)==12000);
    (void)reduced;
    uint8_t rgb[4][3]; uint64_t pulses[4] = {100,0,0,0}; logic_defaults(&c);
    c.led_mode = LED_OFF; logic_led_frame(&c, 150, pulses, 15, 1, rgb); for (unsigned i = 0; i < sizeof(rgb); ++i) assert(((uint8_t *)rgb)[i] == 0);
    c.led_mode = LED_SOLID; logic_led_frame(&c, 150, pulses, 0, 0, rgb); for (unsigned i = 0; i < 4; ++i) assert(!memcmp(rgb[i], c.color, 3));
    c.led_mode = LED_RIPPLE; logic_led_frame(&c, 150, pulses, 8, 0, rgb); assert(!memcmp(rgb[3], c.color, 3));
    puts("PASS: HID chords/duplicate usages/release, config ranges, mic saturation, 16kHz WAV, CRC, SFX bounds/endpoints/mute, LED modes");
    return 0;
}
