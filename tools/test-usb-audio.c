// Run from source root with tcc -run tools/test-usb-audio.c. No real USB.
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <string.h>
#include <math.h>
#define powf(a,b) ((float)pow((a),(b)))
#define KN_UAC_TEST
#define DMA_ATTR
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
#define CONTROL_STAGE_SETUP 1
#define CONTROL_STAGE_DATA 2
#define CONTROL_STAGE_ACK 3
#define XFER_RESULT_SUCCESS 0
typedef unsigned xfer_result_t;
typedef struct {uint8_t size,type,bInterfaceNumber,alt,n,bInterfaceClass;} tusb_desc_interface_t;
typedef struct {uint8_t size,type,bEndpointAddress;} tusb_desc_endpoint_t;
typedef struct {uint8_t bmRequestType,bRequest;uint16_t wValue,wIndex,wLength;} tusb_control_request_t;
typedef struct {
    const char *name;
    void (*init)(void);bool (*deinit)(void);void (*reset)(uint8_t);
    uint16_t (*open)(uint8_t,const tusb_desc_interface_t*,uint16_t);
    bool (*control_xfer_cb)(uint8_t,uint8_t,const tusb_control_request_t*);
    bool (*xfer_cb)(uint8_t,uint8_t,xfer_result_t,uint32_t);
    void *sof;
} usbd_class_driver_t;
static unsigned allocs,activation,rx,tx;
static bool sof;
static bool usbd_edpt_iso_alloc(int p,int e,int size){assert(!p && (e==4?size==192:e==132&&size==96));allocs++;return true;}
static bool usbd_edpt_iso_activate(int p,const tusb_desc_endpoint_t *d){assert(!p && d->size==9 && d->type==5);activation++;return true;}
static bool usbd_edpt_xfer(int p,int ep,uint8_t *buf,unsigned bytes){
    assert(!p && buf);if(ep==4){assert(bytes==192);rx++;}else{assert(ep==132 && bytes==96);tx++;}return true;
}
static void tud_sof_cb_enable(bool en){sof=en;}
static bool tud_control_xfer(int p,const tusb_control_request_t *q,uint8_t *buf,unsigned len){assert(!p && buf && len==q->wLength);return true;}
static bool tud_control_status(int p,const tusb_control_request_t *q){assert(!p && !q->wLength);return true;}
#include "../firmware/keyboard/main/usb_audio.c"
static bool request(int type,int req,int val,int idx,int len,int data){
    tusb_control_request_t q={type,req,val,idx,len};
    if(!control(0,1,&q))return false;
    if(!(type&128) && len){ctrl[0]=data;ctrl[1]=data>>8;ctrl[2]=data>>16;}
    return (!len || control(0,2,&q)) && control(0,3,&q);
}
static void alt(int itf,int on){
    assert(request(1,11,on,itf,0,0));
    assert(request(129,10,0,itf,1,0)&&ctrl[0]==on);
}
static int16_t input[128];static int32_t mix[128];
static void tick(int expected){
    memset(mix,0,sizeof(mix));
    for(int i=0;i<96;i+=2){out_buf[i]=15000;out_buf[i+1]=-5000;}
    assert(transfer(0,4,0,192));
    kn_audio_process(input,mix,48,50);
    assert(transfer(0,132,0,96));
    if(expected>=0)for(int i=0;i<48;i++)assert(mix[i]==expected);
    tud_sof_cb(0);
}
int main(void){
    const uint8_t raw[]={KN_AUDIO_DESC};uint8_t n=0;
    assert(sizeof(raw)==192);
    const usbd_class_driver_t *d=usbd_app_driver_get_cb(&n);assert(n==1);
    d->init();
    assert(d->open(0,(const tusb_desc_interface_t*)raw,192)==0);
    assert(d->open(0,(const tusb_desc_interface_t*)(raw+8),184)==184&&allocs==2);
    for(int i=0;i<128;i++)input[i]=-2345;
    assert(!request(1,11,2,4,0,0));
    assert(!request(33,1,512,0x203,2,256));
    assert(!request(33,1,512,0x203,1,0));
    assert(!request(33,1,512,0x303,2,0));
    assert(request(0xa1,0x82,512,0x203,2,0)&&ctrl[1]==196);
    assert(request(0xa1,0x84,512,0x503,2,0)&&ctrl[1]==1);
    assert(request(34,1,256,4,3,48000));assert(!request(34,1,256,4,3,44100));
    alt(4,1);alt(5,1);assert(sof);
    for(int i=0;i<600;i++)tick(i>10?2500:-1);
    assert(in_buf[12]==-2345 && rx==601 && tx==601);
    assert(request(33,1,256,0x503,1,1));tick(2500);assert(in_buf[20]==0);
    assert(request(33,1,256,0x503,1,0));tick(2500);assert(in_buf[20]==0);
    assert(request(33,1,512,0x203,2,-6*256));tick(-1);assert(mix[3]>=1252&&mix[3]<=1254);
    assert(request(33,1,256,0x203,1,1));tick(0);
    assert(request(33,1,256,0x203,1,0));tick(0);
    assert(request(33,1,512,0x203,2,0));
    tud_suspend_cb(false);kn_stream_status_t status[2];kn_audio_status(status);assert(!status[0].active&&!status[1].active);
    tud_resume_cb();tick(0);
    unsigned last=activation;for(int i=0;i<17;i++)tud_sof_cb(i);
    assert(activation==last+2);tick(0);
    alt(4,0);assert(sof);alt(5,0);assert(!sof);
    memset(mix,0,sizeof(mix));mix[0]=71;kn_audio_process(input,mix,128,100);assert(mix[0]==71&&!streams[1].used);
    for(int j=-1;j<=1;j+=2){
        alt(4,1);alt(5,1);
        unsigned errors=streams[0].info.gaps+streams[1].info.gaps;
        int remaining=0;
        for(int i=0;i<30000;i++){
            assert(transfer(0,4,0,192));assert(transfer(0,132,0,96));tud_sof_cb(i);
            remaining+=48+(i%35==0?j:0);
            while(remaining>=128){memset(mix,0,sizeof(mix));kn_audio_process(input,mix,128,100);remaining-=128;}
        }
        assert(streams[0].info.gaps+streams[1].info.gaps==errors);
        assert(streams[0].used>120 && streams[0].used<870 && streams[1].used>120 && streams[1].used<870);
        alt(4,0);alt(5,0);
    }
    reset(0);assert(!streams[0].info.active && !streams[1].info.active);
    puts("PASS UAC1 descriptors, control requests, 48 kHz duplex PCM, mix, mute, volume, suspend, rearm, alternate settings and 60s simulated clock drift");
    return 0;
}
