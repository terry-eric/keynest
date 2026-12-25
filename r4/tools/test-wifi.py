"""Checks the Wi-Fi clock: the website's time zones and requests against the firmware that reads them."""
import argparse, json, os, shutil, subprocess, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--compiler', default=str(ROOT.parent / '.tools/tcc/tcc/tcc.exe') if (ROOT.parent / '.tools/tcc/tcc/tcc.exe').exists() else shutil.which('cc'))
compiler = parser.parse_args().compiler
MAIN = ROOT / 'firmware/keyboard/main'
CJSON = ROOT.parent / '.tools/platformio/packages/framework-espidf/components/json/cJSON'
NODE = r'''
const W=require(process.argv[1]),from=1766620800,out=[];
const zone=W.zone(from*1000),times=[];
// The keyboard knows eight changes, four years. The page renews them at every connection.
const end=zone.changes.length?zone.changes.at(-1)[0]+20*86400:from+5*365*86400;
for(let t=from;t<end;t+=86400*3+3611)times.push(t);
for(const [at] of zone.changes)times.push(at-1,at,at+1);
out.push({join:{ssid:"home",password:"12345678",zone},times,local:times.map(t=>t-new Date(t*1000).getTimezoneOffset()*60)});
// After some changes have passed, the keyboard still fits, until the page knows more.
const later=zone.changes.length?zone.changes[2][0]+9:from+9e6;
console.log(JSON.stringify({out,same:W.current(zone,W.zone(from*1000),from*1000),later:W.current(zone,W.zone(later*1000),later*1000),wrong:W.current({offset:0,changes:[]},zone,from*1000)}));
'''
# The parts of ESP-IDF that clock_sync.c uses, for test-clock-sync.c.
PLATFORM = r'''#ifndef PLATFORM_H
#define PLATFORM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
typedef int esp_err_t; typedef void *SemaphoreHandle_t, *EventGroupHandle_t, *TaskHandle_t; typedef unsigned EventBits_t; typedef void esp_netif_t; typedef const char *esp_event_base_t; typedef int nvs_handle_t;
enum { ESP_OK, ESP_FAIL=-1, ESP_ERR_NO_MEM=0x101, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_NOT_SUPPORTED=0x106, ESP_ERR_NVS_NOT_FOUND=0x1102 };
#define portMAX_DELAY 0xffffffffU
#define pdPASS 1
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) ((unsigned)(x))
#define ESP_LOGW(tag,...) ((void)(tag))
#define ESP_LOGE(tag,...) ((void)(tag))
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
static const char WIFI_EVENT[]="w", IP_EVENT[]="i";
#define ESP_EVENT_ANY_ID -1
enum { IP_EVENT_STA_GOT_IP=1, WIFI_EVENT_STA_START, WIFI_EVENT_STA_CONNECTED, WIFI_EVENT_STA_DISCONNECTED, WIFI_STORAGE_RAM, WIFI_MODE_STA, WIFI_IF_STA, WIFI_ALL_CHANNEL_SCAN, WIFI_CONNECT_AP_BY_SIGNAL, WPA3_SAE_PWE_BOTH, NVS_READONLY, NVS_READWRITE };
typedef enum { WIFI_AUTH_OPEN, WIFI_AUTH_WPA_PSK, WIFI_AUTH_WPA2_PSK, WIFI_AUTH_WPA_WPA2_PSK, WIFI_AUTH_WPA2_ENTERPRISE, WIFI_AUTH_WPA3_PSK, WIFI_AUTH_WPA2_WPA3_PSK, WIFI_AUTH_OWE } wifi_auth_mode_t;
typedef struct { uint8_t reason; } wifi_event_sta_disconnected_t;
typedef struct { int nvs_enable; } wifi_init_config_t;
#define WIFI_INIT_CONFIG_DEFAULT() {1}
typedef struct { uint8_t ssid[33]; int8_t rssi; wifi_auth_mode_t authmode; } wifi_ap_record_t;
typedef struct { struct { uint8_t ssid[32], password[64]; int scan_method, sort_method, sae_pwe_h2e; struct { wifi_auth_mode_t authmode; } threshold; struct { bool capable; } pmf_cfg; } sta; } wifi_config_t;
typedef struct { int num_of_servers; const char *servers[3]; } esp_sntp_config_t;
#define ESP_SNTP_SERVER_LIST(...) {__VA_ARGS__}
#define ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(n,...) {n,__VA_ARGS__}
typedef enum { REC_IDLE, REC_RECORDING, REC_ERROR } rec_state_t;
typedef struct { rec_state_t state; } recorder_status_t;
void recorder_snapshot(recorder_status_t *out);
bool audio_mic_used(void);
void app_set_local_time(uint32_t seconds);
time_t fake_time(void);
int64_t esp_timer_get_time(void);
unsigned ulTaskNotifyTake(int clear, unsigned ms);
int xSemaphoreTake(SemaphoreHandle_t m, unsigned ms); int xSemaphoreGive(SemaphoreHandle_t m); SemaphoreHandle_t xSemaphoreCreateMutex(void);
EventGroupHandle_t xEventGroupCreate(void); EventBits_t xEventGroupSetBits(EventGroupHandle_t g,EventBits_t b); EventBits_t xEventGroupClearBits(EventGroupHandle_t g,EventBits_t b); EventBits_t xEventGroupWaitBits(EventGroupHandle_t g,EventBits_t b,int c,int a,unsigned ms);
int xTaskCreatePinnedToCore(void (*f)(void*),const char *n,unsigned s,void *a,unsigned p,TaskHandle_t *t,int c); void xTaskNotifyGive(TaskHandle_t t); void vTaskDelay(unsigned ms); size_t heap_caps_get_free_size(unsigned caps);
esp_err_t esp_netif_init(void), esp_event_loop_create_default(void), esp_event_handler_register(esp_event_base_t b,int32_t id,void (*h)(void*,esp_event_base_t,int32_t,void*),void *a);
esp_netif_t *esp_netif_create_default_wifi_sta(void); void esp_netif_destroy_default_wifi(void *n);
esp_err_t esp_wifi_init(const wifi_init_config_t *c), esp_wifi_set_storage(int s), esp_wifi_set_mode(int m), esp_wifi_start(void), esp_wifi_stop(void), esp_wifi_deinit(void), esp_wifi_disconnect(void), esp_wifi_set_max_tx_power(int8_t p), esp_wifi_set_config(int i,wifi_config_t *c), esp_wifi_connect(void), esp_wifi_scan_start(void *c,bool b), esp_wifi_scan_get_ap_record(wifi_ap_record_t *r), esp_wifi_clear_ap_list(void);
esp_err_t esp_netif_sntp_init(const esp_sntp_config_t *c), esp_netif_sntp_sync_wait(unsigned ms); void esp_netif_sntp_deinit(void);
esp_err_t nvs_open(const char *n,int m,nvs_handle_t *h), nvs_get_blob(nvs_handle_t h,const char *k,void *v,size_t *n), nvs_set_blob(nvs_handle_t h,const char *k,const void *v,size_t n), nvs_erase_key(nvs_handle_t h,const char *k), nvs_commit(nvs_handle_t h); void nvs_close(nvs_handle_t h);
#define time(x) fake_time()
#endif
'''
HEADERS = 'app.h recorder.h esp_err.h esp_event.h esp_heap_caps.h esp_log.h esp_netif.h esp_netif_sntp.h esp_timer.h esp_wifi.h nvs.h freertos/FreeRTOS.h freertos/event_groups.h freertos/semphr.h freertos/task.h'.split()
ZONES = {'Asia/Taipei': 0, 'Asia/Kolkata': 0, 'America/New_York': 8, 'Europe/London': 8, 'Australia/Lord_Howe': 8, 'Africa/Casablanca': 8, 'Pacific/Kiritimati': 0, 'America/St_Johns': 8}


def join(ssid='home', password='12345678', zone=None, **more):
    return {'join': {'ssid': ssid, 'password': password, 'zone': zone or {'offset': 28800, 'changes': []}, **more}}


good = [join(), join('家裡 5F', ''), join('x' * 32), join(password='a' * 63), join(password='0aF' * 21 + '1'), join("O'Hara \"2\" \\"),
        join(zone={'offset': -12600, 'changes': [[5, 0], [6, -3600]]})]
bad = [join(''), join('x' * 33), join('家' * 11), join('a\nb'), join(password='1234567'), join(password='x' * 64), join(password='密碼密碼密碼'), join(password='x' * 65),
       join(extra=1), {'join': {'ssid': 'home', 'password': '12345678'}}, {'join': None}, join(zone={'offset': 90000, 'changes': []}), join(zone={'offset': 1.5, 'changes': []}),
       join(zone={'offset': 0, 'changes': [[6, 0], [5, 0]]}), join(zone={'offset': 0, 'changes': [[0, 0]]}), join(zone={'offset': 0, 'changes': [[5]]}),
       join(zone={'offset': 0, 'changes': [[i + 1, 0] for i in range(9)]}), join(zone={'offset': 0, 'changes': 1}), join(zone={'offset': 0}), join(password=12345678)]


def build(name, folder, *include):
    program = Path(folder) / f'{name}.exe'
    subprocess.run([compiler, '-D__cdecl=', '-D__stdcall=', '-DCJSON_HIDE_SYMBOLS', *(f'-I{p}' for p in (*include, CJSON)), str(ROOT / f'tools/{name}.c'), str(MAIN / 'clock_net.c'), str(CJSON / 'cJSON.c'),
                    *([] if 'tcc' in compiler else ['-lm']), '-o', str(program)], check=True)
    return program


with tempfile.TemporaryDirectory() as folder:
    # clock_sync.c includes "app.h" from its own folder first, so it is compiled from a copy beside the simulated headers.
    fake = Path(folder) / 'fake'
    (fake / 'freertos').mkdir(parents=True)
    (fake / 'platform.h').write_text(PLATFORM, encoding='utf-8')
    for header in HEADERS:
        (fake / header).write_text('#include "platform.h"\n', encoding='utf-8')
    for name in ('clock_sync.c', 'clock_sync.h', 'clock_net.h'):
        shutil.copy(MAIN / name, fake / name)
    source = (ROOT / 'tools/test-clock-sync.c').read_text(encoding='utf-8').replace('../firmware/keyboard/main/', '')
    (fake / 'test-clock-sync.c').write_text(source, encoding='utf-8')
    program = fake / 'test-clock-sync.exe'
    subprocess.run([compiler, '-D__cdecl=', '-D__stdcall=', '-DCJSON_HIDE_SYMBOLS', f'-I{fake}', f'-I{CJSON}', str(fake / 'test-clock-sync.c'), str(MAIN / 'clock_net.c'), str(CJSON / 'cJSON.c'),
                    *([] if 'tcc' in compiler else ['-lm']), '-o', str(program)], check=True)
    subprocess.run([str(program)], check=True)
    program = build('test-wifi', folder, MAIN)
    asked, expected = [], []
    for name, changes in ZONES.items():
        r = subprocess.run(['node', '-e', NODE, str(ROOT.parent / 'web-console/wifi.js')], env={**os.environ, 'TZ': name}, capture_output=True, text=True, check=True)
        r = json.loads(r.stdout)
        case = r['out'][0]
        assert len(case['join']['zone']['changes']) == changes, (name, case['join']['zone'])
        assert r['same'] and r['later'] == (not changes) and not r['wrong'], (name, r['same'], r['later'], r['wrong'])
        asked.append(case); expected.append(case['local'])
    lines = asked + good + bad
    answers = subprocess.run([str(program)], input='\n'.join(json.dumps(v, ensure_ascii=False) for v in lines) + '\n', capture_output=True, encoding='utf-8', check=True).stdout.splitlines()
    answers = [json.loads(a) for a in answers]
    assert len(answers) == len(lines)
    checked = 0
    for case, local, a in zip(asked, expected, answers):
        assert a['ok'] and a['zone'] == case['join']['zone'] and a['local'] == local
        at = [c[0] for c in case['join']['zone']['changes']]
        assert a['next'] == [min((c for c in at if c > t), default=0) for t in case['times']]
        checked += len(local)
    for case, a in zip(good, answers[len(asked):]):
        assert a['ok'] and a['ssid'] == case['join']['ssid'] and a['password'] == len(case['join']['password']), (case, a)
    for case, a in zip(bad, answers[len(asked) + len(good):]):
        assert a == {'ok': False}, (case, a)
print(f'PASS: Wi-Fi clock: {checked} local times in {len(ZONES)} time zones, {len(good)} accepted and {len(bad)} refused requests, network list, waits and stored settings')
