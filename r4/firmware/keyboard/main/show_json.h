#pragma once
#include "show_control.h"
#include "cJSON.h"
void show_prefs_json(cJSON *out, const show_prefs_t *prefs, unsigned profile);
bool show_prefs_parse(const cJSON *body, show_prefs_t *out, uint8_t *profile);
void show_days_json(cJSON *out, const show_days_t *days);
bool show_days_parse(const cJSON *body, show_days_t *out);
