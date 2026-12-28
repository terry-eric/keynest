#include "display.h"
#include "panel_usage.h"
#include "app.h"
#include "recorder.h"
#include "macro_store.h"
#include "screen_link.h"
#include "show_store.h"
#include "usb_audio.h"
#include "pcb2_pins.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdarg.h>
#include <stdatomic.h>

#define PORT UART_NUM_1
#define FRAME_MS 33
static atomic_uint pressed, online, press_at[4];
static screen_link_t screen_link;
static portMUX_TYPE info_lock=portMUX_INITIALIZER_UNLOCKED;
static display_info_t info;
static usage_t usage; // Guarded by info_lock.
static int64_t usage_time; // 0 until the first one.
// Programs keep their state in PSRAM. Only the screen task uses it.
typedef struct {
    show_t show;
    show_host_t host;
    show_text_t words[SHOW_STORE_WORDS];
    uint8_t bits[SHOW_STORE_WORDS][SHOW_WORD_BYTES];
} stage_t;
static stage_t *stage;
static struct { bool on, repeat; unsigned slot; uint32_t at, size; } feed; // The clip sound on its way to the audio task.

static uint32_t millis(void) { return (uint32_t)(esp_timer_get_time()/1000); }
bool display_online(void) { return atomic_load(&online) != 0; }
void display_press(uint8_t mask) {
    if (!mask) return;
    // Games need the moment of the press, not the moment of the next frame.
    for (unsigned i=0;i<4;++i) if (mask>>i&1) atomic_store(&press_at[i],millis());
    atomic_fetch_or(&pressed,mask);
}
void display_info(display_info_t *out) {
    portENTER_CRITICAL(&info_lock);
    *out=info;
    portEXIT_CRITICAL(&info_lock);
}

void display_usage(const usage_t *next) {
    portENTER_CRITICAL(&info_lock);
    usage=*next; usage_time=esp_timer_get_time();
    portEXIT_CRITICAL(&info_lock);
}
int32_t display_usage_age(void) {
    portENTER_CRITICAL(&info_lock);
    const int64_t from=usage_time;
    portEXIT_CRITICAL(&info_lock);
    return from ? (int32_t)((esp_timer_get_time()-from)/1000000) : -1;
}

static int port_read(void *unused, uint8_t *out, int capacity, unsigned wait_ms) {
    int n=uart_read_bytes(PORT,out,1,pdMS_TO_TICKS(wait_ms));
    size_t more=0;
    if (n!=1) return 0;
    uart_get_buffered_data_len(PORT,&more);
    if (more>(size_t)capacity-1) more=capacity-1;
    int rest=more ? uart_read_bytes(PORT,out+1,more,0) : 0;
    return rest>0 ? rest+1 : 1;
}
static void port_write(void *unused, const void *bytes, size_t count) { uart_write_bytes(PORT,bytes,count); }
static void port_rate(void *unused, unsigned baud) {
    uart_wait_tx_done(PORT,pdMS_TO_TICKS(300));
    uart_set_baudrate(PORT,baud);
    uart_flush_input(PORT);
}
static uint32_t port_now(void *unused) { return millis(); }
static void port_pause(void *unused, unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

static void send_cmd(const char *fmt, ...) {
    char buf[112];
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(buf,sizeof(buf)-3,fmt,args);
    va_end(args);
    if (n>0 && n<(int)sizeof(buf)-3) link_send(&screen_link,buf);
}
static void usage_page(const app_snapshot_t *s, const panel_style_t *style, bool begin) {
    static usage_t copy;
    static usage_drawn_t drawn;
    const int32_t age=display_usage_age();
    portENTER_CRITICAL(&info_lock);
    copy=usage;
    portEXIT_CRITICAL(&info_lock);
    if (begin) memset(&drawn,0,sizeof(drawn));
    const usage_view_t v={.page=style->layout-PANEL_USAGE,.data=age<0?NULL:&copy,.age=age<0?0:age,.dim=style->dim,.theme=style->theme,.hint=s->hint,
        .volume=s->config.volume,.brightness=s->config.brightness,.mic_gain=s->config.mic_gain};
    usage_draw(send_cmd,&v,&drawn);
}
static void show_send(void *unused, const char *command) { link_send(&screen_link,command); }
static void show_sound(void *unused, unsigned id, int shift) { audio_show_sound(id,shift); }
static void show_track(void *unused, unsigned slot, bool repeat) {
    show_media_t m;
    feed.on=show_store_media(slot,&m) && m.audio;
    feed.repeat=repeat; feed.slot=slot; feed.at=0; feed.size=feed.on?m.audio:0;
    show_track_begin(audio_show_track());
}
// About 200 bytes play during one frame. The rest waits for slow frames.
static void feed_track(void) {
    show_track_t *track=audio_show_track();
    uint8_t part[SHOW_TRACK_BLOCK];
    if (feed.on && feed.repeat && feed.at>=feed.size && show_track_room(track)==SHOW_TRACK_RING) {
        feed.at=0;
        show_track_begin(track);
    }
    for (unsigned i=0;i<8 && feed.on && feed.at<feed.size && show_track_room(track)>=sizeof(part);++i) {
        if (!show_store_audio(feed.slot,feed.at,part,sizeof(part))) { feed.on=false; return; }
        show_track_write(track,part,sizeof(part));
        feed.at+=sizeof(part);
    }
}
static void show_quiet(void) {
    feed.on=false;
    show_track_begin(audio_show_track());
    audio_show_sound(SHOW_FX_STOP,0);
}
// Words, colours and music for the program that starts now.
static void dress(const app_stage_t *now) {
    show_host_t *h=&stage->host;
    show_store_words(stage->words,stage->bits);
    memcpy(h->words,stage->words,sizeof(h->words));
    show_quiet();
    h->theme=NULL; h->tune=0; h->scene=0;
    h->sound=now->silent?NULL:show_sound; h->track=now->silent?NULL:show_track;
    if (!now->day) return;
    const unsigned day=now->day-1;
    show_days_t days;
    show_media_t m;
    app_get_days(&days);
    const show_text_t *greeting=show_day_greeting(day);
    h->words[0]=greeting?*greeting:stage->words[SHOW_WORDS+day];
    h->theme=show_day_theme(day); h->scene=show_day_scene(day,now->id);
    const show_day_music_t music=show_day_music(&days,day,now->id>=SHOW_MEDIA && show_store_media(now->id-SHOW_MEDIA,&m) && m.audio);
    h->tune=music.tune;
    if (!music.effects) h->sound=NULL;
    if (!music.track) h->track=NULL;
    if (music.clip>=0) show_track(NULL,music.clip,true);
}
static void stage_init(void) {
    stage=heap_caps_calloc(1,sizeof(*stage),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!stage) return; // The normal screen still works.
    stage->host=(show_host_t){.send=show_send,.media=show_store_media,.read=show_store_read,
        .grid=heap_caps_malloc(2*SHOW_CELLS*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT),
        .canvas=heap_caps_malloc(SCENE_CANVAS,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)};
    info.programs=true;
}
// Draws one frame. The amount of work follows what the screen really manages at this speed.
static void show_step(bool begin, const app_stage_t *now, unsigned edges) {
    static int budget;
    static uint32_t second;
    static unsigned frames;
    const int most=screen_link.baud/8100>4 ? screen_link.baud/8100 : 4; // About 27 bytes for each command.
    uint32_t when[4], from=millis();
    for (unsigned i=0;i<4;++i) when[i]=atomic_load(&press_at[i]);
    stage->host.local=app_local_time();
    if (begin) {
        dress(now);
        show_start(&stage->show,&stage->host,now->id,from,esp_random());
        budget=most; second=from; frames=0;
    }
    show_frame(&stage->show,from,budget,edges,when);
    feed_track();
    link_sync(&screen_link);
    uint32_t took=millis()-from;
    if (took>FRAME_MS+12) budget=budget*FRAME_MS/(int)took;
    else if (took<FRAME_MS) budget+=budget/8+1;
    if (budget<4) budget=4;
    if (budget>most) budget=most;
    ++frames;
    if (from-second>=1000) {
        portENTER_CRITICAL(&info_lock);
        info.fps=(frames*1000+500)/(from-second);
        portEXIT_CRITICAL(&info_lock);
        second=from; frames=0;
    }
    // Always leave at least one tick for the other tasks.
    vTaskDelay(took<FRAME_MS && pdMS_TO_TICKS(FRAME_MS-took) ? pdMS_TO_TICKS(FRAME_MS-took) : 1);
}

static void screen_task(void *unused) {
    panel_view_t last={0};
    bool painted=false, showing=false;
    uint8_t seen=0;
    int64_t until[4]={0};
    link_init(&screen_link,(link_io_t){port_read,port_write,port_rate,port_now,port_pause},NULL);
    stage_init();
    for (;;) {
        bool live=link_poll(&screen_link);
        int64_t now=esp_timer_get_time()/1000;
        atomic_store(&online,live);
        portENTER_CRITICAL(&info_lock);
        memcpy(info.model,screen_link.model,sizeof(info.model));
        info.baud=screen_link.up ? screen_link.baud : 0;
        info.errors=screen_link.errors;
        portEXIT_CRITICAL(&info_lock);
        if (screen_link.repaint) painted=showing=false; // The screen has lost its picture.
        screen_link.repaint=false;
        unsigned edges=atomic_exchange(&pressed,0);
        app_stage_t play;
        app_show_stage(&play);
        if (live && play.id && stage) {
            bool begin=!showing || play.serial!=seen;
            // The key that opened a program is not a move in its game.
            show_step(begin,&play,begin ? 0 : edges);
            showing=true; seen=play.serial; painted=false;
            continue;
        }
        if (showing) show_quiet();
        showing=false;
        if (live) {
            app_snapshot_t s;
            recorder_status_t r;
            app_snapshot(&s);
            recorder_snapshot(&r);
            panel_view_t v={.profile=s.profile,.usb=usb_keyboard_connected(),.sd=r.sd_ready,
                .dirty=s.dirty,.volume=s.config.volume,.brightness=s.config.brightness,
                .hint=s.hint,.mic_gain=s.config.mic_gain,
                .rec=r.state,.macro=macro_store_mask(),.keys=s.keys};
            memcpy(v.code,s.config.keycodes,4);
            memcpy(v.mod,s.config.modifiers,4);
            app_get_screen(&v.style);
            kn_stream_status_t paths[2];
            kn_audio_status(paths);
            v.mic=paths[1].muted||paths[1].db256<=-128*256 ? PANEL_MIC_MUTED :
                  paths[1].active ? PANEL_MIC_ON : PANEL_MIC_IDLE;
            for (unsigned i=0;i<4;i++) {
                const keypad_strip_t *strip=&s.config.mix[i];
                v.source[i]=strip->source<SOUND_COUNT ? strip->source : s.config.sound;
                v.level[i]=strip->level;
            }
            for (unsigned i=0;i<4;i++) {
                if (edges&(1u<<i)) until[i]=now+180;
                if (until[i]>now) v.keys|=1u<<i;
            }
            const bool same=painted && last.style.layout==v.style.layout;
            if (v.style.layout>=PANEL_USAGE) usage_page(&s,&v.style,!same);
            else panel_draw(send_cmd,&v,same ? &last : NULL);
            last=v;
        }
        painted=live && !screen_link.repaint;
        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

void display_start(void) {
    uart_config_t cfg={.baud_rate=PCB2_DISPLAY_BAUD,.data_bits=UART_DATA_8_BITS,
        .parity=UART_PARITY_DISABLE,.stop_bits=UART_STOP_BITS_1,
        .flow_ctrl=UART_HW_FLOWCTRL_DISABLE,.source_clk=UART_SCLK_DEFAULT};
    if (uart_param_config(PORT,&cfg)!=ESP_OK ||
        uart_set_pin(PORT,PCB2_PIN_DISP_TX,PCB2_PIN_DISP_RX,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE)!=ESP_OK ||
        uart_driver_install(PORT,1024,0,0,NULL,0)!=ESP_OK) return;
    uart_set_rx_timeout(PORT,2); // Confirmations are five bytes long and should arrive at once.
    // TX may wait for the UART. No keyboard task ever waits for the screen.
    if (xTaskCreate(screen_task,"cn4",6144,NULL,2,NULL)!=pdPASS) uart_driver_delete(PORT);
}
