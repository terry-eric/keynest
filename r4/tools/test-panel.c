#include "../firmware/keyboard/main/panel.h"
#include <stdarg.h>
#include <assert.h>
static int count;
static char output[32][112];
static void capture(const char *fmt,...) {
    assert(count < 32);
    va_list a;
    va_start(a,fmt);
    int n = vsnprintf(output[count++],112,fmt,a);
    va_end(a);
    assert(n>0 && n<109);
}
static bool sent(const char *text) {
    for (int i=0;i<count;i++) if (strstr(output[i],text)) return true;
    return false;
}
static void draw(const panel_view_t *v, const panel_view_t *old) { count=0; panel_draw(capture,v,old); }
static void bytes(const char *name, const uint8_t *data) {
    printf("\"%s\":[%u,%u,%u,%u],",name,data[0],data[1],data[2],data[3]);
}
// One line per full repaint, for comparison with the hosted preview.
static void dump(const panel_view_t *v) {
    const panel_style_t *s=&v->style;
    draw(v,NULL);
    printf("{\"view\":{\"profile\":%u,\"usb\":%s,\"sd\":%s,\"dirty\":%s,\"rec\":%u,\"volume\":%u,\"brightness\":%u,\"keys\":%u,\"macro\":%u,\"mic\":%u,",
        v->profile,v->usb?"true":"false",v->sd?"true":"false",v->dirty?"true":"false",v->rec,v->volume,v->brightness,v->keys,v->macro,v->mic);
    bytes("code",v->code); bytes("mod",v->mod); bytes("source",v->source); bytes("level",v->level);
    printf("\"style\":{\"layout\":%u,\"theme\":%u,\"dim\":%u,\"show\":%u,\"names\":[\"%s\",\"%s\",\"%s\",\"%s\"],\"note\":\"%s\"}},\"commands\":[",
        s->layout,s->theme,s->dim,s->show,s->names[0],s->names[1],s->names[2],s->names[3],s->note);
    for (int i=0;i<count;i++) {
        printf("%s\"",i?",":"");
        for (const char *c=output[i];*c;c++) { if (*c=='"') putchar('\\'); putchar(*c); }
        putchar('"');
    }
    puts("]}");
}
static void dump_all(void) {
    static const uint8_t codes[][4]={{104,115,58,69},{0,4,29,40},{0,6,0,115},{57,103,116,70}};
    for (unsigned n=0;n<720;n++) {
        panel_view_t v={.volume=n*7%101,.brightness=n*13%256,.rec=n%5,.usb=n&1,.sd=n&2,.dirty=n&4,
            .profile=n%3,.keys=n%16,.macro=n/16%16,.mic=n%3};
        panel_defaults(&v.style,v.profile);
        v.style.layout=n%4; v.style.theme=n%5; v.style.dim=10+n%91; v.style.show=n/4%8;
        memcpy(v.code,codes[n/4%4],4);
        if (n%6==1) v.mod[1]=1;
        if (n%7==1) { strcpy(v.style.names[0],"COPY"); strcpy(v.style.names[3],"A, 100%"); }
        if (n%8>3) strcpy(v.style.note,"BACK AT 14:00");
        for (unsigned i=0;i<4;i++) { v.source[i]=(n+i)%6; v.level[i]=(n*3+i*29)%101; }
        dump(&v);
    }
}
int main(int argc, char **argv){
    if (argc>1 && !strcmp(argv[1],"--dump")) { dump_all(); return 0; }
    panel_view_t v={.code={104,105,106,107},.brightness=64,.usb=true};
    panel_defaults(&v.style,0);
    draw(&v,NULL);
    assert(count==18 && sent("dim=100") && sent("F13") && sent("F16") && sent("RGB 25%"));
    panel_view_t old=v;
    draw(&v,&old); assert(!count);
    v.keys=5;
    draw(&v,&old); assert(count==2 && sent("fill 244,182,106,12,30681"));
    old=v;
    v.macro=8; v.dirty=true; v.sd=true;
    draw(&v,&old);
    assert(count==4 && sent("SD ON") && sent("MACRO") && sent("UNSAVED"));
    old=v;
    v.rec=2; v.keys=0;
    draw(&v,&old);
    assert(count==3 && sent("REC"));
    old=v;v.profile=1;draw(&v,&old);assert(sent("MEETING"));
    old=v;v.profile=2;draw(&v,&old);assert(sent("MEDIA"));
    // A custom name replaces the automatic label and any style change repaints the page.
    old=v; strcpy(v.style.names[3],"CHROME"); draw(&v,&old);
    assert(sent("cls 2180") && sent("CHROME") && !sent("MACRO"));
    // Microphone: only the changed state is sent.
    v.style.layout=PANEL_MIC; draw(&v,NULL); assert(sent("MIC IDLE") && !sent("CHROME"));
    old=v; v.mic=PANEL_MIC_ON; draw(&v,&old); assert(count==1 && sent("2180,30681,1,1,1,\"MIC ON\""));
    old=v; v.mic=PANEL_MIC_MUTED; draw(&v,&old); assert(count==1 && sent("65535,49511,1,1,1,\"MIC MUTED\""));
    // Mixer: full, partial and empty bars always cover all 82 pixels.
    v.style.layout=PANEL_MIX; v.source[0]=2; v.source[1]=9; v.level[0]=100; v.level[1]=50; v.level[2]=0; v.level[3]=200;
    draw(&v,NULL);
    assert(sent("PIANO") && sent("fill 28,166,82,8,30681") && sent("fill 142,166,41,8,30681") && sent("fill 183,166,41,8,12976"));
    assert(sent("fill 256,166,82,8,12976") && sent("fill 370,166,82,8,30681") && !sent(",0,8,"));
    old=v; v.level[1]=51; draw(&v,&old); assert(count==3 && sent("51%"));
    // A key that turns something up or down shows the new value for a moment, then the row returns.
    panel_defaults(&v.style,0); v.hint=0; v.mic_gain=2; draw(&v,NULL); old=v;
    v.hint=1; v.volume=60; draw(&v,&old); assert(count==1 && sent("\"VOLUME  60%\"") && sent(",30681,6472,"));
    old=v; draw(&v,&old); assert(!count); v.volume=70; draw(&v,&old); assert(count==1 && sent("70%"));
    old=v; v.hint=2; v.brightness=179; draw(&v,&old); assert(count==1 && sent("\"LIGHT  70%\"")); old=v; v.hint=3; v.mic_gain=16; draw(&v,&old); assert(count==1 && sent("\"MIC GAIN  16 / 16\""));
    old=v; v.hint=0; draw(&v,&old); assert(count==1 && sent("VOL 70   RGB 70%"));
    v.style.show=0; draw(&v,NULL); old=v; v.hint=1; draw(&v,&old); assert(count==1 && sent("VOLUME")); old=v; v.hint=0; draw(&v,&old); assert(count==1 && sent("fill 16,210,448,48,2180")); old=v; draw(&v,&old); assert(!count);
    // Note board and hidden rows.
    v.style.layout=PANEL_NOTE; v.style.show=0; draw(&v,NULL); assert(count==3 && sent("\"KEYNEST\""));
    strcpy(v.style.note,"BACK AT 14:00"); old=v; v.keys=15; v.volume=99; v.usb=false; draw(&v,&old); assert(!count);
    draw(&v,NULL); assert(count==3 && sent("BACK AT 14:00"));
    // Stored bytes are validated before use.
    panel_style_t s;
    for (unsigned i=0;i<3;i++) { panel_defaults(&s,i); assert(panel_style_valid(&s) && s.layout==i); }
#define REJECT(change) do { panel_defaults(&s,0); change; assert(!panel_style_valid(&s)); } while (0)
    REJECT(s.schema=2); REJECT(s.layout=4); REJECT(s.theme=5); REJECT(s.dim=9); REJECT(s.dim=101); REJECT(s.show=8);
    REJECT(memset(s.names[2],'A',sizeof s.names[2])); REJECT(memset(s.note,'A',sizeof s.note));
    REJECT(s.names[0][0]='"'); REJECT(s.note[0]='\\'); REJECT(s.note[0]=(char)0xe4); REJECT(s.note[0]='\n');
    // Longest accepted text still fits one command.
    panel_defaults(&s,0); memset(s.names[0],'W',PANEL_NAME); memset(s.note,'W',PANEL_NOTE_MAX); assert(panel_style_valid(&s));
    v.style=s; draw(&v,NULL); v.style.layout=PANEL_NOTE; draw(&v,NULL); assert(sent("WWWWWWWWWWWWWWWW"));
    puts("PASS: page frames, labels, names, mic, mixer, note, hidden rows, partial updates and stored style checks");
    return 0;
}
