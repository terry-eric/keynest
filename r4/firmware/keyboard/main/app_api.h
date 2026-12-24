#pragma once
#include "cJSON.h"
#include "esp_err.h"

cJSON *app_state_json(void);
cJSON *app_sd_files_json(void);
cJSON *app_screen_json(void);
cJSON *app_show_json(void);
esp_err_t app_show_command(const char *path, cJSON *body); // path starts with /api/show/
esp_err_t app_command_execute(const char *path, cJSON *body);
esp_err_t usb_control_start(void);
