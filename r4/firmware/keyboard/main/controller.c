#include "app.h"
#include "driver/gpio.h"
#include "tinyusb.h"
#include "tusb.h"
#include "display.h"
#include "recorder.h"
#include "macro_store.h"
#include "show_store.h"
#include "usb_audio.h"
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
static const char *const shows[]={"show0","show1","show2"};
static panel_style_t screen;
static show_prefs_t prefs;
static show_control_t show;
static show_days_t days;
static uint32_t days_done;
static int64_t clock_offset; // Local time minus uptime, in seconds.
static uint64_t hint_since, adjusted, days_adjusted; // When a key last changed the settings, until that is saved.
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
static void load_show(uint8_t id){
    show_prefs_t saved;
    size_t bytes=sizeof(saved);
    nvs_handle_t h;
    esp_err_t err=nvs_open("pcb2_keypad",NVS_READONLY,&h);
    if(err==ESP_OK){
        err=nvs_get_blob(h,shows[id],&saved,&bytes);
        nvs_close(h);
    }
    if(err==ESP_OK && bytes==sizeof(saved) && show_prefs_valid(&saved))prefs=saved;
    else show_prefs_defaults(&prefs);
}
static void load_days(void){
    show_days_t saved;
    size_t bytes=sizeof(saved);
    nvs_handle_t h;
    esp_err_t err=nvs_open("pcb2_keypad",NVS_READONLY,&h);
    if(err==ESP_OK){
        err=nvs_get_blob(h,"days",&saved,&bytes);
        if(nvs_get_u32(h,"days_mine",&saved.mine)!=ESP_OK || saved.mine>>DAY_COUNT)saved.mine=0;
        nvs_close(h);
    }
    if(err==ESP_OK && bytes==SHOW_DAYS_SAVED && show_days_valid(&saved))days=saved;
    else show_days_defaults(&days);
    state.show_volume=days.volume;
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
        load_show(id);
        show_control_play(&show,SHOW_STOP,0,SHOW_BY_WEB,esp_timer_get_time()/1000);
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
    show_prefs_defaults(&prefs);
    load_days();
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
void app_adjust(unsigned what, bool up) {
    const uint64_t now=esp_timer_get_time()/1000;
    kn_stream_status_t paths[2];
    kn_audio_status(paths);
    // What is heard gets louder: a program has its own volume, unless the computer is playing something.
    if(what==ADJUST_VOLUME && show.playing && show.origin!=SHOW_BY_IDLE && !paths[0].active){
        days.volume=state.show_volume=logic_volume_step(days.volume,up);
        days_adjusted=now;
        return;
    }
    logic_adjust(&state.config,what,up);
    ++revision;
    state.hint=1+what;
    hint_since=now;
    if(!state.dirty)adjusted=now; // A page with unsaved changes decides itself what is saved.
}
// Saves once nothing has changed for a while, because every save wears the flash.
static void keep_adjusted(uint64_t now) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    if(state.hint && now-hint_since>=1800)state.hint=0;
    if(state.dirty)adjusted=0;
    const bool config=adjusted && now-adjusted>=3000, calendar=days_adjusted && now-days_adjusted>=3000;
    const show_days_t next=days;
    if(config)adjusted=0;
    if(calendar)days_adjusted=0;
    xSemaphoreGive(mutex);
    if(config && app_save_config()==ESP_ERR_INVALID_STATE){ // Not while recording. Try again later.
        xSemaphoreTake(mutex,portMAX_DELAY); adjusted=esp_timer_get_time()/1000; xSemaphoreGive(mutex);
    }
    if(calendar)app_save_days(&next);
}
esp_err_t app_switch_profile(uint8_t id){
    if(id>=3)return ESP_ERR_INVALID_ARG;
    keep_adjusted(UINT64_MAX);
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
unsigned app_show_current(uint8_t *serial) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    unsigned id=show.playing;
    *serial=show.serial;
    xSemaphoreGive(mutex);
    return id;
}
void app_show_stage(app_stage_t *out) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    // A program that runs while nobody is there stays silent.
    *out=(app_stage_t){.id=show.playing,.serial=show.serial,.day=show.day,.silent=show.origin==SHOW_BY_IDLE};
    xSemaphoreGive(mutex);
}
esp_err_t app_show_day(unsigned day) {
    if(day>=DAY_COUNT)return ESP_ERR_INVALID_ARG;
    if(!display_online())return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(mutex,portMAX_DELAY);
    esp_err_t err=days.show[day]?ESP_OK:ESP_ERR_INVALID_STATE;
    show_control_day(&show,&days,day,show_store_media,esp_timer_get_time()/1000);
    xSemaphoreGive(mutex);
    return err;
}
void app_get_days(show_days_t *out) {
    xSemaphoreTake(mutex,portMAX_DELAY); *out=days; xSemaphoreGive(mutex);
}
esp_err_t app_save_days(const show_days_t *next) {
    if(!show_days_valid(next))return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t err=nvs_open("pcb2_keypad",NVS_READWRITE,&h);
    if(err!=ESP_OK)return err;
    err=nvs_set_blob(h,"days",next,SHOW_DAYS_SAVED);
    if(err==ESP_OK)err=nvs_set_u32(h,"days_mine",next->mine);
    if(err==ESP_OK)err=nvs_commit(h);
    nvs_close(h);
    if(err==ESP_OK){
        xSemaphoreTake(mutex,portMAX_DELAY); days=*next; state.show_volume=days.volume; xSemaphoreGive(mutex);
    }
    return err;
}
esp_err_t app_show_play(unsigned id) {
    if(id>=SHOW_COUNT)return ESP_ERR_INVALID_ARG;
    if(id && !display_online())return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(mutex,portMAX_DELAY);
    show_control_play(&show,id,0,SHOW_BY_WEB,esp_timer_get_time()/1000);
    xSemaphoreGive(mutex);
    return ESP_OK;
}
void app_show_redraw(void) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    if(show.playing && !show_takes_keys(show.playing))++show.serial;
    xSemaphoreGive(mutex);
}
uint8_t app_get_show(show_prefs_t *out) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    *out=prefs; uint8_t id=state.profile;
    xSemaphoreGive(mutex);
    return id;
}
esp_err_t app_save_show(uint8_t id,const show_prefs_t *next) {
    if(id>=3 || !show_prefs_valid(next))return ESP_ERR_INVALID_ARG;
    recorder_status_t rec; recorder_snapshot(&rec);
    if((rec.state!=REC_IDLE && rec.state!=REC_ERROR)||rec.downloading)return ESP_ERR_INVALID_STATE;
    show_prefs_t current;
    if(app_get_show(&current)!=id)return ESP_ERR_INVALID_STATE;
    nvs_handle_t h;
    esp_err_t err=nvs_open("pcb2_keypad",NVS_READWRITE,&h);
    if(err!=ESP_OK)return err;
    err=nvs_set_blob(h,shows[id],next,sizeof(*next));
    if(err==ESP_OK)err=nvs_commit(h);
    nvs_close(h);
    if(err==ESP_OK){
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(state.profile==id)prefs=*next;
        xSemaphoreGive(mutex);
    }
    return err;
}
void app_set_local_time(uint32_t seconds) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    clock_offset=seconds-esp_timer_get_time()/1000000;
    xSemaphoreGive(mutex);
}
uint32_t app_local_time(void) {
    xSemaphoreTake(mutex,portMAX_DELAY);
    int64_t offset=clock_offset;
    xSemaphoreGive(mutex);
    return offset ? (uint32_t)(offset+esp_timer_get_time()/1000000) : 0;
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
    uint32_t clock=0;
    for (;;) {
        pcb2_keys_t keys = pcb2_keys_poll();
        display_press(keys.pressed);
        for (unsigned i = 0; i < 4; ++i) if (keys.pressed & (1U << i)) app_trigger_key(i);
        xSemaphoreTake(mutex,portMAX_DELAY);
        state.keys=keys.down;
        keypad_config_t config=state.config;
        uint8_t profile=state.profile;
        uint64_t now=esp_timer_get_time()/1000;
        const show_input_t input={.now=now,.down=keys.down,.pressed=keys.pressed,
            .online=display_online(),.button=!gpio_get_level(GPIO_NUM_0)};
        // A game keeps its keys. Everything else still reaches the computer.
        usb_keyboard_tick(show_control_tick(&show,&prefs,&input),&config);
        xSemaphoreGive(mutex);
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
        keep_adjusted(now);
        const uint32_t local=app_local_time();
        if(local!=clock) { // Once a second: does a holiday program start now?
            clock=local;
            recorder_status_t rec; recorder_snapshot(&rec);
            const bool quiet=(rec.state==REC_IDLE||rec.state==REC_ERROR) && !audio_mic_used() && display_online();
            xSemaphoreTake(mutex,portMAX_DELAY);
            show_control_days(&show,&days_done,&days,show_store_media,local,quiet,now);
            xSemaphoreGive(mutex);
        }
        uint8_t event;
        while (xQueueReceive(key_events, &event, 0) == pdTRUE) {
            pulses[event] = now;
            xSemaphoreTake(mutex,portMAX_DELAY);
            const bool game=show_takes_keys(show.playing) && days.volume;
            xSemaphoreGive(mutex);
            if (game) continue; // Games have their own sounds.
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
