#include "show_store.h"
#include "show_glyphs.h"
#include "show_sound.h"
#include "app_logic.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

#define BASE 0x390000U
#define SECTOR 0x1000U
#define WORDS 0x10000U // Two sectors for each word: the newest valid one counts.
#define POOL 64U // Blocks shared by all clips.
#define PARTS POOL // The most blocks of one clip.
#define OLD_PARTS 16 // The same for firmware before v24.
#define MORE (WORDS+POOL*SHOW_BLOCK) // The words of the user's own days, added later.
#define SIZE (MORE+DAY_OWN*2*SECTOR)
#define MAGIC 0x31534e4bU
#define TIMEOUT 5000000 // An abandoned upload blocks a different page for this long.
// kind: 2, and above the lowest byte the number of sound blocks. Firmware before v24 wrote kind 1 without the last
// fields: its slot n always began at block 16*n and used the blocks after it. It shows kind 2 as empty.
typedef struct { uint32_t magic, kind, bytes, crc, frames; uint16_t ms; uint8_t w, h; char name[SHOW_NAME+4]; } clip_info_t;
typedef struct { clip_info_t info; uint32_t check; } old_header_t;
typedef struct { clip_info_t info; uint8_t slot, spare[3], blocks[PARTS]; uint32_t check; } clip_header_t;
typedef struct { uint32_t magic, sequence; uint8_t w, h, custom, spare; char label[SHOW_NAME+4]; uint8_t bits[SHOW_WORD_BYTES]; uint32_t check; } word_page_t;
_Static_assert(sizeof(word_page_t)<=SECTOR,"A word must fit in one flash sector");
_Static_assert(SECTOR+SHOW_CLIP_MAX==PARTS*SHOW_BLOCK,"The largest clip fills its blocks");
static const esp_partition_t *flash;
static SemaphoreHandle_t mutex, operation;
static show_clip_t clips[SHOW_SLOTS];
static uint8_t places[SHOW_SLOTS][PARTS]; // The blocks of each clip, in order.
static uint8_t holder[POOL]; // 1 + the slot that uses this block, or 0.
static word_page_t words[SHOW_STORE_WORDS];
static uint8_t page[SHOW_STORE_WORDS]; // The sector that holds the current word.
static struct { bool active; unsigned slot; uint8_t blocks[PARTS]; show_clip_t clip; uint32_t received, erased; int64_t touched; char owner[17]; } pending;
static char finished[17];

static size_t block_at(unsigned block) { return WORDS+block*SHOW_BLOCK; }
static unsigned blocks_of(const show_media_t *m) { return (SECTOR+m->bytes+m->audio+SHOW_BLOCK-1)/SHOW_BLOCK; }
// Reads into "out", or writes "in". "at" counts from the header, although the blocks may lie anywhere.
static esp_err_t transfer(const uint8_t *blocks, uint32_t at, void *out, const void *in, size_t count) {
    esp_err_t err=ESP_OK;
    for (size_t done=0, n;err==ESP_OK && done<count;done+=n, at+=n) {
        const size_t place=block_at(blocks[at/SHOW_BLOCK])+at%SHOW_BLOCK;
        n=SHOW_BLOCK-at%SHOW_BLOCK;
        if (n>count-done) n=count-done;
        err=in?esp_partition_write(flash,place,(const uint8_t*)in+done,n):esp_partition_read(flash,place,(uint8_t*)out+done,n);
    }
    return err;
}
static size_t word_at(unsigned word, unsigned side) { return (word<SHOW_WORDS?0:MORE)+(word%SHOW_WORDS*2+side)*SECTOR; }
static const show_text_t *built_in(unsigned word) { return &show_words[word<SHOW_WORDS?word:0]; }
static bool media_valid(const show_media_t *m) {
    return (m->w==60 || m->w==120) && m->h==m->w*17/30 && m->ms>=40 && m->ms<=10000 &&
        m->frames && m->frames<=20000 && m->bytes>=2 && m->bytes<=SHOW_CLIP_MAX &&
        m->audio%SHOW_TRACK_BLOCK==0 && m->audio<=SHOW_CLIP_MAX-m->bytes;
}
static void copy_text(char *out, const char *in) { // Never cut a UTF-8 character in half.
    size_t n=strlen(in);
    if (n>SHOW_NAME) { n=SHOW_NAME; while (n && ((uint8_t)in[n]&0xc0)==0x80) --n; }
    memcpy(out,in,n); out[n]=0;
}
static bool word_valid(unsigned word, unsigned side, word_page_t *out) {
    return esp_partition_read(flash,word_at(word,side),out,sizeof(*out))==ESP_OK && out->magic==MAGIC &&
        out->check==logic_crc32(0,out,offsetof(word_page_t,check)) && out->custom<2 && out->w<=SHOW_WORD_W && out->h<=SHOW_WORD_H;
}
static void hold(unsigned slot, const show_media_t *m, const uint8_t *blocks) {
    memcpy(places[slot],blocks,PARTS);
    for (unsigned i=0;i<blocks_of(m);++i) holder[blocks[i]]=1+slot;
}
static bool adopt(unsigned slot, clip_info_t *h, const uint8_t *blocks) { // A clip found at startup.
    show_clip_t c={.media={h->w,h->h,h->ms,h->frames,h->bytes,(h->kind>>8)*SHOW_TRACK_BLOCK},.crc=h->crc};
    if (h->magic!=MAGIC || slot>=SHOW_SLOTS || clips[slot].media.w || !media_valid(&c.media)) return false;
    for (unsigned i=0;i<blocks_of(&c.media);++i) if (blocks[i]>=POOL || holder[blocks[i]]) return false;
    h->name[SHOW_NAME]=0; copy_text(c.name,h->name);
    clips[slot]=c;
    hold(slot,&c.media,blocks);
    return true;
}
esp_err_t show_store_init(void) {
    mutex=xSemaphoreCreateMutex(); operation=xSemaphoreCreateMutex();
    if (!mutex || !operation) return ESP_ERR_NO_MEM;
    esp_err_t err=esp_partition_register_external(NULL,BASE,SIZE,"show",ESP_PARTITION_TYPE_DATA,0x42,&flash);
    if (err!=ESP_OK) { flash=NULL; return err; } // Built-in programs still work.
    // Old clips first: only firmware that did not know the others can have written over them.
    for (unsigned b=0;b<POOL;b+=OLD_PARTS) {
        old_header_t h;
        uint8_t row[PARTS];
        for (unsigned i=0;i<PARTS;++i) row[i]=i<OLD_PARTS?b+i:POOL; // POOL: no such block.
        if (esp_partition_read(flash,block_at(b),&h,sizeof(h))==ESP_OK && (h.info.kind&255)==1 &&
            h.check==logic_crc32(0,&h,offsetof(old_header_t,check))) adopt(b/OLD_PARTS,&h.info,row);
    }
    for (unsigned b=0;b<POOL;++b) {
        clip_header_t h;
        if (holder[b] || esp_partition_read(flash,block_at(b),&h,sizeof(h))!=ESP_OK || (h.info.kind&255)!=2 ||
            h.check!=logic_crc32(0,&h,offsetof(clip_header_t,check)) || h.blocks[0]!=b) continue;
        if (!adopt(h.slot,&h.info,h.blocks)) esp_partition_erase_range(flash,block_at(b),SECTOR);
    }
    for (unsigned i=0;i<SHOW_STORE_WORDS;++i) {
        static word_page_t a, b;
        bool first=word_valid(i,0,&a), second=word_valid(i,1,&b);
        if (!first && !second) continue;
        page[i]=second && (!first || (int32_t)(b.sequence-a.sequence)>0);
        words[i]=page[i]?b:a;
    }
    return ESP_OK;
}
bool show_store_ready(void) { return flash!=NULL; }
bool show_store_clip(unsigned slot, show_clip_t *out) {
    if (!flash || slot>=SHOW_SLOTS) return false;
    xSemaphoreTake(mutex,portMAX_DELAY); *out=clips[slot]; xSemaphoreGive(mutex);
    return out->media.w!=0;
}
bool show_store_media(unsigned slot, show_media_t *out) {
    show_clip_t c;
    if (!show_store_clip(slot,&c)) return false;
    *out=c.media;
    return true;
}
static bool read_part(unsigned slot, bool audio, uint32_t offset, void *out, size_t count) {
    uint8_t blocks[PARTS];
    if (!flash || slot>=SHOW_SLOTS) return false;
    xSemaphoreTake(mutex,portMAX_DELAY);
    const show_media_t m=clips[slot].media;
    memcpy(blocks,places[slot],PARTS);
    xSemaphoreGive(mutex);
    const uint32_t size=audio?m.audio:m.bytes;
    return m.w && count<=size && offset<=size-count && transfer(blocks,SECTOR+(audio?m.bytes:0)+offset,out,NULL,count)==ESP_OK;
}
bool show_store_read(unsigned slot, uint32_t offset, void *out, size_t count) { return read_part(slot,false,offset,out,count); }
bool show_store_audio(unsigned slot, uint32_t offset, void *out, size_t count) { return read_part(slot,true,offset,out,count); }
uint32_t show_store_room(void) {
    uint32_t room=0;
    if (!flash) return 0;
    xSemaphoreTake(operation,portMAX_DELAY);
    for (unsigned b=0;b<POOL;++b) if (!holder[b]) room+=SHOW_BLOCK;
    xSemaphoreGive(operation);
    return room;
}
void show_store_words(show_text_t out[SHOW_STORE_WORDS], uint8_t bits[SHOW_STORE_WORDS][SHOW_WORD_BYTES]) {
    if (mutex) xSemaphoreTake(mutex,portMAX_DELAY);
    for (unsigned i=0;i<SHOW_STORE_WORDS;++i) {
        if (!words[i].custom) { out[i]=*built_in(i); continue; }
        memcpy(bits[i],words[i].bits,SHOW_WORD_BYTES);
        out[i]=(show_text_t){words[i].w,words[i].h,bits[i]};
    }
    if (mutex) xSemaphoreGive(mutex);
}
bool show_store_label(unsigned word, char out[SHOW_NAME+1]) {
    out[0]=0;
    if (!mutex || word>=SHOW_STORE_WORDS) return false;
    xSemaphoreTake(mutex,portMAX_DELAY);
    bool custom=words[word].custom;
    if (custom) copy_text(out,words[word].label);
    xSemaphoreGive(mutex);
    return custom;
}

static bool owned(const char *owner) { return pending.active && owner && !strcmp(owner,pending.owner); }
static esp_err_t drop(unsigned slot) { // The header goes first: lost power leaves an empty slot, not a damaged clip.
    if (!clips[slot].media.w) return ESP_OK;
    xSemaphoreTake(mutex,portMAX_DELAY); memset(&clips[slot],0,sizeof(clips[slot])); xSemaphoreGive(mutex);
    for (unsigned b=0;b<POOL;++b) if (holder[b]==1+slot) holder[b]=0;
    return esp_partition_erase_range(flash,block_at(places[slot][0]),SECTOR);
}
esp_err_t show_store_begin(const char *owner, unsigned slot, const show_media_t *media, uint32_t crc, const char *name) {
    if (!operation || !flash) return ESP_ERR_NOT_FOUND;
    if (!owner || strlen(owner)!=16 || slot>=SHOW_SLOTS || !media_valid(media) || !name) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(operation,portMAX_DELAY);
    esp_err_t err=ESP_OK;
    int64_t now=esp_timer_get_time();
    if (owned(owner) && slot==pending.slot && crc==pending.clip.crc && !memcmp(media,&pending.clip.media,sizeof(*media))) pending.touched=now;
    else if (pending.active && !owned(owner) && now-pending.touched<TIMEOUT) err=ESP_ERR_INVALID_STATE;
    else {
        uint8_t blocks[PARTS]={0};
        const unsigned need=blocks_of(media);
        unsigned found=0;
        for (unsigned b=0;b<POOL && found<need;++b) if (!holder[b] || holder[b]==1+slot) blocks[found++]=b;
        memset(&pending,0,sizeof(pending));
        err=found<need?ESP_ERR_NO_MEM:drop(slot);
        if (err==ESP_OK) err=esp_partition_erase_range(flash,block_at(blocks[0]),SECTOR);
        if (err==ESP_OK) {
            memcpy(pending.blocks,blocks,PARTS);
            pending.active=true; pending.slot=slot; pending.clip.media=*media; pending.clip.crc=crc; pending.touched=now;
            copy_text(pending.clip.name,name);
            memcpy(pending.owner,owner,17);
        }
    }
    xSemaphoreGive(operation);
    return err;
}
esp_err_t show_store_chunk(const char *owner, uint32_t offset, const uint8_t *bytes, size_t count, uint32_t crc) {
    if (!operation || !bytes || !count || count>1024) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(operation,portMAX_DELAY);
    esp_err_t err=ESP_ERR_INVALID_ARG;
    const uint32_t size=pending.clip.media.bytes+pending.clip.media.audio;
    if (!owned(owner)) err=ESP_ERR_INVALID_STATE;
    else if (logic_crc32(0,bytes,count)!=crc) err=ESP_ERR_INVALID_CRC;
    else if (offset==pending.received && count<=size-offset) {
        err=ESP_OK;
        while (err==ESP_OK && pending.erased<offset+count) { // One sector at a time keeps every pause short.
            const uint32_t at=SECTOR+pending.erased;
            err=esp_partition_erase_range(flash,block_at(pending.blocks[at/SHOW_BLOCK])+at%SHOW_BLOCK,SECTOR);
            if (err==ESP_OK) pending.erased+=SECTOR;
        }
        if (err==ESP_OK) err=transfer(pending.blocks,SECTOR+offset,NULL,bytes,count);
        if (err==ESP_OK) pending.received+=count;
    } else if (offset<pending.received && count<=pending.received-offset) {
        // A lost answer may repeat the same bytes.
        uint8_t check[128];
        err=ESP_OK;
        for (size_t at=0;err==ESP_OK && at<count;at+=sizeof(check)) {
            size_t n=count-at<sizeof(check)?count-at:sizeof(check);
            err=transfer(pending.blocks,SECTOR+offset+at,check,NULL,n);
            if (err==ESP_OK && memcmp(check,bytes+at,n)) err=ESP_ERR_INVALID_ARG;
        }
    }
    if (err==ESP_OK) pending.touched=esp_timer_get_time();
    xSemaphoreGive(operation);
    return err;
}
esp_err_t show_store_commit(const char *owner) {
    if (!operation || !owner) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(operation,portMAX_DELAY);
    esp_err_t err=ESP_ERR_INVALID_STATE;
    if (!pending.active && finished[0] && !strcmp(owner,finished)) err=ESP_OK;
    else if (owned(owner) && pending.received==pending.clip.media.bytes+pending.clip.media.audio) {
        uint8_t block[256];
        uint32_t crc=0;
        const show_media_t *m=&pending.clip.media;
        const uint32_t size=m->bytes+m->audio;
        err=ESP_OK;
        for (uint32_t at=0;err==ESP_OK && at<size;at+=sizeof(block)) {
            size_t n=size-at<sizeof(block)?size-at:sizeof(block);
            err=transfer(pending.blocks,SECTOR+at,block,NULL,n);
            crc=logic_crc32(crc,block,n);
        }
        if (err==ESP_OK && crc!=pending.clip.crc) err=ESP_ERR_INVALID_CRC;
        if (err==ESP_OK) {
            const size_t base=block_at(pending.blocks[0]);
            clip_header_t h, back;
            memset(&h,0,sizeof(h));
            h.info=(clip_info_t){.magic=MAGIC,.kind=2|m->audio/SHOW_TRACK_BLOCK<<8,.bytes=m->bytes,.crc=crc,.frames=m->frames,.ms=m->ms,.w=m->w,.h=m->h};
            h.slot=pending.slot;
            memcpy(h.info.name,pending.clip.name,sizeof(pending.clip.name));
            memcpy(h.blocks,pending.blocks,PARTS);
            h.check=logic_crc32(0,&h,offsetof(clip_header_t,check));
            err=esp_partition_write(flash,base,&h,sizeof(h));
            if (err==ESP_OK) err=esp_partition_read(flash,base,&back,sizeof(back));
            if (err==ESP_OK && memcmp(&h,&back,sizeof(h))) err=ESP_FAIL;
        }
        if (err==ESP_OK) {
            xSemaphoreTake(mutex,portMAX_DELAY); clips[pending.slot]=pending.clip; hold(pending.slot,m,pending.blocks); xSemaphoreGive(mutex);
            memcpy(finished,pending.owner,sizeof(finished));
        }
        pending.active=false; // Damaged data must be sent again from the beginning.
    }
    xSemaphoreGive(operation);
    return err;
}
esp_err_t show_store_cancel(const char *owner) {
    if (!operation) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(operation,portMAX_DELAY);
    bool mine=owned(owner);
    if (mine) pending.active=false;
    xSemaphoreGive(operation);
    return mine?ESP_OK:ESP_ERR_INVALID_STATE;
}
esp_err_t show_store_erase(unsigned slot) {
    if (!operation || !flash) return ESP_ERR_NOT_FOUND;
    if (slot>=SHOW_SLOTS) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(operation,portMAX_DELAY);
    esp_err_t err=ESP_ERR_INVALID_STATE;
    if (!pending.active || pending.slot!=slot) err=drop(slot);
    xSemaphoreGive(operation);
    return err;
}
static esp_err_t save_word(unsigned word, word_page_t *next) {
    if (!operation || !flash) return ESP_ERR_NOT_FOUND;
    xSemaphoreTake(operation,portMAX_DELAY);
    unsigned side=!page[word];
    static word_page_t back;
    next->magic=MAGIC; next->sequence=words[word].sequence+1;
    next->check=logic_crc32(0,next,offsetof(word_page_t,check));
    // The previous word stays valid until the new one has been read back.
    esp_err_t err=esp_partition_erase_range(flash,word_at(word,side),SECTOR);
    if (err==ESP_OK) err=esp_partition_write(flash,word_at(word,side),next,sizeof(*next));
    if (err==ESP_OK && (!word_valid(word,side,&back) || memcmp(&back,next,sizeof(back)))) err=ESP_FAIL;
    if (err==ESP_OK) {
        xSemaphoreTake(mutex,portMAX_DELAY); words[word]=*next; page[word]=side; xSemaphoreGive(mutex);
    }
    xSemaphoreGive(operation);
    return err;
}
esp_err_t show_store_set_word(unsigned word, unsigned w, unsigned h, const uint8_t *bits, const char *label) {
    if (word>=SHOW_STORE_WORDS || w>SHOW_WORD_W || h>SHOW_WORD_H || !w!=!h || !bits || !label) return ESP_ERR_INVALID_ARG;
    static word_page_t next; // One USB worker sends commands.
    memset(&next,0,sizeof(next));
    next.w=w; next.h=h; next.custom=1;
    copy_text(next.label,label);
    memcpy(next.bits,bits,(w+7)/8*h);
    return save_word(word,&next);
}
esp_err_t show_store_reset_word(unsigned word) {
    if (word>=SHOW_STORE_WORDS) return ESP_ERR_INVALID_ARG;
    static word_page_t next;
    memset(&next,0,sizeof(next));
    return save_word(word,&next);
}
