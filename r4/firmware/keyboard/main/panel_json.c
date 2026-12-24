#include "panel_json.h"
#include <math.h>
#include <string.h>

static bool byte_field(const cJSON *root, const char *name, unsigned max, uint8_t *out) {
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(root,name);
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble<0 ||
        v->valuedouble>max || floor(v->valuedouble)!=v->valuedouble) return false;
    *out=(uint8_t)v->valuedouble;
    return true;
}
static bool text_field(const cJSON *v, char *out, size_t size) {
    if (!cJSON_IsString(v) || strlen(v->valuestring)>=size) return false;
    strcpy(out,v->valuestring); // The caller clears the whole structure first.
    return true;
}
cJSON *panel_style_json(const panel_style_t *s, unsigned profile) {
    cJSON *json=cJSON_CreateObject();
    if (!json) return NULL;
    cJSON_AddNumberToObject(json,"profile",profile);
    cJSON_AddNumberToObject(json,"layout",s->layout);
    cJSON_AddNumberToObject(json,"theme",s->theme);
    cJSON_AddNumberToObject(json,"dim",s->dim);
    cJSON_AddNumberToObject(json,"show",s->show);
    cJSON *names=cJSON_AddArrayToObject(json,"names");
    if (names) for (unsigned i=0;i<4;++i) cJSON_AddItemToArray(names,cJSON_CreateString(s->names[i]));
    cJSON_AddStringToObject(json,"note",s->note);
    return json;
}
bool panel_style_parse(const cJSON *body, panel_style_t *out, uint8_t *profile) {
    static const char *const fields[]={"profile","layout","theme","dim","show","names","note"};
    enum { FIELDS=sizeof(fields)/sizeof(fields[0]) };
    // The right count with every field present once rules out unknown and repeated fields.
    if (!cJSON_IsObject(body) || cJSON_GetArraySize(body)!=FIELDS) return false;
    for (unsigned i=0;i<FIELDS;++i) if (!cJSON_GetObjectItemCaseSensitive(body,fields[i])) return false;
    memset(out,0,sizeof(*out));
    out->schema=1;
    const cJSON *names=cJSON_GetObjectItemCaseSensitive(body,"names");
    if (!byte_field(body,"profile",2,profile) || !byte_field(body,"layout",PANEL_LAYOUTS-1,&out->layout) ||
        !byte_field(body,"theme",PANEL_THEMES-1,&out->theme) || !byte_field(body,"dim",100,&out->dim) ||
        !byte_field(body,"show",PANEL_ALL,&out->show) || !cJSON_IsArray(names) || cJSON_GetArraySize(names)!=4 ||
        !text_field(cJSON_GetObjectItemCaseSensitive(body,"note"),out->note,sizeof(out->note))) return false;
    for (unsigned i=0;i<4;++i)
        if (!text_field(cJSON_GetArrayItem(names,i),out->names[i],sizeof(out->names[i]))) return false;
    return panel_style_valid(out);
}
