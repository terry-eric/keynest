#include "clock_net.h"
#include <math.h>
#include <string.h>

#define OFFSET_MAX (15*3600)
bool net_text_valid(const char *text, size_t most) {
    const uint8_t *s=(const uint8_t *)text;
    const size_t length=strlen(text);
    if (!length || length>most) return false;
    for (size_t i=0;i<length;) {
        const uint8_t c=s[i];
        const unsigned more=c<0x80?0:c>=0xc2 && c<0xe0?1:c>=0xe0 && c<0xf0?2:c>=0xf0 && c<0xf5?3:9;
        if (c<32 || c==127 || more==9 || i+more>=length) return false;
        for (unsigned j=1;j<=more;++j) if ((s[i+j]&0xc0)!=0x80) return false;
        if ((c==0xe0 && s[i+1]<0xa0) || (c==0xed && s[i+1]>=0xa0) || (c==0xf0 && s[i+1]<0x90) || (c==0xf4 && s[i+1]>=0x90)) return false;
        i+=more+1;
    }
    return true;
}
static bool offset_valid(int32_t v) { return v>=-OFFSET_MAX && v<=OFFSET_MAX; }
bool net_zone_valid(const net_zone_t *z) {
    if (!offset_valid(z->offset)) return false;
    bool ended=false;
    for (unsigned i=0;i<NET_CHANGES;++i) {
        if (!z->at[i]) { ended=true; if (z->after[i]) return false; continue; }
        if (ended || (i && z->at[i]<=z->at[i-1]) || !offset_valid(z->after[i])) return false;
    }
    return true;
}
static bool password_valid(const char *text) {
    const size_t n=strlen(text);
    if (!n) return true; // An open network.
    if (n<8 || n>64) return false;
    for (size_t i=0;i<n;++i) {
        const char c=text[i];
        if (c<32 || c>126) return false;
        if (n==64 && !((c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F'))) return false; // 64 characters are the key itself.
    }
    return true;
}
bool net_saved_valid(const net_saved_t *s) {
    return s->schema==1 && memchr(s->ssid,0,sizeof(s->ssid)) && memchr(s->password,0,sizeof(s->password)) &&
        net_text_valid(s->ssid,32) && password_valid(s->password) && net_zone_valid(&s->zone);
}
uint32_t net_zone_local(const net_zone_t *z, uint32_t utc) {
    int32_t offset=z->offset;
    for (unsigned i=0;i<NET_CHANGES && z->at[i] && z->at[i]<=utc;++i) offset=z->after[i];
    return utc+offset;
}
uint32_t net_zone_next(const net_zone_t *z, uint32_t utc) {
    for (unsigned i=0;i<NET_CHANGES && z->at[i];++i) if (z->at[i]>utc) return z->at[i];
    return 0;
}
unsigned net_wait(unsigned failures, uint32_t until_change) {
    static const uint16_t retry[]={30,120,600,3600};
    if (failures) return retry[failures>4?3:failures-1];
    return until_change && until_change<12*3600 ? until_change+2 : 12*3600;
}
net_result_t net_reason(uint8_t reason) {
    switch (reason) {
        case 201: case 212: return NET_MISSING; // No such network, or too weak.
        case 14: case 15: case 23: case 202: case 204: case 210: case 211: return NET_PASSWORD;
        default: return NET_FAILED;
    }
}
bool net_add(net_found_t list[NET_LIST], unsigned *count, const char *ssid, int8_t rssi, uint8_t lock) {
    if (!net_text_valid(ssid,32)) return false; // Hidden, or a name that JSON cannot carry.
    unsigned n=*count, at=0;
    for (unsigned i=0;i<n;++i) if (!strcmp(list[i].ssid,ssid)) {
        if (list[i].rssi>=rssi) return false;
        memmove(&list[i],&list[i+1],(n-i-1)*sizeof(*list)); // One network can have several stations.
        --n;
        break;
    }
    while (at<n && list[at].rssi>=rssi) ++at;
    if (at==NET_LIST) { *count=n; return false; }
    if (n==NET_LIST) --n;
    memmove(&list[at+1],&list[at],(n-at)*sizeof(*list));
    memset(&list[at],0,sizeof(*list));
    strcpy(list[at].ssid,ssid);
    list[at].rssi=rssi; list[at].lock=lock;
    *count=n+1;
    return true;
}
static bool whole(const cJSON *v, double low, double high) {
    return cJSON_IsNumber(v) && isfinite(v->valuedouble) && v->valuedouble>=low && v->valuedouble<=high && floor(v->valuedouble)==v->valuedouble;
}
bool net_zone_parse(const cJSON *json, net_zone_t *out) {
    const cJSON *offset=cJSON_GetObjectItemCaseSensitive(json,"offset"), *changes=cJSON_GetObjectItemCaseSensitive(json,"changes");
    if (!cJSON_IsObject(json) || cJSON_GetArraySize(json)!=2 || !whole(offset,-OFFSET_MAX,OFFSET_MAX) || !cJSON_IsArray(changes) ||
        cJSON_GetArraySize(changes)>NET_CHANGES) return false;
    memset(out,0,sizeof(*out));
    out->offset=(int32_t)offset->valuedouble;
    unsigned i=0;
    for (const cJSON *item=changes->child;item;item=item->next,++i) {
        const cJSON *at=item->child, *after=at?at->next:NULL;
        if (!cJSON_IsArray(item) || cJSON_GetArraySize(item)!=2 || !whole(at,1,UINT32_MAX) || !whole(after,-OFFSET_MAX,OFFSET_MAX)) return false;
        out->at[i]=(uint32_t)at->valuedouble; out->after[i]=(int32_t)after->valuedouble;
    }
    return net_zone_valid(out);
}
bool net_join_parse(const cJSON *body, net_saved_t *out) {
    const cJSON *ssid=cJSON_GetObjectItemCaseSensitive(body,"ssid"), *password=cJSON_GetObjectItemCaseSensitive(body,"password");
    if (!cJSON_IsObject(body) || cJSON_GetArraySize(body)!=3 || !cJSON_IsString(ssid) || !cJSON_IsString(password) ||
        strlen(ssid->valuestring)>=sizeof(out->ssid) || strlen(password->valuestring)>=sizeof(out->password)) return false;
    memset(out,0,sizeof(*out));
    out->schema=1;
    strcpy(out->ssid,ssid->valuestring); strcpy(out->password,password->valuestring);
    return net_zone_parse(cJSON_GetObjectItemCaseSensitive(body,"zone"),&out->zone) && net_saved_valid(out);
}
void net_zone_json(cJSON *out, const net_zone_t *z) {
    cJSON_AddNumberToObject(out,"offset",z->offset);
    cJSON *changes=cJSON_AddArrayToObject(out,"changes");
    for (unsigned i=0;changes && i<NET_CHANGES && z->at[i];++i) {
        const double pair[2]={z->at[i],z->after[i]};
        cJSON_AddItemToArray(changes,cJSON_CreateDoubleArray(pair,2));
    }
}
const char *net_step_name(net_step_t step) {
    static const char *const names[]={"idle","scan","join","time"};
    return names[step];
}
const char *net_result_name(net_result_t result) {
    static const char *const names[]={"none","ok","missing","password","address","time","failed"};
    return names[result];
}
