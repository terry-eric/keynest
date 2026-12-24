#include "app.h"
#include "driver/gpio.h"
#include "tinyusb.h"
#include "tusb.h"
#include "display.h"
#include "recorder.h"
#include "macro_store.h"
#include "pcb2_board.h"
#include "nvs.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include <string.h>

static SemaphoreHandle_t mutex;
static QueueHandle_t key_events;
static app_snapshot_t state;
static uint32_t revision;
static uint64_t pulses[4];

static const char *const settings[]={"settings","meeting","media"};
static const char *const screens[]={"screen0","screen1","screen2"};
static panel_style_t screen;
// A missing or damaged screen layout must never block the keyboard profile.
static void load_screen(uint8_t id){
    panel_style_t saved;
    size_t bytes=sizeof(saved);
    nvs_handle_t h;
    esp_err_t err=nvs_open("pcb2_keypad",NVS_READONLY,&h);
    if(err==ESP_OK){
        err=nvs_get_blob(h,screens[id],&saved,&bytes);
        nvs_close(h);
    }
    if(err==ESP_OK && bytes==sizeof(saved) && panel_style_valid(&saved))screen=saved;
    else panel_defaults(&screen,id);
}
static esp_err_t load_profile(uint8_t id,bool persist){
    if(id>=3)return ESP_ERR_INVALID_ARG;
    keypad_config_t next;
    logic_defaults(&next);
    if(id==1){
        // Teams mute, camera, Windows snipping, show desktop.
        const uint8_t code[]={16,18,22,7},mod[]={3,3,10,8};
        memcpy(next.keycodes,code,4); memcpy(next.modifiers,mod,4);
        next.sound=SOUND_OFF;
    }
    nvs_handle_t h;
    esp_err_t err=nvs_open("pcb2_keypad",NVS_READONLY,&h);
    if(err==ESP_OK){
        size_t bytes=sizeof(next);
        keypad_config_t cfg=next; // Legacy profiles contain only the first 24 bytes.
        err=nvs_get_blob(h,settings[id],&cfg,&bytes);
        nvs_close(h);
        if(err==ESP_OK){
            if((bytes!=offsetof(keypad_config_t,mix) && bytes!=sizeof(cfg)) || !logic_config_valid(&cfg))return ESP_ERR_INVALID_STATE;
            next=cfg;
        }
    }
    if(err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND)return err;
    err=macro_store_select(id,persist);
    if(err==ESP_OK){
        state.profile=id;
        load_screen(id);
        state.config=next;
        state.dirty=false;
        ++revision;
    }
    return err;
}
esp_err_t app_controller_init(void) {
    mutex=xSemaphoreCreateMutex(); key_events=xQueueCreate(16,sizeof(uint8_t));
    if(!mutex || !key_events)return ESP_ERR_NO_MEM;
    logic_defaults(&state.config); state.mic_dbfs=-90;
    panel_defaults(&screen,0);
    uint8_t id=0;
    nvs_handle_t h;
    if(nvs_open("pcb2_keypad",NVS_READONLY,&h)==ESP_OK){
        if(nvs_get_u8(h,"profile",&id)!=ESP_OK || id>=3)id=0;
        nvs_close(h);
    }
    esp_err_t err=macro_store_init();
    if(err!=ESP_OK)return err;
    if(load_profile(id,false)!=ESP_OK && load_profile(0,false)!=ESP_OK)
        ESP_LOGE("keypad","Settings unavailable; safe defaults, no erase");
    const gpio_config_t sw2={.pin_bit_mask=1ULL<<GPIO_NUM_0,.mode=GPIO_MODE_INPUT,
        .pull_up_en=GPIO_PULLUP_ENABLE,.intr_type=GPIO_INTR_DISABLE};
    err=gpio_config(&sw2);
    return err==ESP_OK ? pcb2_board_init() : err;
}
esp_err_t app_switch_profile(uint8_t id){
    if(id>=3)return ESP_ERR_INVALID_ARG;
    recorder_status_t rec; recorder_snapshot(&rec);
    if((rec.state!=REC_IDLE && rec.state!=REC_ERROR)||rec.downloading)return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(mutex,portMAX_DELAY);
    esp_err_t err=ESP_OK;
    if(state.dirty || state.keys)err=ESP_ERR_INVALID_STATE;
    else if(state.profile!=id)err=load_profile(id,true);
    xSemaphoreGive(mutex);
    return err;
}
void app_snapshot(app_snapshot_t *s) {
    xSemaphoreTake(mutex, portMAX_DELAY); *s = state; xSemaphoreGive(mutex);
}
void app_get_config(keypad_config_t *c) {
    xSemaphoreTake(mutex, portMAX_DELAY); *c = state.config; xSemaphoreGive(mutex);
}
esp_err_t app_apply_config(const keypad_config_t *c) {
    if (!logic_config_valid(c)) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(mutex, portMAX_DELAY);
    state.config = *c; state.dirty = true; ++revision;
    xSemaphoreGive(mutex); return ESP_OK;
}
esp_err_t app_save_config(void) {
    recorder_status_t recording; recorder_snapshot(&recording);
    if ((recording.state != REC_IDLE && recording.state != REC_ERROR) || recording.downloading) return ESP_ERR_INVALID_STATE;
    keypad_config_t config; uint32_t current;
    xSemaphoreTake(mutex, portMAX_DELAY); config = state.config; current = revision; uint8_t id=state.profile; xSemaphoreGive(mutex);
    nvs_handle_t handle;
    esp_err_t err = nvs_open("pcb2_keypad", NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, settings[id], &config, sizeof(config));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err == ESP_OK) {
        xSemaphoreTake(mutex, portMAX_DELAY);
        if (revision == current) state.dirty = false;
        xSemaphoreGive(mutex);
    }
    return err;
}
uint8_t app_get_screen(panel_style_t *style) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    *style=screen; uint8_t id=state.profile;
    xSemaphoreGive(mutex);
    return id;
}
// Saved immediately. The caller names the profile it edited, so a draft for
// one profile cannot overwrite another after the active profile changes.
esp_err_t app_save_screen(uint8_t id,const panel_style_t *style) {
    if(id>=3 || !panel_style_valid(style))return ESP_ERR_INVALID_ARG;
    recorder_status_t rec; recorder_snapshot(&rec);
    if((rec.state!=REC_IDLE && rec.state!=REC_ERROR)||rec.downloading)return ESP_ERR_INVALID_STATE;
    panel_style_t current;
    if(app_get_screen(&current)!=id)return ESP_ERR_INVALID_STATE;
    nvs_handle_t h;
    esp_err_t err=nvs_open("pcb2_keypad",NVS_READWRITE,&h);
    if(err!=ESP_OK)return err;
    err=nvs_set_blob(h,screens[id],style,sizeof(*style));
    if(err==ESP_OK)err=nvs_commit(h);
    nvs_close(h);
    if(err==ESP_OK){
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(state.profile==id)screen=*style;
        xSemaphoreGive(mutex);
    }
    return err;
}
esp_err_t app_trigger_key(unsigned key) {
    if (key >= 4) return ESP_ERR_INVALID_ARG;
    uint8_t event = key;
    if (xQueueSend(key_events, &event, 0) == pdTRUE) return ESP_OK;
    xSemaphoreTake(mutex, portMAX_DELAY); ++state.queue_drops; xSemaphoreGive(mutex);
    return ESP_ERR_TIMEOUT;
}
void app_audio_meter(float dbfs, float peak) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    state.audio_ready = true; state.mic_dbfs = dbfs; state.mic_peak = peak;
    xSemaphoreGive(mutex);
}
void app_controller_run(void *unused) {
    (void)unused;
    TickType_t wake = xTaskGetTickCount();
    uint64_t last_led=0, held=0;
    bool armed=false;
    for (;;) {
        pcb2_keys_t keys = pcb2_keys_poll();
        display_press(keys.pressed);
        for (unsigned i = 0; i < 4; ++i) if (keys.pressed & (1U << i)) app_trigger_key(i);
        xSemaphoreTake(mutex,portMAX_DELAY);
        state.keys=keys.down;
        keypad_config_t config=state.config;
        uint8_t profile=state.profile;
        usb_keyboard_tick(keys.down,&config);
        xSemaphoreGive(mutex);
        uint64_t now=esp_timer_get_time()/1000;
        // SW2 is also the ROM strap. Require release after boot and after
        // every switch. Do not change banks beneath an open Web Serial editor.
        if(now<2000 || tud_cdc_n_connected(0) || keys.down){armed=false;held=0;}
        else if(gpio_get_level(GPIO_NUM_0)){armed=true;held=0;}
        else if(armed){
            if(!held)held=now;
            if(now-held>=1000){
                armed=false;
                if(app_switch_profile((profile+1)%3)==ESP_OK){
                    for(unsigned j=0;j<=((profile+1)%3);j++)pulses[j]=now;
                }
            }
        }
        uint8_t event;
        while (xQueueReceive(key_events, &event, 0) == pdTRUE) {
            pulses[event] = now;
            esp_err_t err = audio_trigger(event, config.sound);
            if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) ESP_LOGW("keypad", "Sound queue busy");
        }
        xSemaphoreTake(mutex, portMAX_DELAY); float peak = state.mic_peak; xSemaphoreGive(mutex);
        if (now - last_led >= 25) {
            last_led = now;
            uint8_t rgb[4][3]; logic_led_frame(&config, now, pulses, keys.down, peak, rgb);
            pcb2_led_brightness(config.brightness);
            for (unsigned i = 0; i < 4; ++i) pcb2_led_set(i, rgb[i][0], rgb[i][1], rgb[i][2]);
            esp_err_t err = pcb2_led_show();
            if (err != ESP_OK) ESP_LOGW("keypad", "LED: %s", esp_err_to_name(err));
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(5));
    }
}
