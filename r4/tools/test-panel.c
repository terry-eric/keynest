#include "../firmware/keyboard/main/panel.h"
#include <stdarg.h>
#include <assert.h>
static int count;
static char output[24][112];
static void capture(const char *fmt,...) {
    assert(count < 24);
    va_list a;
    va_start(a,fmt);
    int n = vsnprintf(output[count++],112,fmt,a);
    va_end(a);
    assert(n>0 && n<109);
}
int main(void){
    panel_decoder_t p={0};
    uint8_t frames[]={0x01,255,255,255,0x66,0,255,1,0x66,1,255,255,255,0x66,0,255,255,255};
    for (unsigned i=0;i<sizeof frames;i++) {
        bool full=panel_byte(&p,frames[i]);
        assert(full==(i==12 || i==17));
        if (full) assert(p.page==(i==12));
    }
    panel_view_t v={.code={104,105,106,107},.brightness=64,.usb=true};
    panel_draw(capture,&v,NULL);
    assert(count==17 && strstr(output[5],"F13") && strstr(output[14],"F16") && strstr(output[16],"25%"));
    panel_view_t old=v;
    count=0;
    panel_draw(capture,&v,&old); assert(!count);
    v.keys=5;
    panel_draw(capture,&v,&old); assert(count==2 && strstr(output[1],"fill 244,182,106,12,30681"));
    count=0; old=v;
    v.macro=8; v.dirty=true; v.sd=true;
    panel_draw(capture,&v,&old);
    assert(count==4 && strstr(output[0],"SD ON") && strstr(output[2],"MACRO") && strstr(output[3],"UNSAVED"));
    count=0; old=v;
    v.rec=2; v.keys=0;
    panel_draw(capture,&v,&old);
    assert(count==3 && strstr(output[2],"REC"));
    count=0; old=v;v.profile=1;panel_draw(capture,&v,&old);assert(strstr(output[0],"MEETING"));
    count=0; old=v;v.profile=2;panel_draw(capture,&v,&old);assert(strstr(output[0],"MEDIA"));
    puts("PASS: page frames, wrong page, F13-F16, idle, chord, release, macro, SD, save, recording");
    return 0;
}
