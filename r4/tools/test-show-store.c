// The real show_store.c on simulated NOR flash, including lost power at every step.
#include "../firmware/keyboard/main/show_store.c"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c); exit(1); } } while (0)
static uint8_t nor[SIZE], copy[SIZE], data[SHOW_CLIP_MAX];
static esp_partition_t fake={SIZE};
static int fuse=-1; // Flash changes until power is lost.
static bool present=true;
static int64_t clock_us=1000000;
int64_t esp_timer_get_time(void) { return clock_us; }
esp_err_t esp_partition_register_external(void *chip,size_t at,size_t size,const char *label,int type,int subtype,const esp_partition_t **out) {
    CHECK(!chip && at==0x390000 && at+size==0x7a8000 && !strcmp(label,"show") && type==1 && subtype==0x42);
    if (!present) return ESP_FAIL;
    *out=&fake;
    return ESP_OK;
}
esp_err_t esp_partition_read(const esp_partition_t *p,size_t at,void *out,size_t n) { CHECK(p==&fake); if (at+n>SIZE) return ESP_FAIL; memcpy(out,nor+at,n); return ESP_OK; }
esp_err_t esp_partition_erase_range(const esp_partition_t *p,size_t at,size_t n) {
    CHECK(p==&fake && !(at%4096) && !(n%4096) && at+n<=SIZE);
    if (!fuse) return ESP_FAIL;
    if (fuse>0 && !--fuse) n/=2; // Power fails half way.
    memset(nor+at,255,n);
    return fuse?ESP_OK:ESP_FAIL;
}
esp_err_t esp_partition_write(const esp_partition_t *p,size_t at,const void *in,size_t n) {
    CHECK(p==&fake && at+n<=SIZE);
    if (!fuse) return ESP_FAIL;
    if (fuse>0 && !--fuse) n/=2;
    for (size_t i=0;i<n;++i) nor[at+i]&=((const uint8_t*)in)[i]; // NOR only clears bits.
    return fuse?ESP_OK:ESP_FAIL;
}
static void reboot(void) {
    fuse=-1; flash=NULL; mutex=operation=0;
    memset(clips,0,sizeof(clips)); memset(places,0,sizeof(places)); memset(holder,0,sizeof(holder)); memset(words,0,sizeof(words)); memset(page,0,sizeof(page)); memset(&pending,0,sizeof(pending)); memset(finished,0,sizeof(finished));
    CHECK((show_store_init()==ESP_OK)==present);
}
static const char owner[]="0123456789abcdef", other[]="fedcba9876543210";
static uint32_t audio; // Part of the next upload.
static esp_err_t upload(const char *who,unsigned slot,uint32_t bytes,const char *name) {
    show_media_t m={60,34,100,3,bytes-audio,audio};
    esp_err_t err=show_store_begin(who,slot,&m,logic_crc32(0,data,bytes),name);
    for (uint32_t at=0;err==ESP_OK && at<bytes;at+=1024) {
        size_t n=bytes-at<1024?bytes-at:1024;
        err=show_store_chunk(who,at,data+at,n,logic_crc32(0,data+at,n));
        if (err==ESP_OK && at%5120==0) CHECK(show_store_chunk(who,at,data+at,n,logic_crc32(0,data+at,n))==ESP_OK); // Repeated answer.
    }
    if (err==ESP_OK) err=show_store_commit(who);
    return err;
}
static bool same(unsigned slot,uint32_t bytes) { // The whole clip, read in pieces that cross the borders of its blocks.
    static uint8_t part[3000];
    for (uint32_t at=0;at<bytes;at+=sizeof(part)) {
        const size_t n=bytes-at<sizeof(part)?bytes-at:sizeof(part);
        if (!show_store_read(slot,at,part,n) || memcmp(part,data+at,n)) return false;
    }
    return true;
}
#define OLD_MAX 0xff000U // The largest clip of firmware before v24.
static void older(unsigned slot,uint32_t bytes,uint32_t sound,const char *name) { // What firmware before v24 left behind.
    old_header_t h;
    memset(&h,0,sizeof(h));
    h.info=(clip_info_t){MAGIC,1|sound/256<<8,bytes-sound,logic_crc32(0,data,bytes),3,100,60,34,""};
    strcpy(h.info.name,name); h.check=logic_crc32(0,&h,offsetof(old_header_t,check));
    uint8_t *at=nor+WORDS+slot*0x100000;
    memset(at,255,0x1000); memcpy(at,&h,sizeof(h)); memcpy(at+0x1000,data,bytes);
}
static void shared(void) {
    show_clip_t c; show_media_t m={60,34,100,3,OLD_MAX}; uint8_t back[256];
    // Clips of older firmware stay where they are, and give their blocks back when they go.
    memset(nor,255,sizeof(nor)); older(0,OLD_MAX,0,"zero"); older(3,70000,2560,"three"); reboot();
    CHECK(show_store_clip(0,&c) && !strcmp(c.name,"zero") && same(0,OLD_MAX) && show_store_clip(3,&c) && c.media.audio==2560 && show_store_audio(3,2304,back,256) && !memcmp(back,data+69744,256));
    CHECK(show_store_room()==(64-16-2)*SHOW_BLOCK && upload(owner,3,5000,"new")==ESP_OK && show_store_room()==(64-16-1)*SHOW_BLOCK); reboot();
    CHECK(show_store_clip(3,&c) && !strcmp(c.name,"new") && same(3,5000) && same(0,OLD_MAX) && show_store_erase(0)==ESP_OK); reboot(); CHECK(!show_store_clip(0,&c) && show_store_room()==63*SHOW_BLOCK);
    // Every slot at once, then holes of one block: a large clip is spread over them.
    CHECK(show_store_erase(3)==ESP_OK);
    for (unsigned i=0;i<SHOW_SLOTS;++i) CHECK(upload(owner,i,i%2?100000+i:3000+i,"small")==ESP_OK);
    reboot(); for (unsigned i=0;i<SHOW_SLOTS;++i) CHECK(show_store_clip(i,&c) && same(i,i%2?100000+i:3000+i));
    CHECK(show_store_room()==(64-12-22)*SHOW_BLOCK);
    for (unsigned i=0;i<SHOW_SLOTS;i+=2) CHECK(show_store_erase(i)==ESP_OK);
    CHECK(upload(owner,2,OLD_MAX,"spread")==ESP_OK && places[2][0]==0 && places[2][1]==3 && same(2,OLD_MAX)); reboot();
    CHECK(same(2,OLD_MAX) && same(1,100001) && same(21,100021));
    // A full memory refuses before it removes anything. A clip may always take the place of itself.
    CHECK(upload(owner,4,OLD_MAX,"full")==ESP_OK && show_store_room()==10*SHOW_BLOCK);
    memcpy(copy,nor,sizeof(nor));
    CHECK(show_store_begin(owner,6,&m,1,"x")==ESP_ERR_NO_MEM && show_store_begin(owner,1,&m,1,"x")==ESP_ERR_NO_MEM && show_store_clip(1,&c) && !memcmp(copy,nor,sizeof(nor)));
    CHECK(upload(owner,4,OLD_MAX-5,"again")==ESP_OK && same(4,OLD_MAX-5) && upload(owner,6,10*SHOW_BLOCK-SECTOR,"rest")==ESP_OK && !show_store_room());
    CHECK(show_store_begin(owner,8,&(show_media_t){60,34,100,3,2},1,"x")==ESP_ERR_NO_MEM && show_store_erase(8)==ESP_OK); reboot(); CHECK(!show_store_room() && same(6,10*SHOW_BLOCK-SECTOR));
    // One clip may use every block, and an older clip that claims more than its own 16 blocks is not shown.
    memcpy(copy,nor,sizeof(nor));
    for (unsigned i=0;i<SHOW_SLOTS;++i) CHECK(show_store_erase(i)==ESP_OK);
    CHECK(show_store_room()==64*SHOW_BLOCK && upload(owner,9,SHOW_CLIP_MAX,"whole")==ESP_OK && !show_store_room()); reboot();
    CHECK(show_store_clip(9,&c) && c.media.bytes==SHOW_CLIP_MAX && same(9,SHOW_CLIP_MAX) && !show_store_room() && show_store_begin(owner,1,&m,1,"x")==ESP_ERR_NO_MEM);
    CHECK(upload(owner,9,SHOW_CLIP_MAX-3,"swap")==ESP_OK && same(9,SHOW_CLIP_MAX-3) && show_store_erase(9)==ESP_OK); reboot(); CHECK(show_store_room()==64*SHOW_BLOCK);
    memset(nor,255,sizeof(nor)); older(0,OLD_MAX+1,0,"long"); reboot(); CHECK(!show_store_clip(0,&c) && show_store_room()==64*SHOW_BLOCK);
    memcpy(nor,copy,sizeof(nor)); reboot();
    // Lost power while a clip takes the place of an older one: the others never change.
    memcpy(copy,nor,sizeof(nor));
    int empty=0, complete=0;
    for (int at=1;at<160;at+=at<30||at>140?1:7) {
        memcpy(nor,copy,sizeof(nor)); reboot(); fuse=at;
        const esp_err_t err=upload(other,3,120000,"next");
        reboot();
        if (show_store_clip(3,&c)) { CHECK(same(3,120000) && err==ESP_OK); ++complete; } else { CHECK(err!=ESP_OK); ++empty; }
        CHECK(same(1,100001) && same(2,OLD_MAX) && show_store_room()==(show_store_clip(3,&c)?0:2*SHOW_BLOCK));
    }
    CHECK(empty && complete);
    // Older firmware wrote a clip over newer ones: the damaged ones go, and do not come back later.
    memcpy(nor,copy,sizeof(nor)); older(1,300000,0,"old"); reboot();
    CHECK(show_store_clip(1,&c) && !strcmp(c.name,"old") && same(1,300000) && !show_store_clip(2,&c));
    for (unsigned i=0;i<SHOW_SLOTS;++i) if (show_store_clip(i,&c) && i!=1) CHECK(same(i,c.media.bytes));
    CHECK(show_store_erase(1)==ESP_OK); reboot(); CHECK(!show_store_clip(1,&c) && !show_store_clip(2,&c));
}
int main(void) {
    static uint8_t bits[SHOW_STORE_WORDS][SHOW_WORD_BYTES], drawing[SHOW_WORD_BYTES], back[1024];
    show_text_t text[SHOW_STORE_WORDS];
    show_clip_t c; char label[SHOW_NAME+1];
    CHECK(sizeof(word_page_t)<=SECTOR && sizeof(clip_header_t)<=SECTOR);
    for (unsigned i=0;i<sizeof(data);++i) data[i]=(uint8_t)(i*31+(i>>9));
    memset(nor,255,sizeof(nor)); reboot();
    for (unsigned i=0;i<4;++i) CHECK(!show_store_clip(i,&c));
    show_store_words(text,bits);
    CHECK(text[0].w==show_words[0].w && text[7].bits==show_words[7].bits && !show_store_label(0,label) && !label[0]);

    // Uploads of any size, repeated commit, and a restart.
    CHECK(upload(owner,1,9001,"cat.gif")==ESP_OK && show_store_commit(owner)==ESP_OK);
    CHECK(show_store_clip(1,&c) && c.media.bytes==9001 && c.media.frames==3 && !strcmp(c.name,"cat.gif"));
    CHECK(upload(owner,3,OLD_MAX,"full")==ESP_OK && !show_store_clip(2,&c));
    reboot();
    CHECK(show_store_clip(1,&c) && c.media.bytes==9001 && show_store_clip(3,&c) && c.media.bytes==OLD_MAX);
    CHECK(show_store_read(1,8000,back,1001) && !memcmp(back,data+8000,1001));
    CHECK(show_store_read(3,OLD_MAX-1024,back,1024) && !memcmp(back,data+OLD_MAX-1024,1024));
    CHECK(!show_store_read(1,8001,back,1001) && !show_store_read(1,0xffffffff,back,2) && !show_store_read(2,0,back,1) && !show_store_read(SHOW_SLOTS,0,back,1));

    // The sound of a clip follows its picture. Older firmware must not mistake such a slot for a silent clip.
    audio=2560; CHECK(upload(owner,2,9000,"sound")==ESP_OK && show_store_clip(2,&c) && c.media.bytes==6440 && c.media.audio==2560); reboot();
    CHECK(show_store_clip(2,&c) && c.media.audio==2560 && show_store_audio(2,2304,back,256) && !memcmp(back,data+6440+2304,256));
    CHECK(!show_store_audio(2,2305,back,256) && !show_store_audio(1,0,back,1) && !show_store_read(2,6400,back,41) && nor[block_at(places[2][0])+4]==2 && nor[block_at(places[2][0])+5]==10);
    audio=0xc8000; CHECK(upload(owner,2,OLD_MAX,"long")==ESP_OK && show_store_clip(2,&c) && c.media.audio==0xc8000); audio=0;
    CHECK(show_store_erase(2)==ESP_OK); reboot();

    // Refused requests change nothing.
    show_media_t m={60,34,100,3,2000}, bad;
    memcpy(copy,nor,sizeof(nor));
    #define BAD(field,value) bad=m; bad.field=value; CHECK(show_store_begin(owner,0,&bad,1,"x")==ESP_ERR_INVALID_ARG)
    BAD(w,61); BAD(h,35); BAD(ms,39); BAD(ms,10001); BAD(frames,0); BAD(frames,20001); BAD(bytes,1); BAD(bytes,SHOW_CLIP_MAX+1); BAD(audio,255); BAD(audio,SHOW_CLIP_MAX+1); BAD(audio,SHOW_CLIP_MAX+1-1792);
    CHECK(show_store_begin("short",0,&m,1,"x")==ESP_ERR_INVALID_ARG && show_store_begin(owner,SHOW_SLOTS,&m,1,"x")==ESP_ERR_INVALID_ARG);
    CHECK(show_store_chunk(owner,0,data,10,logic_crc32(0,data,10))==ESP_ERR_INVALID_STATE && show_store_commit(owner)==ESP_ERR_INVALID_STATE);
    CHECK(show_store_erase(SHOW_SLOTS)==ESP_ERR_INVALID_ARG && show_store_cancel(owner)==ESP_ERR_INVALID_STATE);
    CHECK(!memcmp(copy,nor,sizeof(nor)));

    // One owner at a time, damaged or skipped data, cancel and time-out.
    CHECK(show_store_begin(owner,0,&m,logic_crc32(0,data,2000),"a")==ESP_OK && show_store_begin(owner,0,&m,logic_crc32(0,data,2000),"a")==ESP_OK);
    CHECK(show_store_begin(other,2,&m,1,"b")==ESP_ERR_INVALID_STATE && show_store_erase(0)==ESP_ERR_INVALID_STATE);
    CHECK(show_store_chunk(owner,0,data,1000,5)==ESP_ERR_INVALID_CRC && show_store_chunk(owner,8,data,8,logic_crc32(0,data,8))==ESP_ERR_INVALID_ARG);
    CHECK(show_store_chunk(owner,0,data,1000,logic_crc32(0,data,1000))==ESP_OK && show_store_chunk(owner,0,data+1,1000,logic_crc32(0,data+1,1000))==ESP_ERR_INVALID_ARG);
    CHECK(show_store_chunk(other,1000,data+1000,1000,logic_crc32(0,data+1000,1000))==ESP_ERR_INVALID_STATE && show_store_commit(owner)==ESP_ERR_INVALID_STATE);
    CHECK(show_store_chunk(owner,1000,data,1001,logic_crc32(0,data,1001))==ESP_ERR_INVALID_ARG);
    CHECK(show_store_cancel(other)==ESP_ERR_INVALID_STATE && show_store_cancel(owner)==ESP_OK && !show_store_clip(0,&c));
    CHECK(show_store_begin(owner,0,&m,logic_crc32(0,data,2000)+1,"a")==ESP_OK);
    for (int i=0;i<2;++i) CHECK(show_store_chunk(owner,i*1000,data+i*1000,1000,logic_crc32(0,data+i*1000,1000))==ESP_OK);
    CHECK(show_store_commit(owner)==ESP_ERR_INVALID_CRC && !show_store_clip(0,&c)); // The whole clip is checked again.
    CHECK(show_store_begin(owner,0,&m,1,"a")==ESP_OK); clock_us+=TIMEOUT+1;
    CHECK(upload(other,0,2000,"\xe5\x81\x9a\xe6\xb8\xac\xe8\xa9\xa6")==ESP_OK && show_store_clip(0,&c) && !strcmp(c.name,"\xe5\x81\x9a\xe6\xb8\xac\xe8\xa9\xa6"));
    char lengthy[80]; for (int i=0;i<78;i+=3) memcpy(lengthy+i,"\xe5\x81\x9a",3); lengthy[78]=0; lengthy[0]='a'; memmove(lengthy+1,lengthy+3,76);
    CHECK(upload(owner,0,2000,lengthy)==ESP_OK && show_store_clip(0,&c) && strlen(c.name)==46); // 1 letter and 15 whole characters.
    CHECK(show_store_erase(0)==ESP_OK && !show_store_clip(0,&c)); reboot(); CHECK(!show_store_clip(0,&c) && show_store_clip(1,&c));

    // Words: custom, blank and back to the built-in one.
    for (unsigned i=0;i<sizeof(drawing);++i) drawing[i]=(uint8_t)(i*7+1);
    CHECK(show_store_set_word(0,100,22,drawing,"\xe6\x81\xad\xe5\x96\x9c")==ESP_OK && show_store_set_word(3,0,0,drawing,"")==ESP_OK && show_store_set_word(6,SHOW_WORD_W,SHOW_WORD_H,drawing,"six")==ESP_OK);
    for (int pass=0;pass<2;++pass) {
        show_store_words(text,bits);
        CHECK(text[0].w==100 && text[0].h==22 && !memcmp(text[0].bits,drawing,13*22) && !text[0].bits[13*22] && text[3].w==0 && text[6].w==220 && text[1].bits==show_words[1].bits);
        CHECK(show_store_label(0,label) && !strcmp(label,"\xe6\x81\xad\xe5\x96\x9c") && show_store_label(3,label) && !label[0] && !show_store_label(1,label));
        reboot();
    }
    CHECK(show_store_reset_word(0)==ESP_OK); reboot(); show_store_words(text,bits); CHECK(text[0].bits==show_words[0].bits);
        CHECK(text[8].bits==show_words[0].bits && text[11].bits==show_words[0].bits && show_store_set_word(8,8,1,drawing,"mum")==ESP_OK && show_store_set_word(11,0,0,drawing,"")==ESP_OK);
    reboot(); show_store_words(text,bits);
    CHECK(text[8].w==8 && !text[11].w && text[9].bits==show_words[0].bits && show_store_label(8,label) && !strcmp(label,"mum") && show_store_clip(3,&c) && c.media.bytes==OLD_MAX);
    CHECK(show_store_reset_word(8)==ESP_OK && !show_store_label(8,label) && show_store_reset_word(12)==ESP_ERR_INVALID_ARG);
    CHECK(show_store_set_word(12,1,1,drawing,"")==ESP_ERR_INVALID_ARG && show_store_set_word(0,221,1,drawing,"")==ESP_ERR_INVALID_ARG && show_store_set_word(0,1,25,drawing,"")==ESP_ERR_INVALID_ARG && show_store_set_word(0,0,5,drawing,"")==ESP_ERR_INVALID_ARG);

    // Lost power at every flash change: a word keeps the old or the new value, a slot is complete or empty.
    CHECK(show_store_set_word(2,8,1,(const uint8_t*)"\xaa","old")==ESP_OK && upload(owner,2,6000,"old")==ESP_OK);
    memcpy(copy,nor,sizeof(nor));
    int olds=0, news=0, empty=0, complete=0;
    for (int at=1;at<20;++at) {
        memcpy(nor,copy,sizeof(nor)); reboot(); fuse=at;
        show_store_set_word(2,8,1,(const uint8_t*)"\x55","new");
        reboot(); CHECK(show_store_label(2,label) && (!strcmp(label,"old") || !strcmp(label,"new")));
        if (label[0]=='o') ++olds; else ++news;
        memcpy(nor,copy,sizeof(nor)); reboot(); fuse=at;
        esp_err_t err=upload(other,2,6001,"new");
        reboot();
        if (show_store_clip(2,&c)) { CHECK(c.media.bytes==6001 && err==ESP_OK); ++complete; } else { CHECK(err!=ESP_OK); ++empty; }
        CHECK(show_store_clip(1,&c) && c.media.bytes==9001);
    }
    CHECK(olds && news && empty && complete);

    shared();

    // Without the flash area everything built in still works.
    present=false; reboot();
    CHECK(!show_store_ready() && !show_store_clip(1,&c) && show_store_begin(owner,0,&m,1,"x")==ESP_ERR_NOT_FOUND && show_store_set_word(0,1,1,drawing,"")==ESP_ERR_NOT_FOUND);
    show_store_words(text,bits); CHECK(text[0].bits==show_words[0].bits);
    puts("PASS: clip uploads, shared blocks, clips of older firmware, words, refused input and lost power");
    return 0;
}
