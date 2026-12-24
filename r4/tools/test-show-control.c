// Which program plays, which keys reach the computer, and the saved settings.
#include "show_json.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static show_control_t c;
static show_prefs_t p;
static uint32_t now;
static uint8_t last;
static bool online=true, button;
static uint8_t step(uint8_t down,unsigned ms) { // Runs 5 ms ticks and returns the final result.
    uint8_t sent=0;
    for (unsigned i=0;i<ms;i+=5) {
        show_input_t in={now,down,(uint8_t)(down&~last),online,button};
        last=down; sent=show_control_tick(&c,&p,&in); now+=5;
    }
    return sent;
}
static void click(unsigned ms) { button=true; step(0,ms); button=false; step(0,10); }
static void reset(void) { memset(&c,0,sizeof(c)); show_prefs_defaults(&p); now=0; last=0; online=true; button=false; step(0,3000); }
static bool parse(const char *text,show_prefs_t *out,uint8_t *profile) { cJSON *j=cJSON_Parse(text); assert(j); bool ok=show_prefs_parse(j,out,profile); cJSON_Delete(j); return ok; }
int main(void) {
    reset();
    assert(show_prefs_valid(&p) && step(5,50)==5 && step(0,50)==0 && !c.playing); // No program: keys are untouched.
    // A key can start a celebration and still send its shortcut.
    p.keys[1]=SHOW_FIREWORKS;
    assert(step(2,50)==2 && c.playing==SHOW_FIREWORKS && c.origin==SHOW_BY_KEY);
    uint8_t serial=c.serial;
    step(0,5000); step(2,10); step(0,5000); assert(c.playing && c.serial==serial); // Pressed again: longer, without a restart.
    step(0,4000); assert(!c.playing && c.serial!=serial);
    // A key that opens a game sends nothing, and shortcuts pause until the game ends.
    p.keys[2]=SHOW_SNAKE;
    assert(step(4,50)==0 && c.playing==SHOW_SNAKE && step(0,50)==0);
    assert(step(1,50)==0 && step(9,1000)==0 && c.playing && step(0,50)==0);
    assert(step(9,SHOW_QUIT_MS+10)==0 && !c.playing && step(9,500)==0 && step(8,50)==0 && step(0,50)==0); // Silent until released.
    assert(step(1,50)==1); step(0,50);
    // Games stop by themselves, and at once when the screen disappears.
    show_control_play(&c,SHOW_RHYTHM,0,SHOW_BY_WEB,now); step(0,44000); assert(c.playing); assert(step(1,20)==0); step(0,44000); assert(c.playing); step(0,2000); assert(!c.playing);
    show_control_play(&c,SHOW_WHACK,0,SHOW_BY_WEB,now); assert(step(1,50)==0); online=false; assert(step(1,10)==0 && !c.playing); step(0,10); assert(step(1,10)==1); step(0,10);
    p.keys[0]=SHOW_DUEL; assert(step(1,10)==1 && !c.playing); step(0,10); online=true; p.keys[0]=0;
    // Programs that only react keep the shortcuts.
    show_control_play(&c,SHOW_PET,0,SHOW_BY_WEB,now); assert(step(8,50)==8 && c.playing==SHOW_PET); step(0,100000); assert(c.playing==SHOW_PET);
    show_control_play(&c,SHOW_STOP,0,SHOW_BY_WEB,now); assert(!c.playing);
    // Idle: starts once, stops with the first key, and that key still works.
    p.idle=SHOW_CLOCK; p.minutes=1; step(0,59000); assert(!c.playing); step(0,2000); assert(c.playing==SHOW_CLOCK && c.origin==SHOW_BY_IDLE);
    serial=c.serial; step(0,200000); assert(c.serial==serial);
    assert(step(1,50)==1 && !c.playing); step(0,50); step(2,50); assert(c.playing==SHOW_FIREWORKS); step(0,50);
    step(0,8100); assert(!c.playing); step(0,59000); assert(!c.playing); step(0,2000); assert(c.playing==SHOW_CLOCK);
    online=false; step(0,10); assert(!c.playing); step(0,200000); assert(!c.playing); online=true; p.idle=0; step(0,10);
    // SW2: a short press toggles, a long one is left for the profile switch.
    click(100); assert(c.playing==SHOW_SHUFFLE && c.origin==SHOW_BY_BUTTON); click(100); assert(!c.playing);
    click(900); assert(!c.playing); click(10); assert(!c.playing);
    p.button=0; click(100); assert(!c.playing); show_control_play(&c,SHOW_EYES,0,SHOW_BY_WEB,now); click(100); assert(!c.playing);
    memset(&c,0,sizeof(c)); p.button=SHOW_SHUFFLE; now=0; button=true; step(0,500); button=false; step(0,1000); assert(!c.playing); // Held at startup.
    // The clock may wrap after 49 days.
    memset(&c,0,sizeof(c)); now=0xffffffffu-2000; c.quiet=now; step(0,10); show_control_play(&c,SHOW_BOUNCE,4,SHOW_BY_KEY,now); step(0,3900); assert(c.playing); step(0,200); assert(!c.playing);

    // Settings.
    show_prefs_t q; uint8_t profile;
    p=(show_prefs_t){1,{0,SHOW_FIREWORKS,SHOW_SNAKE,SHOW_MEDIA+3},SHOW_CLOCK,15,30,SHOW_SHUFFLE};
    cJSON *j=cJSON_CreateObject(); show_prefs_json(j,&p,2);
    assert(show_prefs_parse(j,&q,&profile) && profile==2 && !memcmp(&p,&q,sizeof(p)));
    cJSON_Delete(j);
    const char *good="{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":5,\"seconds\":8,\"button\":17}";
    assert(parse(good,&q,&profile));
    static const char *const bad[]={"{}","[]","{\"profile\":3,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":5,\"seconds\":8,\"button\":17}",
        "{\"profile\":0,\"keys\":[0,1,2],\"idle\":14,\"minutes\":5,\"seconds\":8,\"button\":17}","{\"profile\":0,\"keys\":[0,1,2,22],\"idle\":14,\"minutes\":5,\"seconds\":8,\"button\":17}",
        "{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":12,\"minutes\":5,\"seconds\":8,\"button\":17}","{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":16,\"minutes\":5,\"seconds\":8,\"button\":17}",
        "{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":0,\"seconds\":8,\"button\":17}","{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":121,\"seconds\":8,\"button\":17}",
        "{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":5,\"seconds\":1,\"button\":17}","{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":5,\"seconds\":8.5,\"button\":17}",
        "{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":5,\"seconds\":8,\"button\":\"17\"}","{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":5,\"seconds\":8,\"seconds\":8}",
        "{\"profile\":0,\"keys\":[0,1,2,3],\"idle\":14,\"minutes\":5,\"seconds\":8,\"button\":17,\"x\":1}"};
    for (unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i) assert(!parse(bad[i],&q,&profile));
    puts("PASS: key, idle, SW2 and website control; shortcuts pause only in games; settings");
    return 0;
}
