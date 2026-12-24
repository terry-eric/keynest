// screen_link.c against a simulated screen with its own speed, input buffer and drawing time.
#include "screen_link.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    double time; // Milliseconds.
    unsigned host_baud, baud, best, fastest; // best: fastest reliable speed. fastest: fastest accepted speed.
    bool power, connect, knows_cirs, saved_error;
    uint8_t in[8192], out[4096];
    double ready[8192], busy, out_at[4096], draw_ms;
    unsigned in_head, in_tail, out_head, out_tail, buffer, peak, overflow, drawn, bad, rate_changes;
    uint8_t line[256];
    unsigned used, ends, noise;
} sim_t;
static void respond(sim_t *s,const void *bytes,unsigned n) {
    double at=s->busy>s->time?s->busy:s->time;
    for (unsigned i=0;i<n;++i) {
        at+=10000.0/s->baud;
        s->out[s->out_tail%4096]=((const uint8_t*)bytes)[i]; s->out_at[s->out_tail++%4096]=at;
        assert(s->out_tail-s->out_head<4096);
    }
}
static void execute(sim_t *s) {
    char text[256];
    memcpy(text,s->line,s->used); text[s->used]=0;
    unsigned baud;
    if (!s->used) return;
    if (!strcmp(text,"sendme")) respond(s,"\x66\x00\xff\xff\xff",5);
    else if (!strcmp(text,"connect")) { if (s->connect) { const char *m="comok 1,30601-0,TJC4827T043_011R,52,61488,D264B8204F0E1828,16777216\xff\xff\xff"; respond(s,m,strlen(m)); } }
    else if (!strncmp(text,"baud=",5)) { // Only whole, listed values are accepted.
        static const unsigned known[]={9600,115200,230400,512000,921600};
        char exact[24];
        baud=atoi(text+5); snprintf(exact,sizeof(exact),"baud=%u",baud);
        bool ok=!strcmp(text,exact) && baud<=s->fastest;
        for (int i=0,listed=0;i<5;++i) { listed|=known[i]==baud; if (i==4) ok=ok && listed; }
        if (ok) { s->baud=baud; ++s->rate_changes; } else respond(s,"\x1a\xff\xff\xff",4);
    }
    else if (!strncmp(text,"fill ",5) || !strncmp(text,"cls ",4) || (s->knows_cirs && !strncmp(text,"cirs ",5))) { s->busy+=s->draw_ms; ++s->drawn; }
    else { ++s->bad; respond(s,"\x00\xff\xff\xff",4); }
}
static void run(sim_t *s) { // The screen handles input that has arrived by now.
    while (s->in_head!=s->in_tail && s->ready[s->in_head%8192]<=s->time) {
        double at=s->ready[s->in_head%8192];
        if (s->busy>s->time) break;
        if (s->busy<at) s->busy=at;
        uint8_t b=s->in[s->in_head++%8192];
        if (b==0xff) { if (++s->ends==3) { execute(s); s->used=s->ends=0; } continue; }
        s->ends=0;
        if (s->used<sizeof(s->line)-1) s->line[s->used++]=b;
    }
}
static void advance(sim_t *s,double ms) { for (double to=s->time+ms;s->time<to;) { s->time+=.05; run(s); } }
static bool clean(sim_t *s) { // Wrong or too fast speeds damage bytes.
    if (s->host_baud!=s->baud) return false;
    s->noise^=s->noise<<13; s->noise^=s->noise>>17; s->noise^=s->noise<<5;
    return s->baud<=s->best || s->noise%23;
}
static void do_write(void *to,const void *bytes,size_t n) {
    sim_t *s=to;
    for (size_t i=0;i<n;++i) {
        advance(s,10000.0/s->host_baud);
        if (!s->power) continue;
        if (s->in_tail-s->in_head>=s->buffer) { ++s->overflow; respond(s,"\x24\xff\xff\xff",4); continue; }
        uint8_t b=((const uint8_t*)bytes)[i];
        s->in[s->in_tail%8192]=clean(s)?b:(uint8_t)(b*7+13); s->ready[s->in_tail++%8192]=s->time;
        if (s->in_tail-s->in_head>s->peak) s->peak=s->in_tail-s->in_head;
        run(s);
    }
}
static int do_read(void *to,uint8_t *out,int capacity,unsigned wait) {
    sim_t *s=to;
    int n=0;
    double until=s->time+wait;
    for (;;) {
        run(s);
        while (n<capacity && s->out_head!=s->out_tail && s->out_at[s->out_head%4096]<=s->time) {
            uint8_t b=s->out[s->out_head++%4096];
            if (!s->power) continue;
            out[n++]=clean(s)?b:(uint8_t)(b*5+3);
        }
        if (n || s->time>=until) return n;
        advance(s,.05);
    }
}
static void do_rate(void *to,unsigned baud) { sim_t *s=to; s->host_baud=baud; s->out_head=s->out_tail; }
static uint32_t do_now(void *to) { return (uint32_t)((sim_t*)to)->time; }
static void do_pause(void *to,unsigned ms) { advance(to,ms); }
static const link_io_t io={do_read,do_write,do_rate,do_now,do_pause};
static unsigned seed=1;
static void screen(sim_t *s,unsigned baud,unsigned fastest,unsigned best) {
    memset(s,0,sizeof(*s));
    s->power=s->connect=s->knows_cirs=true; s->baud=baud; s->host_baud=9600; s->fastest=fastest; s->best=best; s->buffer=1024; s->draw_ms=.4; s->noise=seed*2654435761u;
}
static bool wait_up(screen_link_t *l,sim_t *s,int limit) {
    for (int i=0;i<limit;++i) { if (link_poll(l)) return true; advance(s,40); }
    return false;
}
int main(void) {
    static sim_t s;
    screen_link_t l;
    // Fresh screen: find it at 9600, learn its model and reach the fastest speed.
    screen(&s,9600,921600,921600); link_init(&l,io,&s);
    assert(wait_up(&l,&s,3) && l.baud==921600 && s.baud==921600 && !strcmp(l.model,"TJC4827T043_011R") && l.repaint);
    // Continuous drawing is confirmed in steps, so the input buffer never overflows.
    s.draw_ms=3;
    for (int i=0;i<3000;++i) assert(link_send(&l,"fill 100,100,200,100,65535"));
    assert(link_sync(&l) && s.drawn==3000 && !s.overflow && !s.bad && s.peak<=720);
    // The ESP32 restarts while the screen keeps its speed.
    s.draw_ms=.4; link_init(&l,io,&s);
    assert(wait_up(&l,&s,12) && l.baud==921600);
    // The screen loses power and comes back at 9600.
    s.power=false; for (int i=0;i<80;++i) { link_poll(&l); advance(&s,40); }
    assert(!l.up && !link_send(&l,"cls 0") && !link_sync(&l));
    s.power=true; s.baud=9600; s.in_head=s.in_tail; s.used=s.ends=0;
    assert(wait_up(&l,&s,30) && l.baud==921600);
    // A noisy fastest speed is refused and the next reliable one is kept.
    const unsigned tops[]={512000,230400,115200,9600};
    for (seed=1;seed<=10;++seed) for (int i=0;i<4;++i) {
        screen(&s,9600,921600,tops[i]); link_init(&l,io,&s);
        assert(wait_up(&l,&s,200) && l.baud==tops[i] && s.baud==tops[i]);
        s.drawn=s.bad=0;
        for (int k=0;k<200;++k) assert(link_send(&l,"fill 1,1,2,2,3"));
        assert(link_sync(&l) && s.drawn==200 && !s.bad);
    }
    seed=1;
    // Screens that reject faster speeds stay at the factory one.
    screen(&s,9600,115200,115200); link_init(&l,io,&s);
    assert(wait_up(&l,&s,20) && l.baud==115200);
    screen(&s,9600,9600,9600); s.connect=false; link_init(&l,io,&s);
    assert(wait_up(&l,&s,20) && l.baud==9600 && !l.model[0]);
    // The link becomes unreliable later and slows down without help.
    screen(&s,9600,921600,921600); link_init(&l,io,&s);
    assert(wait_up(&l,&s,3) && l.baud==921600);
    s.best=230400;
    for (int i=0;i<400 && (l.baud>230400 || !l.up);++i) { link_poll(&l); for (int k=0;k<10;++k) link_send(&l,"fill 1,1,2,2,3"); link_sync(&l); advance(&s,40); }
    assert(wait_up(&l,&s,30) && l.baud<=230400 && l.baud>9600);
    // An unknown command is not a reason to slow down.
    screen(&s,9600,921600,921600); s.knows_cirs=false; link_init(&l,io,&s);
    assert(wait_up(&l,&s,3));
    for (int i=0;i<200;++i) { assert(link_poll(&l)); link_send(&l,"cirs 100,100,20,65535"); link_sync(&l); advance(&s,40); }
    assert(l.baud==921600 && l.errors>=200);
    // Nothing connected: every call returns quickly.
    screen(&s,9600,921600,921600); s.power=false; link_init(&l,io,&s);
    double from=s.time;
    for (int i=0;i<10;++i) assert(!link_poll(&l));
    assert(s.time-from<4000);
    puts("PASS: screen speed search, fallback, flow control and restart");
    return 0;
}
