#include "app.h"
#include "usb_audio.h"
_Static_assert(KEYPAD_RATE==48000U,"USB PCM requires 48 kHz I2S");
#include "recorder.h"
#include "key_sound.h"
#include "mic_monitor.h"
#include "pcb2_board.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <math.h>
enum { SHOW_SOUND=0xff }; // In place of a key: "effect" is a sound of a screen program.
typedef struct { uint8_t key, effect; int8_t shift; } sound_command_t;
static QueueHandle_t commands;
static show_track_t track;

esp_err_t audio_trigger(unsigned key, unsigned effect) {
    if (!commands) return ESP_ERR_INVALID_STATE;
    sound_command_t command = {.key = key, .effect = effect};
    return xQueueSend(commands, &command, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}
void audio_show_sound(unsigned id, int shift) {
    const sound_command_t command={.key=SHOW_SOUND,.effect=id,.shift=shift};
    // An effect may be lost when too much happens at once, but not the end of a program.
    if (commands) xQueueSend(commands,&command,id==SHOW_FX_STOP?pdMS_TO_TICKS(50):0);
}
show_track_t *audio_show_track(void) { return &track; }
bool audio_mic_used(void) {
    kn_stream_status_t paths[2];
    kn_audio_status(paths);
    return paths[1].active;
}
static void worker(void *unused) {
    (void)unused;
    static keypad_room_t room;
    static keypad_bus_t bus[128];
    static show_mixer_t show;
    keypad_voice_t voices[4] = {0};
    int32_t mic[128], mix[128]; int16_t speaker[128], capture[128];
    keypad_limiter_t limiter={.gain=65536};
    double sum = 0; size_t measured = 0; float peak = 0;
    unsigned decimation = 0; int32_t average = 0;
    for (;;) {
        app_snapshot_t state; app_snapshot(&state);
        keypad_config_t config = state.config;
        sound_command_t command;
        while (xQueueReceive(commands, &command, 0) == pdTRUE) {
            if (command.key==SHOW_SOUND) { show_sound_start(&show,command.effect,command.shift); continue; }
            unsigned k=command.key % 4;
            const keypad_strip_t *m=&config.mix[k];
            unsigned effect=m->source==SOUND_COUNT ? command.effect : m->source;
            logic_voice_strike(&voices[k], k, effect);
            logic_voice_tune(&voices[k],m);
            if (effect == SOUND_CUSTOM) key_sound_trigger_tuned(k,m);
            else key_sound_stop(k);
        }
        for (unsigned k=0;k<4;++k)
            if (!(state.keys & (1U<<k))) logic_voice_release(&voices[k]);
        size_t count = 0;
        esp_err_t err = pcb2_audio_read(mic, 128, &count, 100);
        if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
            ESP_LOGW("audio", "RX: %s", esp_err_to_name(err)); vTaskDelay(pdMS_TO_TICKS(20));
        }
        int16_t recording[43]; size_t recording_count = 0;
        for (size_t i = 0; i < count; ++i) {
            capture[i] = logic_mic_pcm16(mic[i], config.mic_gain);
            float value = capture[i] / 32768.0f;
            sum += value * value; ++measured; peak = fmaxf(peak, fabsf(value));
            bus[i]=(keypad_bus_t){0};
            logic_sound_render(voices,&bus[i]);
            average += capture[i];
            if (++decimation == 3) {
                recording[recording_count++] = average / 3;
                average = 0; decimation = 0;
            }
        }
        key_sound_render(bus,count,state.keys);
        for(size_t i=0;i<count;++i) mix[i]=logic_bus_finish(&bus[i],&room,config.volume);
        // Nobody in a call should hear a program, so it is silent while the computer listens.
        const unsigned loud=audio_mic_used() ? 0 : state.show_volume;
        show_sound_render(&show,mix,count,loud);
        show_track_render(&track,mix,count,loud);
        kn_audio_process(capture,mix,count,config.volume);
        for(size_t i=0;i<count;++i)speaker[i]=logic_limit_sample(&limiter,mix[i]);
        if (recording_count) {
            mic_monitor_feed(recording, recording_count);
            recorder_feed(recording, recording_count);
        }
        size_t offset = 0;
        while (offset < count) {
            size_t written = 0;
            err = pcb2_audio_write(speaker + offset, count - offset, &written, 100); offset += written;
            if (err != ESP_OK || !written) break;
        }
        if (measured >= KEYPAD_RATE / 10) {
            app_audio_meter(20 * log10(fmax(sqrt(sum / measured), 0.00003162)), peak);
            measured = 0; sum = 0; peak = 0;
        }
    }
}
esp_err_t audio_worker_start(void) {
    esp_err_t err = pcb2_audio_init(KEYPAD_RATE);
    if (err != ESP_OK) return err;
    commands = xQueueCreate(24, sizeof(sound_command_t));
    track.ring = heap_caps_malloc(SHOW_TRACK_RING, MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT); // Without it clips are silent.
    if (!commands || xTaskCreatePinnedToCore(worker, "keypad-audio", 6144, NULL, 6, NULL, 1) != pdPASS) {
        if (commands) vQueueDelete(commands);
        commands = NULL; pcb2_audio_deinit(); return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
