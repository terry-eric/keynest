#include "display.h"
#include "panel.h"
#include "app.h"
#include "recorder.h"
#include "macro_store.h"
#include "usb_audio.h"
#include "pcb2_pins.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdarg.h>
#include <stdatomic.h>

#define PORT UART_NUM_1
static atomic_uint pressed, online;
bool display_online(void) { return atomic_load(&online) != 0; }
void display_press(uint8_t mask) { if (mask) atomic_fetch_or(&pressed,mask); }

static void send_cmd(const char *fmt, ...) {
    char buf[112];
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(buf,sizeof(buf)-3,fmt,args);
    va_end(args);
    if (n<=0 || n>=(int)sizeof(buf)-3) return;
    memset(buf+n,0xff,3);
    uart_write_bytes(PORT,buf,n+3);
}

static void screen_task(void *unused) {
    panel_decoder_t parser={0};
    panel_view_t last={0};
    bool painted=false;
    int64_t probe=0, valid_until=0, until[4]={0};
    for (;;) {
        int64_t now=esp_timer_get_time()/1000;
        if (now>=probe) {
            send_cmd("sendme");
            probe=now+2000;
        }
        uint8_t rx[64];
        int n=uart_read_bytes(PORT,rx,sizeof(rx),0);
        for (int i=0;i<n;i++) {
            if (panel_byte(&parser,rx[i])) valid_until=parser.page==0 ? now+5200 : 0;
            if (rx[i]==0x88) painted=false; // screen startup notification
        }
        bool live=now<valid_until;
        atomic_store(&online,live);
        unsigned edges=atomic_exchange(&pressed,0);
        if (live) {
            app_snapshot_t s;
            recorder_status_t r;
            app_snapshot(&s);
            recorder_snapshot(&r);
            panel_view_t v={.profile=s.profile,.usb=usb_keyboard_connected(),.sd=r.sd_ready,
                .dirty=s.dirty,.volume=s.config.volume,.brightness=s.config.brightness,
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
            panel_draw(send_cmd,&v,painted ? &last : NULL);
            last=v;
        }
        painted=live;
        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

void display_start(void) {
    uart_config_t cfg={.baud_rate=PCB2_DISPLAY_BAUD,.data_bits=UART_DATA_8_BITS,
        .parity=UART_PARITY_DISABLE,.stop_bits=UART_STOP_BITS_1,
        .flow_ctrl=UART_HW_FLOWCTRL_DISABLE,.source_clk=UART_SCLK_DEFAULT};
    if (uart_param_config(PORT,&cfg)!=ESP_OK ||
        uart_set_pin(PORT,PCB2_PIN_DISP_TX,PCB2_PIN_DISP_RX,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE)!=ESP_OK ||
        uart_driver_install(PORT,512,0,0,NULL,0)!=ESP_OK) return;
    // TX may wait for the UART. No keyboard task ever waits for the screen.
    if (xTaskCreate(screen_task,"cn4",4096,NULL,2,NULL)!=pdPASS) uart_driver_delete(PORT);
}
