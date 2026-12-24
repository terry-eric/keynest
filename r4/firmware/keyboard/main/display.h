#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    char model[24];  // Empty until the screen has answered "connect".
    unsigned baud, errors, fps; // fps: real frames in the last second of a program.
    bool programs;   // False without enough memory.
} display_info_t;
void display_start(void);
void display_press(uint8_t mask);
bool display_online(void);
void display_info(display_info_t *out);
