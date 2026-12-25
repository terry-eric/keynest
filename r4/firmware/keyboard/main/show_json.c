#include "show_json.h"
#include <math.h>
#include <string.h>

static bool byte_of(const cJSON *v, unsigned max, uint8_t *out) {
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble<0 || v->valuedouble>max || floor(v->valuedouble)!=v->valuedouble) return false;
    *out=(uint8_t)v->valuedouble;
    return true;
}
static void add_bytes(cJSON *out, const char *name, const uint8_t *values, unsigned count) {
    cJSON *list=cJSON_AddArrayToObject(out,name);
    if (list) for (unsigned i=0;i<count;++i) cJSON_AddItemToArray(list,cJSON_CreateNumber(values[i]));
}
static bool bytes_of(const cJSON *body, const char *name, uint8_t *out, unsigned count) {
    const cJSON *list=cJSON_GetObjectItemCaseSensitive(body,name);
    if (!cJSON_IsArray(list) || cJSON_GetArraySize(list)!=(int)count) return false;
    for (unsigned i=0;i<count;++i) if (!byte_of(cJSON_GetArrayItem(list,i),255,&out[i])) return false;
    return true;
}
void show_prefs_json(cJSON *out, const show_prefs_t *p, unsigned profile) {
    cJSON_AddNumberToObject(out,"profile",profile);
    add_bytes(out,"keys",p->keys,4);
    cJSON_AddNumberToObject(out,"idle",p->idle);
    cJSON_AddNumberToObject(out,"minutes",p->minutes);
    cJSON_AddNumberToObject(out,"seconds",p->seconds);
    cJSON_AddNumberToObject(out,"button",p->button);
}
bool show_prefs_parse(const cJSON *body, show_prefs_t *out, uint8_t *profile) {
    static const char *const fields[]={"profile","idle","minutes","seconds","button"};
    uint8_t *const values[]={profile,&out->idle,&out->minutes,&out->seconds,&out->button};
    memset(out,0,sizeof(*out));
    out->schema=1;
    // The right count with every field present once rules out unknown and repeated fields.
    if (!cJSON_IsObject(body) || cJSON_GetArraySize(body)!=6) return false;
    for (int i=0;i<5;++i) if (!byte_of(cJSON_GetObjectItemCaseSensitive(body,fields[i]),i?255:2,values[i])) return false;
    return bytes_of(body,"keys",out->keys,4) && show_prefs_valid(out);
}
static const char *const day_fields[]={"volume","hourly","from","to","seconds"};
void show_days_json(cJSON *out, const show_days_t *d) {
    const uint8_t values[]={d->volume,d->hourly,d->from,d->to,d->seconds};
    for (int i=0;i<5;++i) cJSON_AddNumberToObject(out,day_fields[i],values[i]);
    add_bytes(out,"show",d->show,DAY_COUNT); add_bytes(out,"sound",d->sound,DAY_COUNT);
    add_bytes(out,"month",d->month,DAY_OWN); add_bytes(out,"date",d->date,DAY_OWN);
    uint8_t mine[DAY_COUNT];
    for (unsigned i=0;i<DAY_COUNT;++i) mine[i]=d->mine>>i&1;
    add_bytes(out,"mine",mine,DAY_COUNT);
}
bool show_days_parse(const cJSON *body, show_days_t *out) {
    uint8_t *const values[]={&out->volume,&out->hourly,&out->from,&out->to,&out->seconds};
    const bool choice=cJSON_HasObjectItem(body,"mine");
    uint8_t mine[DAY_COUNT];
    const uint32_t before=out->mine;
    memset(out,0,sizeof(*out));
    out->schema=1;
    if (!cJSON_IsObject(body) || cJSON_GetArraySize(body)!=9+choice) return false; // Again: every field exactly once.
    if (!choice) out->mine=before; // Older pages do not know the clips of the days.
    else if (!bytes_of(body,"mine",mine,DAY_COUNT)) return false;
    else for (unsigned i=0;i<DAY_COUNT;++i) { if (mine[i]>1) return false; out->mine|=(uint32_t)mine[i]<<i; }
    for (int i=0;i<5;++i) if (!byte_of(cJSON_GetObjectItemCaseSensitive(body,day_fields[i]),255,values[i])) return false;
    return bytes_of(body,"show",out->show,DAY_COUNT) && bytes_of(body,"sound",out->sound,DAY_COUNT) &&
        bytes_of(body,"month",out->month,DAY_OWN) && bytes_of(body,"date",out->date,DAY_OWN) && show_days_valid(out);
}
