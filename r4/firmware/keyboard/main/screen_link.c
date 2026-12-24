#include "screen_link.h"
#include <stdio.h>
#include <string.h>

// Fastest first. The last one is the factory speed, and "baud=" is not saved by the screen.
static const unsigned rates[LINK_RATES]={921600,512000,230400,115200,9600};
enum { WINDOW=700 }; // Smaller screens have a 1024 byte input buffer.
static const uint8_t end[3]={0xff,0xff,0xff};

static void command(screen_link_t *l,const char *text) {
    char out[116];
    size_t n=strlen(text);
    if (n>sizeof(out)-3) return;
    memcpy(out,text,n);
    memcpy(out+n,end,3);
    l->io.write(l->to,out,n+3);
}
// One reply ends with three 0xff bytes.
static void reply(screen_link_t *l) {
    const uint8_t *b=l->line;
    unsigned n=l->used;
    if (n==2 && b[0]==0x66) {
        l->page=b[1]; l->seen=l->io.now(l->to);
        if (l->pending) --l->pending;
    } else if (n>6 && !memcmp(b,"comok ",6)) { // comok touch,reserved,model,firmware,...
        unsigned from=6, field=0, k=0;
        for (;from<n && field<2;++from) if (b[from]==',') ++field;
        for (;from<n && b[from]!=',' && k<sizeof(l->model)-1;++from)
            if (b[from]>32 && b[from]<127 && b[from]!='"' && b[from]!='\\') l->model[k++]=b[from];
        l->model[k]=0;
    } else if (n==1 && b[0]==0x88) l->repaint=true; // The screen has just started.
    else if (n==1 && (b[0]==0 || b[0]==0x1a || b[0]==0x1e || b[0]==0x24)) {
        ++l->errors;
        if (l->faults<255) ++l->faults;
        if (b[0]==0x24 && l->window>200) l->window-=100; // Input buffer overflow.
    } else if (n==3 && !b[0] && !b[1] && !b[2]) l->repaint=true;
}
static void take(screen_link_t *l,unsigned wait) {
    uint8_t in[64];
    int n=l->io.read(l->to,in,sizeof(in),wait);
    for (int i=0;i<n;++i) {
        if (in[i]==0xff) {
            if (++l->ends==3) { reply(l); l->used=l->ends=0; }
            continue;
        }
        if (l->ends) l->used=l->ends=0; // An incomplete ending belongs to noise.
        if (l->used<sizeof(l->line)) l->line[l->used++]=in[i];
        else l->used=0;
    }
}
static bool answered(screen_link_t *l,unsigned timeout) {
    uint32_t from=l->io.now(l->to);
    while (l->pending) {
        uint32_t spent=l->io.now(l->to)-from;
        if (spent>=timeout) { l->pending=0; return false; }
        take(l,timeout-spent<10?timeout-spent:10);
    }
    l->waiting=0;
    return true;
}
static bool ping(screen_link_t *l,unsigned count,unsigned timeout) {
    l->pending=count;
    while (count--) command(l,"sendme");
    return answered(l,timeout);
}
static bool found(screen_link_t *l,unsigned baud) {
    l->io.rate(l->to,baud);
    l->used=l->ends=l->pending=0;
    for (int i=0;i<3;++i) {
        l->io.write(l->to,end,3); // Close whatever the screen has received as noise.
        if (ping(l,1,i?60:40)) { l->baud=baud; l->up=true; l->waiting=0; return true; }
    }
    return false;
}
static bool steady(screen_link_t *l) {
    for (int i=0;i<5;++i) if (!ping(l,8,120*10000u/l->baud+60)) return false;
    return true;
}
static bool move(screen_link_t *l,unsigned baud) {
    unsigned old=l->baud;
    char go[20], back[20];
    if (baud==old) return true;
    snprintf(go,sizeof(go),"baud=%u",baud);
    snprintf(back,sizeof(back),"baud=%u",old);
    // Leaving an unreliable speed may take several tries, because this command can be damaged too.
    for (int tries=old>baud?6:2;tries--;) {
        l->io.write(l->to,end,3);
        command(l,go);
        l->io.rate(l->to,baud);
        l->io.pause(l->to,60);
        if (found(l,baud)) return true;
        // The screen may have changed its speed without a usable answer, so ask it to return.
        for (int i=0;i<2;++i) { l->io.write(l->to,end,3); command(l,back); }
        l->io.rate(l->to,old);
        l->io.pause(l->to,60);
        if (!found(l,old)) { l->up=false; return false; } // link_poll() searches every speed again.
    }
    return false;
}
static int rung(unsigned baud) {
    int i=0;
    while (i<LINK_RATES-1 && rates[i]!=baud) ++i;
    return i;
}
// Settle at the fastest speed that stays reliable. False means searching again.
static bool climb(screen_link_t *l) {
    for (int i=0;i<LINK_RATES;++i) {
        if (l->refused>>i&1) continue;
        bool poor=l->refused>>rung(l->baud)&1;
        bool moved=move(l,rates[i]);
        if (moved && (rates[i]==9600 || steady(l))) {
            l->faults=0; l->repaint=true; l->checked=l->io.now(l->to);
            return true;
        }
        // From a poor speed the request itself may be lost, which says nothing about the next one.
        if (!moved && poor) break;
        if (rates[i]!=9600 && (moved || l->up || ++l->lost[i]>=2)) l->refused|=1u<<i;
        if (!l->up) break;
    }
    return l->up=false;
}
static void ask_model(screen_link_t *l) {
    l->io.write(l->to,end,3);
    command(l,"connect");
    uint32_t from=l->io.now(l->to);
    while (!l->model[0] && l->io.now(l->to)-from<300) take(l,10);
}
void link_init(screen_link_t *l,link_io_t io,void *to) {
    memset(l,0,sizeof(*l));
    l->io=io; l->to=to; l->window=WINDOW; l->baud=9600; l->page=255; l->scan=LINK_RATES-1;
}
bool link_poll(screen_link_t *l) {
    if (!l->up) {
        // The ESP32 or the screen may have restarted alone, so the speed is unknown.
        if (!found(l,rates[l->scan])) {
            // A screen stuck at an unusable speed may still understand this. Others receive noise.
            if (rates[l->scan]!=9600) command(l,"baud=9600");
            l->scan=(l->scan+1)%LINK_RATES;
            return false;
        }
        if (!l->model[0]) ask_model(l);
        l->scan=LINK_RATES-1;
        return climb(l) && l->page==0;
    }
    take(l,0);
    uint32_t now=l->io.now(l->to);
    if (now-l->checked>=2000) {
        l->checked=now;
        if (!ping(l,1,250) && !ping(l,1,600)) { l->up=false; return false; }
        if (l->faults>=4) { // Rejected commands: is the link unreliable, or is a command unknown?
            l->faults=0;
            if (!steady(l) && l->baud!=9600) {
                l->refused|=1u<<rung(l->baud);
                if (!climb(l)) return false;
            }
        }
    }
    return l->up && l->page==0;
}
bool link_sync(screen_link_t *l) {
    if (!l->up) return false;
    // Large areas take the screen a while, and slow speeds need time to send.
    unsigned timeout=(l->waiting+40)*10000u/l->baud+900;
    if (ping(l,1,timeout)) return true;
    l->io.write(l->to,end,3);
    if (ping(l,1,timeout)) { l->repaint=true; return true; }
    l->up=false;
    return false;
}
bool link_send(screen_link_t *l,const char *text) {
    size_t n=strlen(text)+3;
    if (l->waiting+n>l->window && !link_sync(l)) return false;
    if (!l->up) return false;
    command(l,text);
    l->waiting+=n;
    return true;
}
