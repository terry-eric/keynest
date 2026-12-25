#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"
// What the keyboard needs to set its clock over Wi-Fi. No ESP-IDF here, so the host tests run this code.
#define NET_CHANGES 8
#define NET_LIST 16
typedef struct {
    int32_t offset;             // Seconds to add to UTC before the first change.
    uint32_t at[NET_CHANGES];   // UTC of each change to or from summer time, ascending; 0: unused.
    int32_t after[NET_CHANGES]; // The offset from then on.
} net_zone_t;
typedef struct { uint32_t schema; char ssid[33], password[65]; net_zone_t zone; } net_saved_t;
typedef enum { NET_NONE, NET_OK, NET_MISSING, NET_PASSWORD, NET_ADDRESS, NET_TIME, NET_FAILED } net_result_t;
typedef enum { NET_IDLE, NET_SCAN, NET_JOIN, NET_ASK } net_step_t;
typedef struct { char ssid[33]; int8_t rssi; uint8_t lock; } net_found_t; // lock: 0 open, 1 password, 2 needs an account.

bool net_text_valid(const char *text, size_t most); // Not empty, UTF-8 without control characters.
bool net_zone_valid(const net_zone_t *zone);
bool net_saved_valid(const net_saved_t *saved);
uint32_t net_zone_local(const net_zone_t *zone, uint32_t utc);
uint32_t net_zone_next(const net_zone_t *zone, uint32_t utc); // The next change, or 0.
unsigned net_wait(unsigned failures, uint32_t until_change); // Seconds until the next attempt.
net_result_t net_reason(uint8_t reason); // From the reason code of a lost connection.
bool net_add(net_found_t list[NET_LIST], unsigned *count, const char *ssid, int8_t rssi, uint8_t lock); // Strongest first.
bool net_zone_parse(const cJSON *json, net_zone_t *out);
bool net_join_parse(const cJSON *body, net_saved_t *out);
void net_zone_json(cJSON *out, const net_zone_t *zone);
const char *net_step_name(net_step_t step);
const char *net_result_name(net_result_t result);
