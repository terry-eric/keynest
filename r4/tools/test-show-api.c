// The keyboard side of the program library for tools/test-show.cjs: the real API, storage, controls
// and drawing on simulated flash. Input: a path and a JSON body on each line. Output: one JSON line.
#include "../firmware/keyboard/main/show_store.c"
#include "../firmware/keyboard/main/show_api.c"
#include <stdio.h>
#include <stdlib.h>
static uint8_t nor[SIZE];
static esp_partition_t area={sizeof(nor)};
static show_control_t control;
static show_prefs_t prefs[3];
static uint32_t now=3000, local;
static uint8_t profile;
static bool screen=true, recording;
static show_t show;
static show_host_t host;
static uint16_t canvas[SCENE_CANVAS/2];
static show_text_t texts[SHOW_STORE_WORDS];
static uint8_t bits[SHOW_STORE_WORDS][SHOW_WORD_BYTES], seen;
static show_days_t days;
static uint32_t days_done;
static bool mic;
static cJSON *lines;
esp_err_t esp_partition_register_external(void *chip,size_t at,size_t size,const char *label,int type,int subtype,const esp_partition_t **out) { (void)chip; (void)at; (void)size; (void)label; (void)type; (void)subtype; *out=&area; return ESP_OK; }
esp_err_t esp_partition_read(const esp_partition_t *p,size_t at,void *out,size_t n) { (void)p; if (at+n>sizeof(nor)) return ESP_FAIL; memcpy(out,nor+at,n); return ESP_OK; }
esp_err_t esp_partition_erase_range(const esp_partition_t *p,size_t at,size_t n) { (void)p; if (at%4096 || n%4096 || at+n>sizeof(nor)) return ESP_FAIL; memset(nor+at,255,n); return ESP_OK; }
esp_err_t esp_partition_write(const esp_partition_t *p,size_t at,const void *in,size_t n) { (void)p; if (at+n>sizeof(nor)) return ESP_FAIL; for (size_t i=0;i<n;++i) nor[at+i]&=((const uint8_t*)in)[i]; return ESP_OK; }
int64_t esp_timer_get_time(void) { return (int64_t)now*1000; }
int mbedtls_base64_decode(unsigned char *out,size_t capacity,size_t *used,const unsigned char *in,size_t n) {
    static const char set[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t pad=n && in[n-1]=='=' ? in[n-2]=='=' ? 2 : 1 : 0;
    if (n%4 || n/4*3-pad>capacity) return -1;
    *used=0;
    for (size_t i=0;i<n;i+=4) {
        uint32_t v=0;
        for (int k=0;k<4;++k) { const char *p=in[i+k]=='=' && i+k>=n-pad ? set : strchr(set,in[i+k]); if (!p) return -1; v=v<<6|(uint32_t)(p-set); }
        for (int k=2;k>=0 && *used<n/4*3-pad;--k) out[(*used)++]=(uint8_t)(v>>k*8);
    }
    return 0;
}
void recorder_snapshot(recorder_status_t *out) { memset(out,0,sizeof(*out)); out->state=recording?REC_ACTIVE:REC_IDLE; }
bool display_online(void) { return screen; }
void display_info(display_info_t *out) { memset(out,0,sizeof(*out)); strcpy(out->model,"SIMULATED"); out->baud=921600; out->fps=30; out->programs=true; }
unsigned app_show_current(uint8_t *serial) { *serial=control.serial; return control.playing; }
esp_err_t app_show_play(unsigned id) { if (id && !screen) return ESP_ERR_INVALID_STATE; show_control_play(&control,id,0,SHOW_BY_WEB,now); return ESP_OK; }
void app_show_redraw(void) { if (control.playing && !show_takes_keys(control.playing)) ++control.serial; }
uint8_t app_get_show(show_prefs_t *out) { *out=prefs[profile]; return profile; }
esp_err_t app_save_show(uint8_t id,const show_prefs_t *next) { if (id!=profile) return ESP_ERR_INVALID_STATE; prefs[id]=*next; return ESP_OK; }
void app_set_local_time(uint32_t seconds) { local=seconds-now/1000; }
uint32_t app_local_time(void) { return local?local+now/1000:0; }
bool audio_mic_used(void) { return mic; }
void app_show_stage(app_stage_t *out) { *out=(app_stage_t){.id=control.playing,.serial=control.serial,.day=control.day,.silent=control.origin==SHOW_BY_IDLE}; }
esp_err_t app_show_day(unsigned day) { if (!screen || !days.show[day]) return ESP_ERR_INVALID_STATE; show_control_day(&control,&days,day,show_store_media,now); return ESP_OK; }
void app_get_days(show_days_t *out) { *out=days; }
esp_err_t app_save_days(const show_days_t *next) { if (!show_days_valid(next)) return ESP_ERR_INVALID_ARG; days=*next; return ESP_OK; }
static void take(void *to,const char *line) { (void)to; cJSON_AddItemToArray(lines,cJSON_CreateString(line)); }
static int field(cJSON *body,const char *name,int otherwise) { cJSON *v=cJSON_GetObjectItemCaseSensitive(body,name); return cJSON_IsNumber(v)?v->valueint:otherwise; }
// Test-only actions: change the surroundings, or let time pass and return what was drawn.
static cJSON *test(const char *path,cJSON *body) {
    cJSON *out=cJSON_CreateObject();
    if (!strcmp(path,"/test/set")) { screen=field(body,"screen",screen); recording=field(body,"recording",recording); profile=field(body,"profile",profile); mic=field(body,"mic",mic); }
    if (!strcmp(path,"/test/run")) {
        static const uint32_t when[4];
        const uint32_t end=now+field(body,"ms",33);
        uint8_t down=field(body,"down",0), sent=0;
        lines=cJSON_AddArrayToObject(out,"lines");
        for (;now<end;now+=33) {
            static uint8_t last;
            show_input_t in={0};
            in.now=now; in.down=down; in.pressed=down&~last; in.online=screen; last=down;
            static uint32_t clock;
            if (app_local_time()!=clock) { clock=app_local_time(); show_control_days(&control,&days_done,&days,show_store_media,clock,!recording && !mic && screen,now); }
            sent=show_control_tick(&control,&prefs[profile],&in);
            if (!control.playing) continue;
            bool begin=seen!=control.serial;
            if (begin) { show_store_words(texts,bits); memcpy(host.words,texts,sizeof(host.words)); host.scene=control.day?show_day_scene(control.day-1,control.playing):0; show_start(&show,&host,control.playing,now,1); seen=control.serial; }
            show_frame(&show,now,341,begin?0:in.pressed,when);
        }
        cJSON_AddNumberToObject(out,"sent",sent);
    }
    return out;
}
int main(void) {
    static char line[4096];
    static uint16_t grid[2*SHOW_CELLS];
    memset(nor,255,sizeof(nor));
    host.send=take; host.media=show_store_media; host.read=show_store_read; host.grid=grid; host.canvas=canvas;
    for (int i=0;i<3;++i) show_prefs_defaults(&prefs[i]);
    show_days_defaults(&days);
    if (show_store_init()!=ESP_OK) return 1;
    while (fgets(line,sizeof(line),stdin)) {
        char *body=strchr(line,' ');
        if (body) *body++=0; else line[strcspn(line,"\r\n")]=0;
        cJSON *json=body?cJSON_Parse(body):NULL, *out;
        now+=5;
        if (!strncmp(line,"/test/",6)) out=test(line,json);
        else if (!strcmp(line,"/api/show")) out=app_show_json();
        else {
            esp_err_t err=json && !strncmp(line,"/api/show/",10) ? app_show_command(line,json) : ESP_ERR_INVALID_ARG;
            out=cJSON_CreateObject();
            cJSON_AddNumberToObject(out,"status",err==ESP_OK?200:err==ESP_ERR_INVALID_ARG?400:err==ESP_ERR_INVALID_STATE?409:503);
        }
        char *text=cJSON_PrintUnformatted(out);
        puts(text); fflush(stdout);
        free(text); cJSON_Delete(out); cJSON_Delete(json);
    }
    return 0;
}
