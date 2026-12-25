// Writes the samples of every sound and of a clip for tools/test-show.cjs: <clip sound> <output>.
#include "show_sound.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int32_t mix[1600000];
static uint8_t ring[SHOW_TRACK_RING], bytes[1u<<20];
int main(int argc,char **argv) {
    assert(argc==3);
    FILE *in=fopen(argv[1],"rb"), *out=fopen(argv[2],"wb");
    assert(in && out);
    static const int ticks[]={1060,958,1424,960,1280,1512,640}; // Length of the melodies in 10 ms, as in show_sounds.h.
    for (unsigned id=0;id<SHOW_SOUNDS;++id) {
        static show_mixer_t m;
        const size_t count=id<SHOW_TUNE_FIRST?72000:ticks[id-SHOW_TUNE_FIRST]*480+48000;
        show_sound_start(&m,SHOW_FX_STOP,0);
        memset(mix,0,sizeof(mix));
        assert(count<=sizeof(mix)/sizeof(mix[0]));
        show_sound_start(&m,id,id%5-2);
        for (size_t at=0;at<count;) { // Blocks like the audio task, cut where the second sound starts.
            size_t n=at<4801 && at+128>4801?4801-at:128;
            if (at==4801) show_sound_start(&m,1+id%9,3);
            if (n>count-at) n=count-at;
            show_sound_render(&m,mix+at,n,100);
            at+=n;
        }
        assert(fwrite(mix,4,count,out)==count);
        show_sound_start(&m,SHOW_SOUNDS,0); // Unknown sounds do nothing.
    }
    // The clip arrives in pieces through the ring, and a new clip replaces what is left of an old one.
    static show_track_t t;
    int32_t silent[64]={0};
    show_track_render(&t,silent,64,100);
    assert(!show_track_room(&t) && !silent[63]);
    t.ring=ring; t.head=t.tail=t.start=0xffffff00u; // The counters may wrap.
    const size_t size=fread(bytes,1,sizeof(bytes),in), count=size/256*505*4+4000;
    assert(size && size%256==0 && show_track_room(&t)==SHOW_TRACK_RING);
    show_track_write(&t,bytes+700,900); show_track_render(&t,silent,64,0); // Leaves the decoder in the middle of a block.
    show_track_begin(&t);
    size_t sent=0;
    memset(mix,0,sizeof(mix));
    t.from=t.to=0; t.phase=0;
    for (size_t at=0;at<count;at+=128) {
        while (sent<size && show_track_room(&t)>=256) { show_track_write(&t,bytes+sent,256); sent+=256; }
        show_track_render(&t,mix+at,count-at<128?count-at:128,60);
    }
    assert(sent==size && show_track_room(&t)==SHOW_TRACK_RING && fwrite(mix,4,count,out)==count);
    fclose(in); fclose(out);
    return 0;
}
