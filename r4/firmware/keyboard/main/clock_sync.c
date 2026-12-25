#include "clock_sync.h"
#include "app.h"
#include "clock_net.h"
#include "recorder.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SECOND 1000000LL
#define TX_POWER 52       // 13 dBm in steps of 0.25: the screen and the speaker use the same supply.
#define MEMORY 100000     // The radio needs about 60 KB of internal memory while it is on.
#define FIRST_UTC 1766620800U // 2025-12-25. An earlier answer is wrong.
enum { STARTED=1, LINKED=2, ADDRESS=4, LOST=8 };
enum { DO_SCAN=1, DO_JOIN=2, DO_SYNC=4 };
static const char *TAG="clock";
static SemaphoreHandle_t mutex; // Guards everything below, up to the radio.
static net_saved_t saved, wanted; // wanted is stored only after it worked.
static net_found_t found[NET_LIST];
static unsigned found_count, scans, todo;
static net_step_t step;
static net_result_t result;
static int64_t synced;
static TaskHandle_t task;
// The radio, used by the task and its event handler only.
static EventGroupHandle_t events;
static esp_netif_t *netif;
static volatile uint8_t reason;

static void lock(void) { xSemaphoreTake(mutex,portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(mutex); }
static void show_step(net_step_t next) { lock(); step=next; unlock(); }
static esp_err_t store(const net_saved_t *next) { // NULL: forget.
    nvs_handle_t h;
    esp_err_t err=nvs_open("keynest_net",NVS_READWRITE,&h);
    if (err!=ESP_OK) return err;
    err=next ? nvs_set_blob(h,"wifi",next,sizeof(*next)) : nvs_erase_key(h,"wifi");
    if (err==ESP_ERR_NVS_NOT_FOUND) err=ESP_OK;
    if (err==ESP_OK) err=nvs_commit(h);
    nvs_close(h);
    return err;
}
static void on_event(void *unused, esp_event_base_t base, int32_t id, void *data) {
    (void)unused;
    if (base==IP_EVENT) { if (id==IP_EVENT_STA_GOT_IP) xEventGroupSetBits(events,ADDRESS); return; }
    if (id==WIFI_EVENT_STA_START) xEventGroupSetBits(events,STARTED);
    if (id==WIFI_EVENT_STA_CONNECTED) xEventGroupSetBits(events,LINKED);
    if (id==WIFI_EVENT_STA_DISCONNECTED) { reason=((wifi_event_sta_disconnected_t *)data)->reason; xEventGroupSetBits(events,LOST); }
}
static void radio_off(void) {
    esp_wifi_disconnect();
    esp_wifi_stop();
    esp_wifi_deinit();
    if (netif) esp_netif_destroy_default_wifi(netif);
    netif=NULL;
}
static bool radio_on(void) {
    static bool prepared;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<MEMORY) return false;
    if (!prepared) {
        if (esp_netif_init()!=ESP_OK || esp_event_loop_create_default()!=ESP_OK ||
            esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,on_event,NULL)!=ESP_OK ||
            esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,on_event,NULL)!=ESP_OK) return false;
        prepared=true;
    }
    netif=esp_netif_create_default_wifi_sta();
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable=0; // The driver would store the password a second time.
    xEventGroupClearBits(events,0xff);
    if (esp_wifi_init(&init)==ESP_OK && esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK &&
        esp_wifi_start()==ESP_OK && (xEventGroupWaitBits(events,STARTED,pdFALSE,pdFALSE,pdMS_TO_TICKS(3000))&STARTED)) {
        esp_wifi_set_max_tx_power(TX_POWER);
        return true;
    }
    radio_off();
    return false;
}
static void scan(void) {
    net_found_t *list=calloc(NET_LIST,sizeof(*list));
    wifi_ap_record_t *record=malloc(sizeof(*record));
    unsigned count=0;
    if (list && record && radio_on()) {
        if (esp_wifi_scan_start(NULL,true)==ESP_OK) {
            while (esp_wifi_scan_get_ap_record(record)==ESP_OK) {
                const wifi_auth_mode_t a=record->authmode;
                const bool open=a==WIFI_AUTH_OPEN || a==WIFI_AUTH_OWE;
                const bool usable=open || a==WIFI_AUTH_WPA_PSK || a==WIFI_AUTH_WPA2_PSK || a==WIFI_AUTH_WPA_WPA2_PSK || a==WIFI_AUTH_WPA3_PSK || a==WIFI_AUTH_WPA2_WPA3_PSK;
                char name[33]={0};
                memcpy(name,record->ssid,32);
                net_add(list,&count,name,record->rssi,open?0:usable?1:2);
            }
            esp_wifi_clear_ap_list();
        }
        radio_off();
    }
    lock();
    if (list) memcpy(found,list,sizeof(found));
    found_count=count; ++scans;
    unlock();
    free(record); free(list);
}
static net_result_t join(const net_saved_t *s) {
    wifi_config_t c={0};
    memcpy(c.sta.ssid,s->ssid,strlen(s->ssid));
    memcpy(c.sta.password,s->password,strlen(s->password));
    c.sta.scan_method=WIFI_ALL_CHANNEL_SCAN;
    c.sta.sort_method=WIFI_CONNECT_AP_BY_SIGNAL;
    c.sta.threshold.authmode=s->password[0]?WIFI_AUTH_WPA_PSK:WIFI_AUTH_OPEN; // Never sends a saved network's data in the open.
    c.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
    c.sta.pmf_cfg.capable=true;
    if (esp_wifi_set_config(WIFI_IF_STA,&c)!=ESP_OK) return NET_FAILED;
    const int64_t end=esp_timer_get_time()+18*SECOND;
    net_result_t last=NET_FAILED;
    for (unsigned refused=0;;) {
        const int64_t left=(end-esp_timer_get_time())/1000;
        if (left<=0) return last;
        xEventGroupClearBits(events,LINKED|ADDRESS|LOST);
        if (esp_wifi_connect()!=ESP_OK) return NET_FAILED;
        const EventBits_t bits=xEventGroupWaitBits(events,ADDRESS|LOST,pdFALSE,pdFALSE,pdMS_TO_TICKS(left));
        if (bits&ADDRESS) return NET_OK;
        if (!(bits&LOST)) return bits&LINKED ? NET_ADDRESS : last;
        last=net_reason(reason);
        ESP_LOGW(TAG,"Not connected, reason %u",reason);
        if (last!=NET_FAILED && ++refused==2) return last; // A second try, because the first can fail by chance.
        vTaskDelay(pdMS_TO_TICKS(400));
    }
}
static bool ask(uint32_t *utc) {
    esp_sntp_config_t config=ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(3,ESP_SNTP_SERVER_LIST("pool.ntp.org","time.google.com","time.cloudflare.com"));
    if (esp_netif_sntp_init(&config)!=ESP_OK) return false;
    const bool answered=esp_netif_sntp_sync_wait(pdMS_TO_TICKS(12000))==ESP_OK;
    const time_t now=time(NULL);
    esp_netif_sntp_deinit();
    if (!answered || now<(time_t)FIRST_UTC || now>=(time_t)4102444800LL) return false;
    *utc=(uint32_t)now;
    return true;
}
static net_result_t set_clock(const net_saved_t *use, bool keep, uint32_t *utc) {
    show_step(NET_JOIN);
    if (!radio_on()) return NET_FAILED;
    net_result_t r=join(use);
    if (r==NET_OK) {
        if (keep) {
            if (store(use)!=ESP_OK) r=NET_FAILED;
            else { lock(); saved=*use; unlock(); }
        }
        show_step(NET_ASK);
        if (r==NET_OK && ask(utc)) {
            net_zone_t zone;
            lock(); zone=saved.zone; unlock();
            app_set_local_time(net_zone_local(&zone,*utc));
        } else if (r==NET_OK) r=NET_TIME;
    }
    radio_off();
    return r;
}
// A call or a recording comes first.
static bool quiet(void) {
    recorder_status_t rec;
    recorder_snapshot(&rec);
    return (rec.state==REC_IDLE || rec.state==REC_ERROR) && !audio_mic_used();
}
static void run(void *unused) {
    (void)unused;
    unsigned failures=0;
    int64_t next=esp_timer_get_time()+3*SECOND; // The screen and USB start first.
    for (;;) {
        lock();
        const unsigned jobs=todo;
        todo=0;
        net_saved_t use=jobs&DO_JOIN?wanted:saved;
        unlock();
        const bool due=use.schema && esp_timer_get_time()>=next;
        if (jobs&DO_SCAN) scan();
        if (jobs&(DO_JOIN|DO_SYNC) || (due && quiet())) {
            uint32_t utc=0;
            const net_result_t r=use.schema?set_clock(&use,jobs&DO_JOIN,&utc):NET_NONE;
            failures=r==NET_OK?0:failures+1;
            lock();
            const uint32_t change=utc?net_zone_next(&saved.zone,utc):0;
            result=r;
            if (r==NET_OK) synced=esp_timer_get_time();
            memset(&wanted,0,sizeof(wanted));
            unlock();
            next=esp_timer_get_time()+net_wait(failures,change?change-utc:0)*SECOND;
        } else if (due) next=esp_timer_get_time()+30*SECOND;
        memset(&use,0,sizeof(use));
        lock();
        if (!todo) step=NET_IDLE;
        const bool more=todo, known=saved.schema;
        unlock();
        int64_t left=(next-esp_timer_get_time())/1000;
        if (left>600000) left=600000;
        if (!more) ulTaskNotifyTake(pdTRUE,known?pdMS_TO_TICKS(left>0?left:1):portMAX_DELAY);
    }
}
esp_err_t clock_sync_start(void) {
    mutex=xSemaphoreCreateMutex(); events=xEventGroupCreate();
    if (!mutex || !events) return ESP_ERR_NO_MEM;
    nvs_handle_t h;
    size_t bytes=sizeof(saved);
    if (nvs_open("keynest_net",NVS_READONLY,&h)==ESP_OK) {
        if (nvs_get_blob(h,"wifi",&saved,&bytes)!=ESP_OK || bytes!=sizeof(saved) || !net_saved_valid(&saved)) memset(&saved,0,sizeof(saved));
        nvs_close(h);
    }
    return xTaskCreatePinnedToCore(run,"keypad-clock",5120,NULL,1,&task,0)==pdPASS?ESP_OK:ESP_ERR_NO_MEM;
}
cJSON *clock_sync_json(void) {
    if (!task) return NULL;
    cJSON *json=cJSON_CreateObject();
    if (!json) return NULL;
    lock();
    cJSON_AddStringToObject(json,"step",net_step_name(step));
    cJSON_AddStringToObject(json,"result",net_result_name(result));
    cJSON_AddStringToObject(json,"ssid",saved.ssid);
    cJSON_AddNumberToObject(json,"synced",synced?(double)((esp_timer_get_time()-synced)/SECOND):-1); // Seconds ago.
    cJSON *zone=saved.schema?cJSON_AddObjectToObject(json,"zone"):NULL;
    if (zone) net_zone_json(zone,&saved.zone);
    cJSON_AddNumberToObject(json,"scans",scans);
    cJSON *networks=cJSON_AddArrayToObject(json,"networks");
    for (unsigned i=0;networks && i<found_count;++i) {
        cJSON *item=cJSON_CreateObject();
        if (!item) break;
        cJSON_AddStringToObject(item,"ssid",found[i].ssid);
        cJSON_AddNumberToObject(item,"rssi",found[i].rssi);
        cJSON_AddNumberToObject(item,"lock",found[i].lock);
        cJSON_AddItemToArray(networks,item);
    }
    unlock();
    return json;
}
esp_err_t clock_sync_command(const char *path, cJSON *body) {
    if (!task) return ESP_ERR_NOT_SUPPORTED;
    const char *action=path+strlen("/api/wifi");
    net_saved_t next;
    net_zone_t zone;
    unsigned job=0;
    esp_err_t err=ESP_OK;
    if (!*action) { if (!net_join_parse(body,&next)) return ESP_ERR_INVALID_ARG; job=DO_JOIN; }
    else if (!strcmp(action,"/zone")) { if (!net_zone_parse(body,&zone)) return ESP_ERR_INVALID_ARG; }
    else if (cJSON_GetArraySize(body)) return ESP_ERR_INVALID_ARG;
    else if (!strcmp(action,"/scan")) job=DO_SCAN;
    else if (!strcmp(action,"/sync")) job=DO_SYNC;
    else if (strcmp(action,"/forget")) return ESP_ERR_INVALID_ARG;
    if (job && !quiet()) return ESP_ERR_INVALID_STATE;
    lock();
    if (step!=NET_IDLE || todo) err=ESP_ERR_INVALID_STATE;
    else if (job==DO_JOIN) wanted=next;
    else if (job==DO_SYNC && !saved.schema) err=ESP_ERR_INVALID_STATE;
    else if (!job && *action=='/' && action[1]=='z') {
        next=saved; next.zone=zone;
        err=saved.schema?store(&next):ESP_ERR_INVALID_STATE;
        if (err==ESP_OK) saved.zone=zone;
    } else if (!job) {
        err=store(NULL);
        if (err==ESP_OK) { memset(&saved,0,sizeof(saved)); result=NET_NONE; synced=0; }
    }
    if (err==ESP_OK && job) { todo|=job; step=job==DO_SCAN?NET_SCAN:NET_JOIN; }
    unlock();
    memset(&next,0,sizeof(next));
    if (err==ESP_OK && job) xTaskNotifyGive(task);
    return err;
}
