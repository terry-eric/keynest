#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Serial link to the CN4 screen. It finds the current speed, raises it for animation, falls back
// when the faster speed is unreliable and never sends more than the screen has confirmed.
typedef struct {
    int (*read)(void *to, uint8_t *out, int capacity, unsigned wait_ms); // Waits for the first byte only.
    void (*write)(void *to, const void *bytes, size_t count);
    void (*rate)(void *to, unsigned baud); // Finishes sending, changes the speed and drops old input.
    uint32_t (*now)(void *to);
    void (*pause)(void *to, unsigned ms);
} link_io_t;
#define LINK_RATES 5
typedef struct {
    link_io_t io;
    void *to;
    unsigned baud, window, waiting; // waiting: bytes sent since the last confirmation.
    uint32_t seen, checked, errors;
    uint8_t scan, refused, page, faults, pending;
    uint8_t lost[LINK_RATES];
    bool up, repaint;
    char model[24];
    uint8_t line[96], used, ends;
} screen_link_t;

void link_init(screen_link_t *l, link_io_t io, void *to);
// Call regularly. True while the screen answers and shows page 0.
bool link_poll(screen_link_t *l);
// Sends one command and waits when the screen is behind. False when the screen stopped answering.
bool link_send(screen_link_t *l, const char *command);
// Waits until everything sent so far has been drawn.
bool link_sync(screen_link_t *l);
