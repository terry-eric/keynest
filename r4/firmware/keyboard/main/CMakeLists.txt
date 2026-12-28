idf_component_register(
    SRCS "app_main.c" "display.c" "panel_json.c" "usage_json.c" "screen_link.c" "show.c" "show_scene.c" "show_store.c" "show_control.c" "show_days.c" "show_sound.c" "show_json.c" "show_api.c" "clock_net.c" "clock_sync.c" "controller.c" "app_logic.c" "audio_worker.c" "mic_monitor.c" "recorder.c" "flash_store.c" "key_sound.c" "device_control.c" "macro_store.c" "macro_engine.c" "key_gestures.c" "usb_keyboard.c" "usb_audio.c" "usb_control.c" "web_server.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_uart pcb2_board esp_timer nvs_flash esp_partition esp_wifi esp_netif esp_event esp_http_server json mbedtls usb esp_psram
    EMBED_TXTFILES "web/index.html" "web/app.js" "web/style.css"
)
