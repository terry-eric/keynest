#include "app.h"
#include "clock_sync.h"
#include "display.h"
#include "recorder.h"
#include "key_sound.h"
#include "show_store.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

void app_main(void) {
    // Do not erase user settings automatically when NVS reports a storage error.
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(app_controller_init());
    ESP_ERROR_CHECK(recorder_start_worker());
    ESP_ERROR_CHECK(usb_keyboard_start());
    esp_err_t audio = audio_worker_start();
    if (audio != ESP_OK) ESP_LOGE("keypad", "Audio unavailable: %s", esp_err_to_name(audio));
    ESP_ERROR_CHECK(key_sound_init());
    esp_err_t clips = show_store_init();
    if (clips != ESP_OK) ESP_LOGE("keypad", "Screen clips unavailable: %s", esp_err_to_name(clips));
#ifdef CONFIG_KEYNEST_ENABLE_AP
    ESP_ERROR_CHECK(web_server_start());
#else
    // The access point and the clock would both want the radio.
    esp_err_t clock = clock_sync_start();
    if (clock != ESP_OK) ESP_LOGE("keypad", "Clock over Wi-Fi unavailable: %s", esp_err_to_name(clock));
#endif
    display_start();
    ESP_LOGI("keypad", "Piano: Salamander Grand Piano by Alexander Holm, https://github.com/Tonejs/audio/tree/master/salamander CC BY 3.0 https://creativecommons.org/licenses/by/3.0/ - trimmed, tuned, EQ, mono and resampled.");
    ESP_LOGI("keypad", "USB HID + CDC + UAC1 ready. Custom key sound Flash/SD, max 2s; SD max 400kHz; RGB GPIO13 V6; R4 v8 N8R2.");
    if (xTaskCreatePinnedToCore(app_controller_run, "keypad-keys", 6144, NULL, 5, NULL, 1) != pdPASS)
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}
