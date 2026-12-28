#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "usage_data.h"
typedef struct {
    char model[24];  // Empty until the screen has answered "connect".
    unsigned baud, errors, fps; // fps: real frames in the last second of a program.
    bool programs;   // False without enough memory.
} display_info_t;
void display_start(void);
void display_press(uint8_t mask);
bool display_online(void);
// A new picture of the AI usage, kept until power off. Seconds since the last one, or -1.
void display_usage(const usage_t *usage);
int32_t display_usage_age(void);
void display_info(display_info_t *out);
