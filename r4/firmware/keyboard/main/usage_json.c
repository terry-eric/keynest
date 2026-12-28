#include "usage_json.h"
#include "panel.h"
#include <math.h>
#include <string.h>

// The right count with every field present once rules out unknown and repeated fields.
static bool fields(const cJSON *o, const char *const *names, int count) {
    if (!cJSON_IsObject(o) || cJSON_GetArraySize(o)!=count) return false;
    for (int i=0;i<count;++i) if (!cJSON_GetObjectItemCaseSensitive(o,names[i])) return false;
    return true;
}
static bool whole(const cJSON *v, double max, uint32_t *out) {
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble<0 || v->valuedouble>max ||
        floor(v->valuedouble)!=v->valuedouble) return false;
    *out=(uint32_t)v->valuedouble;
    return true;
}
static bool byte(const cJSON *o, const char *name, unsigned max, uint8_t *out) {
    uint32_t v;
    if (!whole(cJSON_GetObjectItemCaseSensitive(o,name),max,&v)) return false;
    *out=(uint8_t)v;
    return true;
}
static bool text(const cJSON *v, char *out, size_t size) {
    if (!cJSON_IsString(v) || strlen(v->valuestring)>=size) return false;
    strcpy(out,v->valuestring); // The caller has cleared the whole structure.
    return panel_text_valid(out,size);
}
static bool window(const cJSON *w, usage_card_t *c) {
    static const char *const names[]={"kind","used","left"};
    const cJSON *left=cJSON_GetObjectItemCaseSensitive(w,"left");
    uint8_t kind;
    if (!fields(w,names,3) || !byte(w,"kind",USAGE_KINDS-1,&kind) || c->window[kind].on) return false;
    usage_window_t *next=&c->window[kind];
    next->on=true;
    next->timed=!cJSON_IsNull(left);
    return byte(w,"used",100,&next->used) && (!next->timed || whole(left,31*86400,&next->left));
}
static bool activity(const cJSON *o, usage_card_t *out) {
    static const char *const names[]={"yesterday","totals","days"};
    const cJSON *yesterday=cJSON_GetObjectItemCaseSensitive(o,"yesterday"), *totals=cJSON_GetObjectItemCaseSensitive(o,"totals"),
        *days=cJSON_GetObjectItemCaseSensitive(o,"days");
    if (!fields(o,names,3) || !cJSON_IsBool(yesterday) || !cJSON_IsArray(totals) || cJSON_GetArraySize(totals)!=USAGE_TOTALS ||
        !cJSON_IsString(days)) return false;
    out->yesterday=cJSON_IsTrue(yesterday);
    for (int i=0;i<USAGE_TOTALS;++i) if (!text(cJSON_GetArrayItem(totals,i),out->total[i],sizeof(out->total[i]))) return false;
    const size_t count=strlen(days->valuestring);
    if (count<=(USAGE_WEEKS-1)*7 || count>USAGE_WEEKS*7) return false;
    for (size_t i=0;i<count;++i) {
        if (days->valuestring[i]<'0' || days->valuestring[i]>'4') return false;
        out->level[i]=days->valuestring[i]-'0';
    }
    out->days=(uint8_t)count;
    return true;
}
static bool card(const cJSON *o, usage_card_t *c) {
    static const char *const names[]={"name","ok","windows","activity"};
    const cJSON *windows=cJSON_GetObjectItemCaseSensitive(o,"windows"), *more=cJSON_GetObjectItemCaseSensitive(o,"activity"), *w;
    if (!fields(o,names,more?4:3) || !text(cJSON_GetObjectItemCaseSensitive(o,"name"),c->name,sizeof(c->name)) ||
        !cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(o,"ok")) || !cJSON_IsArray(windows)) return false;
    c->ok=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o,"ok"));
    cJSON_ArrayForEach(w,windows) if (!window(w,c)) return false;
    return !more || activity(more,c);
}
bool usage_parse(const cJSON *body, usage_t *out) {
    static const char *const names[]={"at","cards"};
    const cJSON *cards=cJSON_GetObjectItemCaseSensitive(body,"cards"), *item;
    memset(out,0,sizeof(*out));
    if (!fields(body,names,2) || !text(cJSON_GetObjectItemCaseSensitive(body,"at"),out->at,sizeof(out->at)) ||
        !cJSON_IsArray(cards) || cJSON_GetArraySize(cards)<1 || cJSON_GetArraySize(cards)>USAGE_CARDS) return false;
    cJSON_ArrayForEach(item,cards) if (!card(item,&out->card[out->cards++])) return false;
    return true;
}
