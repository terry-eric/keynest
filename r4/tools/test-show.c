// Runs every program of show.c with fixed input. With a folder argument it prints one line per
// frame for tools/test-show.cjs, which repeats the same frames in the website preview.
#include "show_days.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "show_glyphs.h"

static uint32_t hash;
static unsigned commands;
static unsigned long total;
static uint16_t grid[2*SHOW_CELLS];
static uint8_t *clip[SHOW_SLOTS];
static show_media_t clips[SHOW_SLOTS];
static bool broken;
static void take(void *to,const char *line) {
    assert(to==&hash && strlen(line)<100); // display.c adds three end bytes to a 112 byte buffer.
    int x,y,w,h,used=0;
    unsigned c,ink;
    if (!strncmp(line,"cls ",4)) assert(sscanf(line,"cls %u%n",&c,&used)==1 && c<65536);
    else if (!strncmp(line,"fill ",5)) assert(sscanf(line,"fill %d,%d,%d,%d,%u%n",&x,&y,&w,&h,&c,&used)==5 && x>=0 && y>=0 && w>0 && h>0 && x+w<=480 && y+h<=272 && c<65536);
    else if (!strncmp(line,"cirs ",5)) assert(sscanf(line,"cirs %d,%d,%d,%u%n",&x,&y,&w,&c,&used)==4 && w>0 && x>=w && y>=w && x+w<=480 && y+w<=272 && c<65536);
    else {
        int align,mode;
        assert(sscanf(line,"xstr %d,%d,%d,%d,0,%u,%u,%d,1,%d,\"%n",&x,&y,&w,&h,&ink,&c,&align,&mode,&used)==8);
        assert(used && x>=0 && y>=0 && w>0 && h>0 && x+w<=480 && y+h<=272 && ink<65536 && c<65536 && align<3 && mode==1);
        const char *end=strchr(line+used,'"');
        assert(end && !end[1]);
        for (const char *p=line+used;p<end;++p) assert(*p>=32 && *p<127 && *p!='\\');
        used=strlen(line);
    }
    assert(used==(int)strlen(line));
    for (;*line;++line) hash=(hash^(uint8_t)*line)*16777619u;
    hash=(hash^10)*16777619u;
    ++commands; ++total;
}
static unsigned sounds;
static void note(const char *line) { for (;*line;++line) hash=(hash^(uint8_t)*line)*16777619u; hash=(hash^10)*16777619u; ++sounds; }
static void sound(void *to,unsigned id,int shift) { char line[32]; assert(to==&hash && id<SHOW_SOUNDS && shift>-24 && shift<24); snprintf(line,sizeof(line),"sound %u,%d",id,shift); note(line); }
static void track(void *to,unsigned slot,bool repeat) { char line[32]; assert(to==&hash && slot<=SHOW_SLOTS); snprintf(line,sizeof(line),"track %u,%d",slot,repeat); note(line); }
static bool media(unsigned slot,show_media_t *out) { if (!clip[slot]) return false; *out=clips[slot]; return true; }
static bool read_clip(unsigned slot,uint32_t at,void *out,size_t n) {
    assert(at+n<=clips[slot].bytes);
    if (broken) return false;
    memcpy(out,clip[slot]+at,n);
    return true;
}
static void load(const char *folder) { // Header: w, h, ms, frames. Then the lists.
    for (int i=0;i<SHOW_FILES;++i) {
        char path[300];
        snprintf(path,sizeof(path),"%s/clip%d.bin",folder,i);
        FILE *f=fopen(path,"rb");
        if (!f) continue;
        uint8_t head[8];
        assert(fread(head,1,8,f)==8);
        clips[i].w=head[0]; clips[i].h=head[1]; clips[i].ms=head[2]|head[3]<<8; clips[i].frames=head[4]|head[5]<<8;
        clip[i]=malloc(1u<<20);
        clips[i].bytes=fread(clip[i],1,1u<<20,f);
        fclose(f);
    }
    clip[SHOW_FILES+6]=clip[0]; clips[SHOW_FILES+6]=clips[0]; // The clip of a day, which never appears in the mix of programs.
}
static uint8_t canvas[SCENE_CANVAS+16];
static show_host_t host={.send=take,.to=&hash,.media=media,.read=read_clip,.grid=grid};
int main(int argc,char **argv) {
    static show_t s;
    static const int budgets[3]={4,42,341};
    if (argc>1) load(argv[1]);
    for (int i=0;i<SHOW_WORDS;++i) host.words[i]=show_words[i];
    assert(sizeof(show_t)<4096);
    for (unsigned id=1;id<=SHOW_CHOICES+6;++id) for (int b=0;b<3;++b) for (unsigned pass=0;pass<(id<=DAY_COUNT?3:2);++pass) {
        uint32_t now=5000+id*977, when[4]={0}, keys_at=now, noise=id*31+b*7+pass+1, last=0;
        host.local=pass?1798157998u+id:0; // Crosses midnight and the new year.
        // The second pass looks and sounds like a holiday.
        host.theme=pass?show_day_theme(DAY_OWN+id%(DAY_COUNT-DAY_OWN)):NULL; host.tune=pass && b?SHOW_TUNE_FIRST+id%7:0;
        // It also has no memory for painted scenes. The third pass shows the scene of each holiday.
        static uint8_t stripes[SHOW_WORD_BYTES];
        static show_days_t days;
        const unsigned day=id-1;
        show_days_defaults(&days);
        for (unsigned i=0;i<sizeof(stripes);++i) stripes[i]=i%5?0x5a:0xff;
        const unsigned program=pass==2?days.show[day]:id;
        const show_text_t *greeting=pass==2?show_day_greeting(day):NULL;
        host.canvas=pass==1?NULL:canvas; host.scene=pass==2?show_day_scene(day,program):0;
        host.words[0]=greeting?*greeting:pass==2 && b==1?(show_text_t){220,24,stripes}:pass==2 && b==2?(show_text_t){0,0,NULL}:show_words[0];
        if (pass==2) { assert(host.scene && !show_day_scene(day,SHOW_JACKPOT)); host.theme=show_day_theme(day); }
        memset(canvas+SCENE_CANVAS,0xa5,16);
        host.sound=b==2?NULL:sound; host.track=b==2?NULL:track;
        hash=2166136261u; sounds=0;
        show_start(&s,&host,program,now,id*1000u+b*10+pass);
        if (argc>1) printf("%u %d %u start %lu\n",id,budgets[b],pass,(unsigned long)hash);
        unsigned drawn=0;
        for (int frame=0;frame<1100;++frame) {
            unsigned keys=0;
            noise^=noise<<13; noise^=noise>>17; noise^=noise<<5;
            if (pass && now-keys_at>250 && noise%5==0) {
                keys=(noise>>8)&15; keys_at=now;
                for (int k=0;k<4;++k) when[k]=now-(noise>>(12+k*4))%33;
            }
            if (pass) host.local=1798157998u+id+(now-5000)/1000;
            hash=2166136261u; commands=0; sounds=0;
            show_frame(&s,now,budgets[b],keys,when);
            if (argc>1) printf("%u %d %u %d %lu %u %u\n",id,budgets[b],pass,frame,(unsigned long)hash,commands,sounds);
            drawn+=commands; last=now;
            now+=33+(noise>>4)%9;
        }
        (void)last;
        assert(drawn);
        for (int i=0;i<16;++i) assert(canvas[SCENE_CANVAS+i]==0xa5);
    }
    host.scene=0; host.words[0]=show_words[0];
    // Damaged or missing clips say so and leave nothing else on the screen.
    static uint8_t bad[]={1,0,0xff,0xff,9,1,0};
    clip[0]=bad; clips[0]=(show_media_t){60,34,100,1,sizeof(bad)};
    const uint32_t none[4]={0};
    show_start(&s,&host,SHOW_MEDIA,0,1); commands=0;
    for (int i=0;i<50;++i) show_frame(&s,i*33,50,0,none);
    assert(commands==2);
    clips[0].bytes=1; show_start(&s,&host,SHOW_MEDIA,0,1); commands=0; show_frame(&s,0,50,0,none); assert(commands==2);
    clips[0].bytes=sizeof(bad); broken=true; show_start(&s,&host,SHOW_MEDIA,0,1); commands=0; show_frame(&s,0,50,0,none); assert(commands==2);
    host.grid=NULL; show_start(&s,&host,SHOW_MEDIA,0,1); commands=0; show_frame(&s,0,50,0,none); assert(commands==2);
    fprintf(stderr,"PASS: %u programs, %lu commands inside 480x272\n",SHOW_CHOICES+6,total);
    return 0;
}
