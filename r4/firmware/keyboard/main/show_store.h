#pragma once
#include "show_days.h"
#include "esp_err.h"

// Clips and custom words live in flash after the last partition of the released table:
// 0x390000-0x7a8000. The table itself stays unchanged, so older firmware still works.
// All clips share 4 MB. Each takes whole blocks, and its header needs one sector of the first.
#define SHOW_BLOCK 0x10000U
#define SHOW_CLIP_MAX 0x3ff000U // One clip may use the whole memory of all clips.
#define SHOW_NAME 48
#define SHOW_STORE_WORDS (SHOW_WORDS+DAY_OWN) // The programs' words, then the greetings of the user's own days.
typedef struct { show_media_t media; uint32_t crc; char name[SHOW_NAME+1]; } show_clip_t;

esp_err_t show_store_init(void);
bool show_store_ready(void);
uint32_t show_store_room(void); // Free bytes, in whole blocks.
bool show_store_clip(unsigned slot, show_clip_t *out);
bool show_store_media(unsigned slot, show_media_t *out);
bool show_store_read(unsigned slot, uint32_t offset, void *out, size_t count);
bool show_store_audio(unsigned slot, uint32_t offset, void *out, size_t count);
// Copies the words, so a later change never alters a word that is being drawn.
void show_store_words(show_text_t words[SHOW_STORE_WORDS], uint8_t bits[SHOW_STORE_WORDS][SHOW_WORD_BYTES]);
bool show_store_label(unsigned word, char out[SHOW_NAME+1]); // False for the built-in word.

// Refuses with ESP_ERR_NO_MEM, before it removes anything, when the new clip does not fit.
esp_err_t show_store_begin(const char *owner, unsigned slot, const show_media_t *media, uint32_t crc, const char *name);
esp_err_t show_store_chunk(const char *owner, uint32_t offset, const uint8_t *bytes, size_t count, uint32_t crc);
esp_err_t show_store_commit(const char *owner);
esp_err_t show_store_cancel(const char *owner);
esp_err_t show_store_erase(unsigned slot);
esp_err_t show_store_set_word(unsigned word, unsigned w, unsigned h, const uint8_t *bits, const char *label);
esp_err_t show_store_reset_word(unsigned word);
