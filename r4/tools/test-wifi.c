// Reads one request in each line and answers with one line, for r4/tools/test-wifi.py.
#include "clock_net.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print(cJSON *json) { char *text=cJSON_PrintUnformatted(json); puts(text); free(text); cJSON_Delete(json); }
static void fixed(void) {
    // Wait: quick at first, hourly at the end; a coming change brings the next attempt forward.
    assert(net_wait(1,0)==30 && net_wait(2,0)==120 && net_wait(3,0)==600 && net_wait(4,0)==3600 && net_wait(99,5)==3600);
    assert(net_wait(0,0)==43200 && net_wait(0,50000)==43200 && net_wait(0,100)==102);
    assert(net_reason(201)==NET_MISSING && net_reason(15)==NET_PASSWORD && net_reason(202)==NET_PASSWORD && net_reason(204)==NET_PASSWORD && net_reason(8)==NET_FAILED);
    // The list: strongest first, one line for each name, nothing that JSON cannot carry.
    net_found_t list[NET_LIST];
    unsigned n=0;
    assert(net_add(list,&n,"b",-60,1) && net_add(list,&n,"a",-50,1) && net_add(list,&n,"c",-70,0) && n==3);
    assert(!net_add(list,&n,"b",-65,1) && net_add(list,&n,"b",-40,2) && n==3);
    assert(!strcmp(list[0].ssid,"b") && list[0].lock==2 && !strcmp(list[1].ssid,"a") && !strcmp(list[2].ssid,"c"));
    assert(!net_add(list,&n,"",-10,0) && !net_add(list,&n,"\xff\xfe",-10,0) && !net_add(list,&n,"a\nb",-10,0) && !net_add(list,&n,"\xe5\xae",-10,0) && n==3);
    assert(net_add(list,&n,"\xe5\xae\xb6",-45,1) && n==4 && !strcmp(list[1].ssid,"\xe5\xae\xb6"));
    for (int i=0;i<40;++i) { char name[8]; sprintf(name,"n%d",i); net_add(list,&n,name,(int8_t)(-90+i),1); assert(n<=NET_LIST); }
    assert(n==NET_LIST && !strcmp(list[0].ssid,"b"));
    for (unsigned i=1;i<n;++i) assert(list[i].rssi<=list[i-1].rssi);
    assert(net_add(list,&n,"n39",-1,1) && n==NET_LIST && !strcmp(list[0].ssid,"n39"));
    // A damaged note in the settings is not used.
    net_saved_t s={1,"home","12345678",{28800,{0},{0}}};
    assert(net_saved_valid(&s));
    s.schema=0; assert(!net_saved_valid(&s)); s.schema=1;
    memset(s.ssid,'x',sizeof(s.ssid)); assert(!net_saved_valid(&s)); strcpy(s.ssid,"home");
    memset(s.password,'x',sizeof(s.password)); assert(!net_saved_valid(&s)); strcpy(s.password,"");
    assert(net_saved_valid(&s));
    s.zone.at[1]=5; assert(!net_saved_valid(&s)); s.zone.at[1]=0; s.zone.after[2]=60; assert(!net_saved_valid(&s));
    for (int i=NET_IDLE;i<=NET_ASK;++i) assert(net_step_name((net_step_t)i)[0]);
    for (int i=NET_NONE;i<=NET_FAILED;++i) assert(net_result_name((net_result_t)i)[0]);
}
int main(void) {
    static char line[65536];
    fixed();
    while (fgets(line,sizeof(line),stdin)) {
        cJSON *in=cJSON_Parse(line), *out=cJSON_CreateObject();
        cJSON *join=cJSON_GetObjectItemCaseSensitive(in,"join"), *times=cJSON_GetObjectItemCaseSensitive(in,"times");
        net_saved_t s;
        const bool ok=net_join_parse(join,&s);
        cJSON_AddBoolToObject(out,"ok",ok);
        if (ok) {
            cJSON_AddStringToObject(out,"ssid",s.ssid); cJSON_AddNumberToObject(out,"password",strlen(s.password));
            net_zone_json(cJSON_AddObjectToObject(out,"zone"),&s.zone);
            cJSON *local=cJSON_AddArrayToObject(out,"local"), *next=cJSON_AddArrayToObject(out,"next");
            for (cJSON *t=times?times->child:NULL;t;t=t->next) {
                const uint32_t utc=(uint32_t)t->valuedouble;
                cJSON_AddItemToArray(local,cJSON_CreateNumber(net_zone_local(&s.zone,utc)));
                cJSON_AddItemToArray(next,cJSON_CreateNumber(net_zone_next(&s.zone,utc)));
            }
        }
        print(out);
        cJSON_Delete(in);
    }
    return 0;
}
