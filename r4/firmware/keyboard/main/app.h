#pragma once
#include "app_logic.h"
#include "panel.h"
#include "show_control.h"
#include "esp_err.h"
typedef struct {
    keypad_config_t config;
    uint8_t keys, profile;
    bool dirty, audio_ready;
    float mic_dbfs, mic_peak;
    uint32_t queue_drops;
} app_snapshot_t;
esp_err_t app_controller_init(void);
void app_controller_run(void *unused);
void app_snapshot(app_snapshot_t *snapshot);
void app_get_config(keypad_config_t *config);
esp_err_t app_apply_config(const keypad_config_t *config);
esp_err_t app_save_config(void);
esp_err_t app_switch_profile(uint8_t index);
esp_err_t app_trigger_key(unsigned key);
uint8_t app_get_screen(panel_style_t *style);
esp_err_t app_save_screen(uint8_t profile,const panel_style_t *style);
// Programs on the screen. The serial number changes whenever the picture must start again.
unsigned app_show_current(uint8_t *serial);
esp_err_t app_show_play(unsigned id);
void app_show_redraw(void);
uint8_t app_get_show(show_prefs_t *prefs);
esp_err_t app_save_show(uint8_t profile,const show_prefs_t *prefs);
void app_set_local_time(uint32_t seconds);
uint32_t app_local_time(void); // 0 until the website sets it after power on.
void app_audio_meter(float dbfs, float peak);
esp_err_t audio_worker_start(void);
esp_err_t audio_trigger(unsigned key, unsigned effect);
esp_err_t usb_keyboard_start(void);
void usb_keyboard_tick(uint8_t down, const keypad_config_t *config);
bool usb_keyboard_connected(void);
esp_err_t web_server_start(void);
