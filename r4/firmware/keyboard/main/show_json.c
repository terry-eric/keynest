#include "show_json.h"
#include <math.h>
#include <string.h>

static bool byte_of(const cJSON *v, unsigned max, uint8_t *out) {
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble<0 || v->valuedouble>max || floor(v->valuedouble)!=v->valuedouble) return false;
    *out=(uint8_t)v->valuedouble;
    return true;
}
void show_prefs_json(cJSON *out, const show_prefs_t *p, unsigned profile) {
    cJSON_AddNumberToObject(out,"profile",profile);
    cJSON *keys=cJSON_AddArrayToObject(out,"keys");
    if (keys) for (int i=0;i<4;++i) cJSON_AddItemToArray(keys,cJSON_CreateNumber(p->keys[i]));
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
    const cJSON *keys=cJSON_GetObjectItemCaseSensitive(body,"keys");
    if (!cJSON_IsArray(keys) || cJSON_GetArraySize(keys)!=4) return false;
    for (int i=0;i<4;++i) if (!byte_of(cJSON_GetArrayItem(keys,i),255,&out->keys[i])) return false;
    return show_prefs_valid(out);
}
