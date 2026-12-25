#include "app.h"
#include "app_api.h"
#include "display.h"
#include "recorder.h"
#include "show_json.h"
#include "show_store.h"
#include "mbedtls/base64.h"
#include <math.h>
#include <string.h>

// Only these fields, each at most once.
static bool fields_match(cJSON *root, const char *const *allowed, unsigned count) {
    if (!cJSON_IsObject(root)) return false;
    for (cJSON *item=root->child;item;item=item->next) {
        bool found=false;
        for (unsigned i=0;i<count;++i) if (item->string && !strcmp(item->string,allowed[i])) found=true;
        if (!found) return false;
        for (cJSON *other=item->next;other;other=other->next)
            if (other->string && !strcmp(item->string,other->string)) return false;
    }
    return true;
}
static bool whole(cJSON *body, const char *name, uint32_t max, uint32_t *out) {
    cJSON *v=cJSON_GetObjectItemCaseSensitive(body,name);
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble<0 || v->valuedouble>max || floor(v->valuedouble)!=v->valuedouble) return false;
    *out=(uint32_t)v->valuedouble;
    return true;
}
static void add_clip(cJSON *list, unsigned slot) {
    show_clip_t clip;
    cJSON *item=show_store_clip(slot,&clip)?cJSON_CreateObject():NULL;
    if (!item) { cJSON_AddItemToArray(list,cJSON_CreateNull()); return; }
    cJSON_AddStringToObject(item,"name",clip.name);
    cJSON_AddNumberToObject(item,"w",clip.media.w);
    cJSON_AddNumberToObject(item,"ms",clip.media.ms);
    cJSON_AddNumberToObject(item,"frames",clip.media.frames);
    cJSON_AddNumberToObject(item,"bytes",clip.media.bytes);
    if (clip.media.audio) cJSON_AddNumberToObject(item,"audio",clip.media.audio);
    cJSON_AddItemToArray(list,item);
}
cJSON *app_show_json(void) {
    show_prefs_t prefs;
    display_info_t info;
    uint8_t serial, profile=app_get_show(&prefs);
    display_info(&info);
    cJSON *json=cJSON_CreateObject();
    if(!json)return NULL;
    cJSON_AddNumberToObject(json,"playing",app_show_current(&serial));
    cJSON_AddBoolToObject(json,"online",display_online());
    cJSON_AddBoolToObject(json,"programs",info.programs);
    cJSON_AddStringToObject(json,"model",info.model);
    cJSON_AddNumberToObject(json,"baud",info.baud);
    cJSON_AddNumberToObject(json,"fps",info.fps);
    cJSON_AddNumberToObject(json,"errors",info.errors);
    cJSON_AddBoolToObject(json,"clock",app_local_time()!=0);
    cJSON_AddNumberToObject(json,"local",app_local_time());
    cJSON_AddBoolToObject(json,"mic",audio_mic_used());
    app_stage_t stage;
    app_show_stage(&stage);
    cJSON_AddNumberToObject(json,"day",stage.id?stage.day:0);
    show_days_t days;
    app_get_days(&days);
    cJSON *calendar=cJSON_AddObjectToObject(json,"days");
    if(calendar)show_days_json(calendar,&days);
    cJSON_AddBoolToObject(json,"storage",show_store_ready());
    cJSON_AddNumberToObject(json,"clip_max",SHOW_CLIP_MAX);
    cJSON *config=cJSON_AddObjectToObject(json,"config");
    if(config)show_prefs_json(config,&prefs,profile);
    cJSON_AddNumberToObject(json,"room",show_store_room());
    cJSON_AddNumberToObject(json,"block",SHOW_BLOCK); // A clip and its header fill whole blocks.
    cJSON *clips=cJSON_AddArrayToObject(json,"clips"), *own=cJSON_AddArrayToObject(json,"day_clips");
    for(unsigned i=0;clips && own && i<SHOW_SLOTS;++i) add_clip(i<SHOW_FILES?clips:own,i);
    cJSON *words=cJSON_AddArrayToObject(json,"words"); // null: the built-in word.
    cJSON *greetings=cJSON_AddArrayToObject(json,"day_words");
    for(unsigned i=0;words && greetings && i<SHOW_STORE_WORDS;++i) {
        char label[SHOW_NAME+1];
        cJSON_AddItemToArray(i<SHOW_WORDS?words:greetings,show_store_label(i,label)?cJSON_CreateString(label):cJSON_CreateNull());
    }
    return json;
}
static bool base64_field(cJSON *body, const char *name, uint8_t *out, size_t capacity, size_t *count) {
    cJSON *v=cJSON_GetObjectItemCaseSensitive(body,name);
    *count=0;
    return cJSON_IsString(v) && !mbedtls_base64_decode(out,capacity,count,(const unsigned char*)v->valuestring,strlen(v->valuestring));
}
static void stop_clip(unsigned slot) {
    uint8_t serial;
    if (app_show_current(&serial)==SHOW_MEDIA+slot) app_show_play(SHOW_STOP);
}
static esp_err_t set_word(cJSON *body) {
    static const char *const fields[]={"index","w","h","bits","label"};
    uint8_t bits[SHOW_WORD_BYTES];
    uint32_t index, w, h;
    size_t count;
    esp_err_t err=ESP_ERR_INVALID_ARG;
    if (!fields_match(body,fields,5) || !whole(body,"index",SHOW_STORE_WORDS-1,&index)) return err;
    cJSON *label=cJSON_GetObjectItemCaseSensitive(body,"label");
    if (cJSON_GetArraySize(body)==1) err=show_store_reset_word(index); // Only an index: back to the built-in word.
    else if (whole(body,"w",SHOW_WORD_W,&w) && whole(body,"h",SHOW_WORD_H,&h) && cJSON_IsString(label) &&
             base64_field(body,"bits",bits,sizeof(bits),&count) && count==(w+7)/8*h)
        err=show_store_set_word(index,w,h,bits,label->valuestring);
    if (err==ESP_OK) app_show_redraw();
    return err;
}
static esp_err_t upload(const char *step, cJSON *body) {
    cJSON *owner=cJSON_GetObjectItemCaseSensitive(body,"owner");
    if (!cJSON_IsString(owner)) return ESP_ERR_INVALID_ARG;
    if (!strcmp(step,"begin")) {
        static const char *const fields[]={"owner","slot","w","h","ms","frames","bytes","crc32","name","audio"};
        cJSON *name=cJSON_GetObjectItemCaseSensitive(body,"name");
        uint32_t slot, w, h, ms, frames, bytes, crc, audio=0;
        if (!fields_match(body,fields,10) || !cJSON_IsString(name) || !whole(body,"slot",SHOW_SLOTS-1,&slot) ||
            !whole(body,"w",UINT8_MAX,&w) || !whole(body,"h",UINT8_MAX,&h) || !whole(body,"ms",UINT16_MAX,&ms) ||
            !whole(body,"frames",UINT16_MAX,&frames) || !whole(body,"bytes",SHOW_CLIP_MAX,&bytes) ||
            !whole(body,"crc32",UINT32_MAX,&crc) ||
            (cJSON_GetObjectItemCaseSensitive(body,"audio") && !whole(body,"audio",SHOW_CLIP_MAX,&audio))) return ESP_ERR_INVALID_ARG;
        show_media_t media;
        memset(&media,0,sizeof(media));
        media.w=w; media.h=h; media.ms=ms; media.frames=frames; media.bytes=bytes; media.audio=audio;
        stop_clip(slot);
        return show_store_begin(owner->valuestring,slot,&media,crc,name->valuestring);
    }
    if (!strcmp(step,"chunk")) {
        static const char *const fields[]={"owner","offset","data","crc32"};
        uint8_t bytes[1024];
        size_t count;
        uint32_t offset, crc;
        if (!fields_match(body,fields,4) || !whole(body,"offset",SHOW_CLIP_MAX,&offset) ||
            !whole(body,"crc32",UINT32_MAX,&crc) || !base64_field(body,"data",bytes,sizeof(bytes),&count)) return ESP_ERR_INVALID_ARG;
        return show_store_chunk(owner->valuestring,offset,bytes,count,crc);
    }
    static const char *const fields[]={"owner"};
    if (!fields_match(body,fields,1)) return ESP_ERR_INVALID_ARG;
    if (!strcmp(step,"commit")) return show_store_commit(owner->valuestring);
    return strcmp(step,"cancel") ? ESP_ERR_INVALID_ARG : show_store_cancel(owner->valuestring);
}
esp_err_t app_show_command(const char *path, cJSON *body) {
    const char *action=path+strlen("/api/show/");
    uint32_t value;
    if (!strcmp(action,"play")) {
        static const char *const fields[]={"id"};
        show_clip_t clip;
        if (!fields_match(body,fields,1) || !whole(body,"id",SHOW_COUNT-1,&value)) return ESP_ERR_INVALID_ARG;
        if (value>=SHOW_MEDIA && !show_store_clip(value-SHOW_MEDIA,&clip)) return ESP_ERR_INVALID_STATE;
        return app_show_play(value);
    }
    if (!strcmp(action,"time")) {
        static const char *const fields[]={"local"};
        if (!fields_match(body,fields,1) || !whole(body,"local",4102444800U,&value) || value<1700000000U) return ESP_ERR_INVALID_ARG;
        app_set_local_time(value);
        return ESP_OK;
    }
    if (!strcmp(action,"day")) {
        static const char *const fields[]={"day"};
        return fields_match(body,fields,1) && whole(body,"day",DAY_COUNT-1,&value) ? app_show_day(value) : ESP_ERR_INVALID_ARG;
    }
    // Everything below writes to flash, which must not disturb a recording.
    recorder_status_t rec;
    recorder_snapshot(&rec);
    if ((rec.state!=REC_IDLE && rec.state!=REC_ERROR) || rec.downloading) return ESP_ERR_INVALID_STATE;
    if (!strcmp(action,"config")) {
        show_prefs_t prefs;
        uint8_t profile;
        return show_prefs_parse(body,&prefs,&profile) ? app_save_show(profile,&prefs) : ESP_ERR_INVALID_ARG;
    }
    if (!strcmp(action,"days")) {
        show_days_t days;
        app_get_days(&days);
        return show_days_parse(body,&days) ? app_save_days(&days) : ESP_ERR_INVALID_ARG;
    }
    if (!strcmp(action,"text")) return set_word(body);
    if (!strcmp(action,"delete")) {
        static const char *const fields[]={"slot"};
        if (!fields_match(body,fields,1) || !whole(body,"slot",SHOW_SLOTS-1,&value)) return ESP_ERR_INVALID_ARG;
        stop_clip(value);
        return show_store_erase(value);
    }
    return strncmp(action,"upload/",7) ? ESP_ERR_INVALID_ARG : upload(action+7,body);
}
