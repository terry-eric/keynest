#include "../firmware/keyboard/main/panel_json.h"
#include <assert.h>
#include <stdlib.h>
static bool parse(const char *text, panel_style_t *style, uint8_t *profile) {
    cJSON *json=cJSON_Parse(text);
    bool ok=panel_style_parse(json,style,profile);
    cJSON_Delete(json);
    return ok;
}
#define BODY(profile,layout,theme,dim,show,names,note) "{\"profile\":" profile ",\"layout\":" layout ",\"theme\":" theme ",\"dim\":" dim ",\"show\":" show ",\"names\":" names ",\"note\":" note "}"
#define NAMES "[\"COPY\",\"\",\"12345678\",\"A B\"]"
int main(void) {
    panel_style_t style, again; uint8_t profile=9;
    assert(parse(BODY("2","3","4","55","5",NAMES,"\"BACK AT 14:00\""),&style,&profile));
    assert(profile==2 && style.layout==3 && style.theme==4 && style.dim==55 && style.show==5);
    assert(!strcmp(style.names[2],"12345678") && !style.names[1][0] && !strcmp(style.note,"BACK AT 14:00"));
    cJSON *json=panel_style_json(&style,2);
    assert(panel_style_parse(json,&again,&profile) && !memcmp(&style,&again,sizeof style));
    cJSON_Delete(json);
    static const char *const bad[]={
        "[]","{}",
        BODY("3","0","0","50","7",NAMES,"\"\""),BODY("0","4","0","50","7",NAMES,"\"\""),
        BODY("0","0","5","50","7",NAMES,"\"\""),BODY("0","0","0","9","7",NAMES,"\"\""),
        BODY("0","0","0","101","7",NAMES,"\"\""),BODY("0","0","0","50","8",NAMES,"\"\""),
        BODY("0","0.5","0","50","7",NAMES,"\"\""),BODY("0","-1","0","50","7",NAMES,"\"\""),
        BODY("0","\"0\"","0","50","7",NAMES,"\"\""),BODY("0","0","0","50","7","[\"\",\"\",\"\"]","\"\""),
        BODY("0","0","0","50","7","[\"\",\"\",\"\",1]","\"\""),BODY("0","0","0","50","7","[\"123456789\",\"\",\"\",\"\"]","\"\""),
        BODY("0","0","0","50","7",NAMES,"\"12345678901234567\""),BODY("0","0","0","50","7",NAMES,"\"\\u4e2d\""),
        BODY("0","0","0","50","7",NAMES,"\"a\\\"b\""),BODY("0","0","0","50","7",NAMES,"\"a\\\\b\""),
        BODY("0","0","0","50","7",NAMES,"null"),
        "{\"profile\":0,\"layout\":0,\"theme\":0,\"dim\":50,\"show\":7,\"names\":" NAMES ",\"extra\":1}",
        "{\"profile\":0,\"layout\":0,\"theme\":0,\"dim\":50,\"show\":7,\"names\":" NAMES ",\"note\":\"\",\"extra\":1}",
        "{\"profile\":0,\"profile\":0,\"layout\":0,\"theme\":0,\"dim\":50,\"show\":7,\"names\":" NAMES "}"};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;i++)
        if (parse(bad[i],&style,&profile)) { printf("accepted: %s\n",bad[i]); return 1; }
    puts("PASS: screen settings round trip and strict field, range and text checks");
    return 0;
}
