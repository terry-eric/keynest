#pragma once
#include <stdint.h>
#include <stdbool.h>

// The numbers of the AI usage page, as the computer sends them.
#define USAGE_STALE 900 // Seconds without news from the computer.
#define USAGE_LATE 420  // One update of usage-feed.py is missing.
#define USAGE_CARDS 3
#define USAGE_WEEKS 26
#define USAGE_TOTALS 3
enum { USAGE_5H, USAGE_WEEK, USAGE_KINDS };
typedef struct {
    bool on, timed; // timed: the reset is known.
    uint8_t used;   // Percent.
    uint32_t left;  // Seconds until the reset, counted from the moment of arrival.
} usage_window_t;
typedef struct {
    char name[13];
    bool ok;
    usage_window_t window[USAGE_KINDS];
    // For the page about this account alone. days is 0 without daily numbers.
    uint8_t days;                          // Squares; the first one is a Monday, the last one is today.
    uint8_t level[USAGE_WEEKS*7];          // 0 (nothing) to 4 (busiest).
    bool yesterday;                        // The first total is about yesterday, because today is not known yet.
    char total[USAGE_TOTALS][7];           // Tokens of one day, 7 days and 30 days, such as 1.9B.
} usage_card_t;
typedef struct {
    char at[6]; // Local time of the numbers.
    uint8_t cards;
    usage_card_t card[USAGE_CARDS];
} usage_t;
