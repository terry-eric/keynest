"""Test the show programs, screen link, clip storage, controls and USB commands on the host.

Every frame, sound and holiday is also compared with the website preview.
"""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

R4 = Path(__file__).resolve().parents[1]
ROOT = R4.parent
# The small Windows compiler cannot read its own math.h.
MATH = '''#pragma once
double sin(double);double cos(double);double exp(double);double fmod(double,double);double fabs(double);double floor(double);double sqrt(double);double pow(double,double);
#define isfinite(x) ((x)-(x)==0)
#define sinf(x) ((float)sin(x))
#define cosf(x) ((float)cos(x))
#define expf(x) ((float)exp(x))
#define fmodf(x,y) ((float)fmod(x,y))
#define fabsf(x) ((float)fabs(x))
static inline float fminf(float a,float b){return a<b?a:b;}
static inline float fmaxf(float a,float b){return a>b?a:b;}
'''
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', default=shutil.which('cc') or shutil.which('gcc') or str(ROOT / '.tools/tcc/tcc/tcc.exe'))
parser.add_argument('--cjson', type=Path, default=ROOT / '.tools/platformio/packages/framework-espidf/components/json/cJSON')
args = parser.parse_args()
main = R4 / 'firmware/keyboard/main'
PLATFORM = '''#ifndef TEST_PLATFORM_H
#define TEST_PLATFORM_H
#define _Static_assert(a,b) struct unused
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_INVALID_CRC 0x109
#define ESP_PARTITION_TYPE_DATA 1
typedef struct { size_t size; } esp_partition_t;
esp_err_t esp_partition_register_external(void*,size_t,size_t,const char*,int,int,const esp_partition_t**);
esp_err_t esp_partition_read(const esp_partition_t*,size_t,void*,size_t);
esp_err_t esp_partition_write(const esp_partition_t*,size_t,const void*,size_t);
esp_err_t esp_partition_erase_range(const esp_partition_t*,size_t,size_t);
int64_t esp_timer_get_time(void);
int mbedtls_base64_decode(unsigned char*,size_t,size_t*,const unsigned char*,size_t);
typedef int SemaphoreHandle_t;
#define portMAX_DELAY 0xffffffff
static inline int xSemaphoreCreateMutex(void) { return 1; }
static inline int xSemaphoreTake(int m,unsigned wait) { (void)m; (void)wait; return 1; }
static inline void xSemaphoreGive(int m) { (void)m; }
// USB serial port and tasks.
#include <stdbool.h>
#include <stdio.h>
#define flockfile(x) ((void)0)
#define funlockfile(x) ((void)0)
#define TINYUSB_CDC_ACM_0 0
#define pdMS_TO_TICKS(x) (x)
#define pdTRUE 1
#define pdPASS 1
enum { CDC_EVENT_RX };
typedef struct { int type; } cdcacm_event_t;
typedef void (*tusb_cdcacm_callback_t)(int, cdcacm_event_t*);
typedef void *TaskHandle_t;
const char *esp_err_to_name(esp_err_t);
int mbedtls_base64_encode(unsigned char*,size_t,size_t*,const unsigned char*,size_t);
bool tud_cdc_n_connected(int);
unsigned tud_cdc_n_write_available(int);
esp_err_t tinyusb_cdcacm_register_callback(int,int,tusb_cdcacm_callback_t);
esp_err_t tinyusb_cdcacm_read(int,uint8_t*,size_t,size_t*);
size_t tinyusb_cdcacm_write_queue(int,const uint8_t*,size_t);
esp_err_t tinyusb_cdcacm_write_flush(int,uint32_t);
int xTaskCreatePinnedToCore(void (*)(void*),const char*,unsigned,void*,int,TaskHandle_t*,int);
void vTaskDelay(unsigned);
void xTaskNotifyGive(TaskHandle_t);
unsigned ulTaskNotifyTake(int,unsigned);
#endif
'''
flags = ['-D__cdecl=', '-D__stdcall=', '-D__sync_synchronize()='] if Path(args.compiler).name.lower().startswith('tcc') else []
with tempfile.TemporaryDirectory(prefix='kn-show-') as folder:
    folder = Path(folder)

    def build(name, *sources, include=()):
        binary = folder / (name + '.exe')
        subprocess.run([args.compiler, *flags, '-DCJSON_HIDE_SYMBOLS', *(f'-I{path}' for path in (*include, main, args.cjson)),
                        str(R4 / f'tools/{name}.c'), *map(str, sources), '-o', str(binary)], check=True)
        return str(binary)
    fake = folder / 'platform'
    (fake / 'freertos').mkdir(parents=True)
    (fake / 'mbedtls').mkdir()
    (fake / 'platform.h').write_text(PLATFORM, encoding='utf-8')
    for header in ('esp_err.h', 'esp_partition.h', 'esp_timer.h', 'freertos/FreeRTOS.h', 'freertos/semphr.h', 'freertos/task.h',
                   'mbedtls/base64.h', 'tinyusb.h', 'tusb_cdc_acm.h'):
        (fake / header).write_text('#include "platform.h"\n', encoding='utf-8')
    if flags:
        (fake / 'math.h').write_text(MATH, encoding='utf-8')
    subprocess.run([build('test-screen-link', main / 'screen_link.c')], check=True)
    subprocess.run([build('test-show-control', main / 'show_control.c', main / 'show_days.c', main / 'show_json.c', args.cjson / 'cJSON.c')], check=True)
    subprocess.run([build('test-usb-control', args.cjson / 'cJSON.c', include=[fake])], check=True)
    subprocess.run([build('test-show-store', main / 'app_logic.c', main / 'show_sound.c', include=[fake])], check=True)
    device = build('test-show-api', main / 'app_logic.c', main / 'show.c', main / 'show_scene.c', main / 'show_control.c', main / 'show_days.c', main / 'show_sound.c', main / 'show_json.c', args.cjson / 'cJSON.c', include=[fake])
    binary = build('test-show', main / 'show.c', main / 'show_scene.c', main / 'show_days.c')
    calendar = build('test-show-days', main / 'show_days.c', main / 'show_json.c', main / 'show_control.c', args.cjson / 'cJSON.c')
    speaker = build('test-show-sound', main / 'show_sound.c')
    compare = ['node', str(ROOT / 'tools/test-show.cjs')]
    subprocess.run([*compare, 'api', device], check=True)
    with (folder / 'days.json').open('wb') as out:
        subprocess.run([calendar], check=True, stdout=out)
    subprocess.run([*compare, 'days', str(folder / 'days.json')], check=True)
    subprocess.run([*compare, 'sounds', str(folder)], check=True)
    subprocess.run([speaker, str(folder / 'track.bin'), str(folder / 'samples.bin')], check=True)
    subprocess.run([*compare, 'hear', str(folder), str(folder / 'samples.bin')], check=True)
    subprocess.run([*compare, 'make', str(folder)], check=True)
    dump = folder / 'frames.txt'
    with dump.open('wb') as out:
        subprocess.run([binary, str(folder)], check=True, stdout=out)
    subprocess.run([*compare, 'compare', str(folder), str(dump)], check=True)
