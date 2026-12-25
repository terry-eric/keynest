// The clock task on a simulated radio: every outcome, what it stores, when it tries again.
#include "../firmware/keyboard/main/clock_sync.c"
#include <setjmp.h>
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { printf("line %d: %s (step %d)\n",__LINE__,#x,at); exit(1); } } while (0)
#define T0 1800000000U // UTC when the simulated keyboard starts.
#define S(x) ((x)*SECOND)
static int64_t now;
static int at, held, wifi, handlers, joins, starts, stores, erased, scan_at, local_calls, power;
static uint32_t local_set, sntp;
static EventBits_t bits;
static bool connected, listening, recording, nvs_full, sntp_on, answered, prepared_netif;
static size_t internal=190000;
static char ssid[33], password[65];
static wifi_auth_mode_t threshold;
static net_saved_t flash;
static bool flash_used;
static jmp_buf end;
// The world outside: what the next connection does.
static enum { JOINS, WRONG, GONE, SILENT_DHCP, NO_INTERNET, FLAKY, DEAF, OLD_TIME } world;

int64_t esp_timer_get_time(void) { return now; }
time_t fake_time(void) { return world==OLD_TIME?5:(time_t)(T0+now/SECOND); }
void vTaskDelay(unsigned ms) { CHECK(!held); now+=ms*1000; }
int xSemaphoreTake(SemaphoreHandle_t m,unsigned ms) { (void)m; (void)ms; CHECK(!held); held=1; return 1; }
int xSemaphoreGive(SemaphoreHandle_t m) { (void)m; CHECK(held); held=0; return 1; }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (void*)1; }
EventGroupHandle_t xEventGroupCreate(void) { return (void*)1; }
EventBits_t xEventGroupSetBits(EventGroupHandle_t g,EventBits_t b) { (void)g; return bits|=b; }
EventBits_t xEventGroupClearBits(EventGroupHandle_t g,EventBits_t b) { (void)g; bits&=~b; return bits; }
EventBits_t xEventGroupWaitBits(EventGroupHandle_t g,EventBits_t b,int clear,int all,unsigned ms) { (void)g; CHECK(!clear && !all && !held); now+=bits&b?200000:(int64_t)ms*1000; return bits; }
int xTaskCreatePinnedToCore(void (*f)(void*),const char *n,unsigned stack,void *a,unsigned prio,TaskHandle_t *t,int core) { CHECK(f==run && n && stack>=4096 && !a && prio==1 && core==0); *t=(void*)1; return pdPASS; }
void xTaskNotifyGive(TaskHandle_t t) { CHECK(t && !held); }
size_t heap_caps_get_free_size(unsigned caps) { (void)caps; return internal; }
esp_err_t esp_netif_init(void) { CHECK(!prepared_netif); prepared_netif=true; return ESP_OK; }
esp_err_t esp_event_loop_create_default(void) { return ESP_OK; }
esp_err_t esp_event_handler_register(esp_event_base_t b,int32_t id,void (*h)(void*,esp_event_base_t,int32_t,void*),void *a) { (void)b; (void)id; (void)a; CHECK(h==on_event && ++handlers<=2); return ESP_OK; }
esp_netif_t *esp_netif_create_default_wifi_sta(void) { CHECK(!netif); return (void*)1; }
void esp_netif_destroy_default_wifi(void *n) { CHECK(n && !wifi); }
esp_err_t esp_wifi_init(const wifi_init_config_t *c) { CHECK(!wifi && !c->nvs_enable); wifi=1; return ESP_OK; }
esp_err_t esp_wifi_set_storage(int s) { CHECK(s==WIFI_STORAGE_RAM); return ESP_OK; }
esp_err_t esp_wifi_set_mode(int m) { CHECK(m==WIFI_MODE_STA); return ESP_OK; }
esp_err_t esp_wifi_start(void) { CHECK(wifi==1); wifi=2; ++starts; on_event(NULL,WIFI_EVENT,WIFI_EVENT_STA_START,NULL); return ESP_OK; }
esp_err_t esp_wifi_stop(void) { wifi=1; return ESP_OK; }
esp_err_t esp_wifi_deinit(void) { wifi=0; connected=false; return ESP_OK; }
esp_err_t esp_wifi_disconnect(void) { return ESP_OK; }
esp_err_t esp_wifi_set_max_tx_power(int8_t p) { CHECK(wifi==2 && p<=60); ++power; return ESP_OK; }
esp_err_t esp_wifi_set_config(int i,wifi_config_t *c) { CHECK(i==WIFI_IF_STA); memset(ssid,0,33); memset(password,0,65); memcpy(ssid,c->sta.ssid,32); memcpy(password,c->sta.password,64); threshold=c->sta.threshold.authmode; return ESP_OK; }
static void lose(uint8_t why) { wifi_event_sta_disconnected_t e={why}; on_event(NULL,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&e); }
esp_err_t esp_wifi_connect(void) {
    CHECK(wifi==2 && !held); ++joins;
    if (world==WRONG) lose(joins&1?15:204);
    else if (world==GONE) lose(201);
    else if (world==FLAKY && joins%3) lose(joins%3==1?202:2);
    else if (world==DEAF) (void)0;
    else { on_event(NULL,WIFI_EVENT,WIFI_EVENT_STA_CONNECTED,NULL); if (world!=SILENT_DHCP) { connected=true; on_event(NULL,IP_EVENT,IP_EVENT_STA_GOT_IP,NULL); } }
    return ESP_OK;
}
esp_err_t esp_wifi_scan_start(void *c,bool block) { CHECK(!c && block && wifi==2 && !held); now+=S(2); scan_at=0; return ESP_OK; }
esp_err_t esp_wifi_scan_get_ap_record(wifi_ap_record_t *r) {
    static const struct { const char *name; int8_t rssi; wifi_auth_mode_t mode; } air[]={{"Home",-60,WIFI_AUTH_WPA2_PSK},{"",-20,WIFI_AUTH_WPA2_PSK},{"Office",-50,WIFI_AUTH_WPA2_ENTERPRISE},{"Home",-40,WIFI_AUTH_WPA2_PSK},{"Guest",-70,WIFI_AUTH_OPEN},{"abcdefghijklmnopqrstuvwxyzabcdef",-80,WIFI_AUTH_WPA3_PSK}};
    if (scan_at==6) return ESP_FAIL;
    memset(r,0x55,sizeof(*r)); memset(r->ssid,0,33); strcpy((char*)r->ssid,air[scan_at].name); r->rssi=air[scan_at].rssi; r->authmode=air[scan_at++].mode;
    return ESP_OK;
}
esp_err_t esp_wifi_clear_ap_list(void) { return ESP_OK; }
esp_err_t esp_netif_sntp_init(const esp_sntp_config_t *c) { CHECK(connected && !sntp_on && c->num_of_servers==3); sntp_on=true; ++sntp; return ESP_OK; }
esp_err_t esp_netif_sntp_sync_wait(unsigned ms) { CHECK(sntp_on && !held); if (world==NO_INTERNET) { now+=(int64_t)ms*1000; return ESP_FAIL; } now+=SECOND; return ESP_OK; }
void esp_netif_sntp_deinit(void) { CHECK(sntp_on); sntp_on=false; }
esp_err_t nvs_open(const char *n,int mode,nvs_handle_t *h) { (void)mode; CHECK(!strcmp(n,"keynest_net")); *h=1; return ESP_OK; }
esp_err_t nvs_get_blob(nvs_handle_t h,const char *k,void *v,size_t *n) { (void)h; CHECK(!strcmp(k,"wifi")); if (!flash_used) return ESP_ERR_NVS_NOT_FOUND; CHECK(*n==sizeof(flash)); memcpy(v,&flash,*n); return ESP_OK; }
esp_err_t nvs_set_blob(nvs_handle_t h,const char *k,const void *v,size_t n) { (void)h; (void)k; CHECK(n==sizeof(flash)); if (nvs_full) return ESP_FAIL; memcpy(&flash,v,n); flash_used=true; ++stores; return ESP_OK; }
esp_err_t nvs_erase_key(nvs_handle_t h,const char *k) { (void)h; (void)k; ++erased; if (!flash_used) return ESP_ERR_NVS_NOT_FOUND; flash_used=false; return ESP_OK; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }
void recorder_snapshot(recorder_status_t *r) { memset(r,0,sizeof(*r)); r->state=recording?REC_RECORDING:REC_IDLE; }
bool audio_mic_used(void) { return listening; }
void app_set_local_time(uint32_t t) { CHECK(!held); local_set=t; ++local_calls; }

static esp_err_t command(const char *path,const char *text) { cJSON *b=cJSON_Parse(text); CHECK(b); esp_err_t e=clock_sync_command(path,b); cJSON_Delete(b); return e; }
#define JOIN(name,pass) "{\"ssid\":\"" name "\",\"password\":\"" pass "\",\"zone\":{\"offset\":28800,\"changes\":[]}}"
static void is(const char *step_name,const char *result_name,const char *name) {
    cJSON *j=clock_sync_json(); char *text=cJSON_PrintUnformatted(j);
    CHECK(!strstr(text,"12345678") && !strstr(text,"password\":"));
    if (strcmp(cJSON_GetObjectItem(j,"step")->valuestring,step_name) || strcmp(cJSON_GetObjectItem(j,"result")->valuestring,result_name) || strcmp(cJSON_GetObjectItem(j,"ssid")->valuestring,name)) { printf("step %d: %s\n",at,text); exit(1); }
    free(text); cJSON_Delete(j);
}
static bool near(unsigned ms,unsigned seconds) { return ms/1000>=seconds-1 && ms/1000<=seconds; }
// Called when the task waits. Each step checks the last outcome and prepares the next.
unsigned ulTaskNotifyTake(int clear,unsigned ms) {
    static int before;
    CHECK(clear && !held && !wifi && !netif && !sntp_on); // The radio is off whenever the task waits.
    CHECK(net_step_name(step)[0]=='i');
    const int step_now=at++;
    switch (step_now) {
    case 0: CHECK(ms==portMAX_DELAY && !starts); is("idle","none",""); // Nothing saved: the radio never starts by itself.
        CHECK(command("/api/wifi/sync","{}")==ESP_ERR_INVALID_STATE && command("/api/wifi/zone","{\"offset\":0,\"changes\":[]}")==ESP_ERR_INVALID_STATE);
        CHECK(command("/api/wifi/other","{}")==ESP_ERR_INVALID_ARG && command("/api/wifi/scan","{\"a\":1}")==ESP_ERR_INVALID_ARG && command("/api/wifi","{}")==ESP_ERR_INVALID_ARG);
        recording=true; CHECK(command("/api/wifi/scan","{}")==ESP_ERR_INVALID_STATE); recording=false; listening=true; CHECK(command("/api/wifi/scan","{}")==ESP_ERR_INVALID_STATE); listening=false;
        CHECK(command("/api/wifi/scan","{}")==ESP_OK); is("scan","none",""); CHECK(command("/api/wifi/scan","{}")==ESP_ERR_INVALID_STATE && command("/api/wifi/forget","{}")==ESP_ERR_INVALID_STATE); break;
    case 1: CHECK(found_count==4 && scans==1 && !strcmp(found[0].ssid,"Home") && found[0].rssi==-40 && found[0].lock==1 && found[1].lock==2 && found[2].lock==0 && strlen(found[3].ssid)==32);
        world=WRONG; joins=0; CHECK(command("/api/wifi",JOIN("Home","wrongpass"))==ESP_OK); is("join","none",""); break;
    case 2: is("idle","password",""); CHECK(joins==2 && !stores && !flash_used && ms==portMAX_DELAY && !wanted.password[0] && threshold==WIFI_AUTH_WPA_PSK); // Not kept.
        world=GONE; CHECK(command("/api/wifi",JOIN("Nowhere","12345678"))==ESP_OK); break;
    case 3: is("idle","missing",""); world=SILENT_DHCP; CHECK(command("/api/wifi",JOIN("Home","12345678"))==ESP_OK); before=now/SECOND; break;
    case 4: is("idle","address",""); CHECK(now/SECOND-before<25 && !stores); world=DEAF; CHECK(command("/api/wifi",JOIN("Home","12345678"))==ESP_OK); break;
    case 5: is("idle","failed",""); world=JOINS; internal=50000; before=starts; CHECK(command("/api/wifi",JOIN("Home","12345678"))==ESP_OK); break;
    case 6: is("idle","failed",""); CHECK(starts==before); internal=190000; nvs_full=true; CHECK(command("/api/wifi",JOIN("Home","12345678"))==ESP_OK); break;
    case 7: is("idle","failed",""); CHECK(!saved.schema && !local_calls); nvs_full=false; world=FLAKY; joins=0; CHECK(command("/api/wifi",JOIN("Home","12345678"))==ESP_OK); break;
    case 8: is("idle","ok","Home"); CHECK(joins==3 && stores==1 && !strcmp(password,"12345678") && local_calls==1 && local_set>=T0+28800+(now/SECOND)-2 && local_set<=T0+28800+now/SECOND);
        CHECK(near(ms,600)); before=starts; now+=S(600); break; // It wakes every ten minutes at most and does nothing.
    case 9: CHECK(starts==before && near(ms,600)); now+=S(43200); listening=true; break; // Twelve hours later there is a call.
    case 10: CHECK(starts==before && near(ms,30)); listening=false; now+=S(30); world=NO_INTERNET; break;
    case 11: is("idle","time","Home"); CHECK(starts==before+1 && near(ms,30)); now+=S(30); break;
    case 12: CHECK(near(ms,120)); now+=S(120); world=OLD_TIME; break; // Growing waits; a senseless time is not used.
    case 13: is("idle","time","Home"); CHECK(near(ms,600) && local_calls==1); world=JOINS; now+=S(600); break;
    case 14: is("idle","ok","Home"); CHECK(local_calls==2);
        { char zone[80]; sprintf(zone,"{\"offset\":0,\"changes\":[[%u,3600]]}",T0+(unsigned)(now/SECOND)+300); CHECK(command("/api/wifi/zone",zone)==ESP_OK && stores==2 && !strcmp(flash.password,"12345678")); }
        CHECK(command("/api/wifi/sync","{}")==ESP_OK); break;
    case 15: CHECK(local_calls==3 && local_set<=T0+now/SECOND && near(ms,301)); now+=(int64_t)ms*1000; break; // The clock is set again when summer time starts.
    case 16: CHECK(local_calls==4 && local_set>T0+now/SECOND+3590 && near(ms,600));
        world=JOINS; CHECK(command("/api/wifi",JOIN("Guest",""))==ESP_OK); break;
    case 17: is("idle","ok","Guest"); CHECK(threshold==WIFI_AUTH_OPEN && !password[0]);
        world=WRONG; CHECK(command("/api/wifi",JOIN("Home","wrongpass"))==ESP_OK); break;
    case 18: is("idle","password","Guest"); CHECK(!strcmp(flash.ssid,"Guest") && near(ms,30)); // A failed change keeps the old network.
        before=starts; CHECK(command("/api/wifi/forget","{}")==ESP_OK && erased==1 && !flash_used); is("idle","none",""); now+=S(90000); break;
    case 19: CHECK(ms==portMAX_DELAY && starts==before); CHECK(command("/api/wifi/forget","{}")==ESP_OK); longjmp(end,1);
    }
    return 1;
}
int main(void) {
    CHECK(!clock_sync_json() && clock_sync_command("/api/wifi/scan",NULL)==ESP_ERR_NOT_SUPPORTED); // The access point build.
    CHECK(clock_sync_start()==ESP_OK);
    if (!setjmp(end)) run(NULL);
    CHECK(power==starts);
    // After power on with a stored network: it starts by itself after three seconds.
    at=100; net_join_parse(cJSON_Parse(JOIN("Home","12345678")),&flash); flash_used=true; CHECK(clock_sync_start()==ESP_OK && saved.schema);
    flash.zone.offset=99999999; CHECK(clock_sync_start()==ESP_OK && !saved.schema); // Damaged.
    puts("PASS: Wi-Fi clock task: scan, join, every failure, retries, summer time, zone change, forget and radio always off afterwards");
    return 0;
}
