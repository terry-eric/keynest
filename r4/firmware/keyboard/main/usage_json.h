#pragma once
#include "usage_data.h"
#include "cJSON.h"
// Reads the body of /api/usage. False when anything is missing, unknown or out of range.
bool usage_parse(const cJSON *body, usage_t *out);
