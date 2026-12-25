#pragma once
#include "cJSON.h"
#include "esp_err.h"
// Sets the clock over Wi-Fi. The radio is on for a few seconds after power on and twice a day, and off otherwise.
esp_err_t clock_sync_start(void);
cJSON *clock_sync_json(void); // Never holds the password.
esp_err_t clock_sync_command(const char *path, cJSON *body); // path starts with /api/wifi
