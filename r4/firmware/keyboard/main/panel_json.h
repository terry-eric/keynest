#pragma once
#include "panel.h"
#include "cJSON.h"
cJSON *panel_style_json(const panel_style_t *style, unsigned profile);
bool panel_style_parse(const cJSON *body, panel_style_t *out, uint8_t *profile);
