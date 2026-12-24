#include "usb_audio.h"
#include <string.h>
#include <math.h>
#ifndef KN_UAC_TEST
#include "tinyusb.h"
#include "device/usbd_pvt.h"
#include "freertos/FreeRTOS.h"
#include "esp_attr.h"
#endif

// The device and PC clocks are independent. A short elastic PCM queue on
// each path tracks drift by interpolating around the target fill level.
enum { PLAY=0, CAPTURE=1, CAP=1024, MASK=CAP-1, PRIME=384 };
typedef struct {
    kn_stream_status_t info;
    int32_t gain;
    unsigned pos, used, phase;
    bool primed;
    int16_t pcm[CAP];
} audio_ring_t;
static audio_ring_t streams[2];
static portMUX_TYPE audio_lock=portMUX_INITIALIZER_UNLOCKED;
static bool paused;
static DMA_ATTR int16_t out_buf[96], in_buf[48];
static DMA_ATTR uint8_t ctrl[4];
static const tusb_desc_endpoint_t *eps[2];
static uint8_t idle_ms[2];

static void flush(audio_ring_t *r) {
    r->pos=r->phase=r->used=0;
    r->primed=false;
}
static void push(audio_ring_t *r,int16_t sample) {
    if(r->used==CAP){
        r->pos=(r->pos+CAP-PRIME)&MASK;
        r->used=PRIME;
        r->info.gaps++;
    }
    r->pcm[(r->pos+r->used)&MASK]=sample;
    r->used++;
}
static void consume(audio_ring_t *r,int16_t *out,unsigned count) {
    memset(out,0,count*sizeof(*out));
    if(!r->primed && r->used<PRIME)return;
    r->primed=true;
    int delta=(int)r->used-(PRIME+(int)count/2);
    int adjust=delta>80?delta-80:delta< -80?delta+80:0;
    int step=65536+(adjust>192?384:adjust< -192?-384:adjust*2);
    for(unsigned i=0;i<count;i++){
        if(r->used<2){flush(r);r->info.gaps++;break;}
        int32_t a=r->pcm[r->pos],b=r->pcm[(r->pos+1)&MASK];
        int32_t sample=(a*(65536-(int)r->phase)+b*(int)r->phase)/65536;
        if(!r->info.muted)out[i]=(sample*r->gain)/32768;
        r->phase+=step;
        unsigned n=r->phase>>16;
        r->phase&=65535;
        r->pos=(r->pos+n)&MASK;
        r->used-=n;
    }
}
void kn_audio_process(const int16_t *mic,int32_t *mix,size_t count,unsigned volume) {
    int16_t music[128]={0};
    if(!count || count>128)return;
    portENTER_CRITICAL(&audio_lock);
    if(!paused && streams[CAPTURE].info.active && !streams[CAPTURE].info.muted)
        for(size_t i=0;i<count;i++)push(&streams[CAPTURE],mic[i]);
    if(!paused && streams[PLAY].info.active)consume(&streams[PLAY],music,count);
    portEXIT_CRITICAL(&audio_lock);
    int scale=volume>100?100:(int)volume;
    for(size_t i=0;i<count;i++)mix[i]+=music[i]*scale/100;
}
void kn_audio_status(kn_stream_status_t out[2]){
    portENTER_CRITICAL(&audio_lock);
    for(int i=0;i<2;i++){
        out[i]=streams[i].info;
        if(paused)out[i].active=false;
    }
    portEXIT_CRITICAL(&audio_lock);
}
static void reset(uint8_t port){
    (void)port;
    portENTER_CRITICAL(&audio_lock);
    paused=false;
    for(unsigned i=0;i<2;i++){
        flush(&streams[i]);streams[i].gain=32768;
        streams[i].info=(kn_stream_status_t){0};
        idle_ms[i]=0;eps[i]=NULL;
    }
    portEXIT_CRITICAL(&audio_lock);
}
static void init(void){reset(0);}
static bool deinit(void){reset(0);return true;}
static uint16_t open_audio(uint8_t port,const tusb_desc_interface_t *desc,uint16_t len){
    const unsigned total=KN_AUDIO_LENGTH-8;
    if(desc->bInterfaceNumber!=KN_AC || desc->bInterfaceClass!=1 || len<total)return 0;
    const uint8_t *base=(const uint8_t*)desc;
    for(unsigned d=0;d<2;d++){
        // The standard 9-byte endpoint precedes the 7-byte class endpoint.
        eps[d]=(const tusb_desc_endpoint_t*)(base+9+71+52*(d+1)-16);
        if(eps[d]->bEndpointAddress!=(d?KN_IN:KN_OUT) ||
           !usbd_edpt_iso_alloc(port,eps[d]->bEndpointAddress,d?KN_IN_BYTES:KN_OUT_BYTES))return 0;
    }
    return total;
}
static bool queue_packet(uint8_t port,unsigned d){
    if(d==CAPTURE){
        portENTER_CRITICAL(&audio_lock);
        consume(&streams[d],in_buf,KN_USB_FRAMES);
        portEXIT_CRITICAL(&audio_lock);
        return usbd_edpt_xfer(port,KN_IN,(uint8_t*)in_buf,KN_IN_BYTES);
    }
    return usbd_edpt_xfer(port,KN_OUT,(uint8_t*)out_buf,KN_OUT_BYTES);
}
static bool switch_alt(uint8_t port,unsigned d,bool on){
    if(!eps[d])return false;
    audio_ring_t *r=&streams[d];
    bool was=r->info.active;
    portENTER_CRITICAL(&audio_lock);
    r->info.active=false;
    flush(r);idle_ms[d]=0;
    portEXIT_CRITICAL(&audio_lock);
    // The S3 DWC2 driver reserves FIFO once. Reactivation aborts any
    // pending transaction and clears TinyUSB's endpoint busy flag.
    if((was||on) && !usbd_edpt_iso_activate(port,eps[d]))return false;
    if(on && !queue_packet(port,d))return false;
    portENTER_CRITICAL(&audio_lock);
    r->info.active=on;
    portEXIT_CRITICAL(&audio_lock);
    tud_sof_cb_enable(streams[PLAY].info.active || streams[CAPTURE].info.active);
    return true;
}
static bool transfer(uint8_t port,uint8_t ep,xfer_result_t result,uint32_t bytes){
    if(ep!=KN_OUT && ep!=KN_IN)return false;
    unsigned d=ep==KN_IN;
    audio_ring_t *r=&streams[d];
    if(!r->info.active||paused)return true;
    idle_ms[d]=0;
    portENTER_CRITICAL(&audio_lock);
    if(result!=XFER_RESULT_SUCCESS || (d==PLAY && (bytes!=KN_OUT_BYTES)) ||
       (d==CAPTURE && bytes!=KN_IN_BYTES))r->info.gaps++;
    else{
        r->info.packets++;
        if(d==PLAY){
            for(unsigned j=0;j<96;j+=2)push(r,((int32_t)out_buf[j]+out_buf[j+1])/2);
        }
    }
    portEXIT_CRITICAL(&audio_lock);
    return queue_packet(port,d);
}
// This is TinyUSB's deferred task callback, never the ISR class callback.
void tud_sof_cb(uint32_t frame){
    (void)frame;
    if(paused)return;
    for(unsigned d=0;d<2;d++){
        if(!streams[d].info.active || ++idle_ms[d]<16)continue;
        portENTER_CRITICAL(&audio_lock);
        streams[d].info.gaps++;
        portEXIT_CRITICAL(&audio_lock);
        switch_alt(0,d,true);
    }
}
void tud_suspend_cb(bool wake){
    (void)wake;
    portENTER_CRITICAL(&audio_lock);
    paused=true;flush(&streams[0]);flush(&streams[1]);
    portEXIT_CRITICAL(&audio_lock);
}
void tud_resume_cb(void){
    portENTER_CRITICAL(&audio_lock);
    paused=false;
    portEXIT_CRITICAL(&audio_lock);
    for(unsigned d=0;d<2;d++)if(streams[d].info.active)switch_alt(0,d,true);
}
static bool control(uint8_t port,uint8_t stage,const tusb_control_request_t *q){
    uint8_t req=q->bRequest, type=q->bmRequestType;
    uint16_t val=q->wValue, idx=q->wIndex, len=q->wLength;
    if(stage==CONTROL_STAGE_ACK)return true;
    if((type==0x81 || type==1) && idx>=KN_AC && idx<=KN_MIC){
        if(stage!=CONTROL_STAGE_SETUP)return true;
        if(type==0x81 && req==10 && val==0 && len==1){
            ctrl[0]=idx==KN_AC?0:streams[idx-KN_SP].info.active;
            return tud_control_xfer(port,q,ctrl,1);
        }
        if(type==1 && req==11 && !len && val<=1){
            if(idx==KN_AC ? val!=0 : !switch_alt(port,idx-KN_SP,val!=0))return false;
            return tud_control_status(port,q);
        }
        return false;
    }
    // Fixed-rate PCM. Accept hosts that still query/set the sole rate.
    if((idx==KN_IN || idx==KN_OUT) && val==0x100 && len==3){
        if(type==0xa2 && req==0x81){
            if(stage!=CONTROL_STAGE_SETUP)return true;
            ctrl[0]=0x80;ctrl[1]=0xbb;ctrl[2]=0;
            return tud_control_xfer(port,q,ctrl,3);
        }
        if(type==0x22 && req==1){
            if(stage==CONTROL_STAGE_SETUP)return tud_control_xfer(port,q,ctrl,3);
            return ctrl[0]==0x80 && ctrl[1]==0xbb && ctrl[2]==0;
        }
    }
    if((idx!=0x203 && idx!=0x503) || (val!=0x100 && val!=0x200))return false;
    bool mute=val==0x100;
    if(len!=(mute?1:2))return false;
    audio_ring_t *r=&streams[idx==0x503];
    if(type==0x21 && req==1){
        if(stage==CONTROL_STAGE_SETUP)return tud_control_xfer(port,q,ctrl,len);
        int16_t db=(int16_t)(ctrl[0]|((uint16_t)ctrl[1]<<8));
        if(mute && ctrl[0]>1)return false;
        if(!mute && db!=-32768 && (db>0 || db< -60*256))return false;
        int gain=mute?0:db==-32768?0:(int)(32768.0f*powf(10.0f,db/5120.0f)+0.5f);
        portENTER_CRITICAL(&audio_lock);
        if(mute){r->info.muted=ctrl[0]!=0;flush(r);}
        else {r->info.db256=db;r->gain=gain;}
        portEXIT_CRITICAL(&audio_lock);
        return true;
    }
    if(type!=0xa1 || req<0x81 || req>0x84 || (mute && req!=0x81))return false;
    if(stage!=CONTROL_STAGE_SETUP)return true;
    int16_t answer=mute?r->info.muted:req==0x81?r->info.db256:req==0x82?-60*256:req==0x83?0:256;
    ctrl[0]=(uint8_t)answer;ctrl[1]=(uint16_t)answer>>8;
    return tud_control_xfer(port,q,ctrl,len);
}
static const usbd_class_driver_t driver={
    .name="KeyNest UAC1",.init=init,.deinit=deinit,.reset=reset,.open=open_audio,
    .control_xfer_cb=control,.xfer_cb=transfer,.sof=NULL
};
const usbd_class_driver_t *usbd_app_driver_get_cb(uint8_t *count){
    *count=1;
    return &driver;
}
