#include "show.h"
#include "show_glyphs.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define RGB(r,g,b) ((unsigned)(((r)>>3)<<11|((g)>>2)<<5|(b)>>3))
#define BLACK 0u
#define WHITE 65535u
#define RED RGB(255,70,80)
#define ORANGE RGB(255,160,50)
#define YELLOW RGB(255,222,70)
#define GREEN RGB(70,230,130)
#define CYAN RGB(70,210,255)
#define PINK RGB(255,110,200)
#define NAVY RGB(24,32,60)
static const uint16_t party[6]={RED,ORANGE,YELLOW,GREEN,CYAN,PINK};
static const uint16_t lanes[4]={PINK,CYAN,GREEN,YELLOW};
static const uint8_t quarter[65]={0,3,6,9,12,16,19,22,25,28,31,34,37,40,43,46,49,51,54,57,60,63,65,68,71,73,76,78,81,83,85,88,
    90,92,94,96,98,100,102,104,106,107,109,111,112,113,115,116,117,118,120,121,122,122,123,124,125,125,126,126,126,127,127,127,127};

static int clamp(int v,int low,int high) { return v<low?low:v>high?high:v; }
static int wave(int angle) { // 256 steps per turn, -127 to 127.
    int part=angle&63, v=angle&64?quarter[64-part]:quarter[part];
    return angle&128?-v:v;
}
static int rnd(show_t *s,int low,int high) { // low <= result < high
    uint32_t x=s->rng;
    x^=x<<13; x^=x>>17; x^=x<<5;
    s->rng=x;
    return low+(int)(x%(uint32_t)(high-low));
}
static void out(show_t *s,const char *format,...) {
    char line[104];
    va_list args;
    va_start(args,format);
    vsnprintf(line,sizeof(line),format,args);
    va_end(args);
    s->host->send(s->host->to,line);
}
static void ring(show_t *s,unsigned id,int shift) { if (s->host->sound) s->host->sound(s->host->to,id,shift); }
static const uint16_t *colors(show_t *s) { return s->host->theme ? s->host->theme->colors : party; }
static void clear(show_t *s,unsigned color) { out(s,"cls %u",color); }
static void fill(show_t *s,int x,int y,int w,int h,unsigned color) {
    if (x<0) { w+=x; x=0; }
    if (y<0) { h+=y; y=0; }
    if (x+w>480) w=480-x;
    if (y+h>272) h=272-y;
    if (w>0 && h>0) out(s,"fill %d,%d,%d,%d,%u",x,y,w,h,color);
}
static void disc(show_t *s,int x,int y,int r,unsigned color) { out(s,"cirs %d,%d,%d,%u",x,y,r,color); }
static void text(show_t *s,int x,int y,int w,int h,unsigned ink,unsigned back,int align,const char *value) {
    out(s,"xstr %d,%d,%d,%d,0,%u,%u,%d,1,1,\"%s\"",x,y,w,h,ink,back,align,value);
}
static void bar(show_t *s,unsigned ink,unsigned back,const char *format,...) {
    char line[48];
    va_list args;
    va_start(args,format);
    vsnprintf(line,sizeof(line),format,args);
    va_end(args);
    text(s,0,0,480,32,ink,back,1,line);
}

// The length of a run that starts exactly at x, or 0.
static int run_at(const show_text_t *t,int x,int y) {
    if (y<0 || y>=t->h) return 0;
    const uint8_t *row=t->bits+y*((t->w+7)/8);
    #define DOT(i) (row[(i)/8]>>(7-(i)%8)&1)
    if (!DOT(x) || (x && DOT(x-1))) return 0;
    int n=1;
    while (x+n<t->w && DOT(x+n)) ++n;
    #undef DOT
    return n;
}
// Any word becomes merged rectangles, so the screen needs no Chinese font.
static void stamp(show_t *s,const show_text_t *t,int x,int y,int cell,unsigned color) {
    for (int j=0;j<t->h;++j) for (int i=0;i<t->w;++i) {
        int n=run_at(t,i,j);
        if (!n || run_at(t,i,j-1)==n) continue;
        int rows=1;
        while (run_at(t,i,j+rows)==n) ++rows;
        fill(s,x+i*cell,y+j*cell,n*cell,rows*cell,color);
    }
}
static int cell_for(const show_text_t *t,int width,int height) {
    if (!t->w || !t->h) return 1;
    int across=width/t->w, down=height/t->h;
    return clamp(across<down?across:down,1,12);
}
static int place(show_t *s,const show_text_t *t,int middle,int width,int height,unsigned color) {
    int cell=cell_for(t,width,height);
    stamp(s,t,240-t->w*cell/2,middle-t->h*cell/2,cell,color);
    return t->h*cell;
}
static void again(show_t *s) {
    s->t0=s->now;
    s->first=true;
    memset(&s->u,0,sizeof(s->u));
}

// Holidays, fireworks, confetti and the countdown are painted scenes, when there is memory for them.
static unsigned scene_of(const show_t *s,uint32_t t) {
    unsigned id=s->host->scene && s->run==s->id?s->host->scene:s->run==SHOW_FIREWORKS?SCENE_CITY:s->run==SHOW_CONFETTI && !s->word?SCENE_PARTY:s->run==SHOW_COUNTDOWN?SCENE_COUNT:0;
    return !s->host->canvas || s->run>SHOW_COUNTDOWN?0:id==SCENE_COUNT && t>=5000?SCENE_CITY:id;
}
static void scene_rect(void *to,int x,int y,int w,int h,unsigned color) { out(to,"fill %d,%d,%d,%d,%u",x,y,w,h,color); }
static void scene_ring(void *to,unsigned id,int shift) { ring(to,id,shift); }
static bool scene(show_t *s,bool first,uint32_t t,int n) {
    const unsigned id=scene_of(s,t);
    const scene_out_t to={s,scene_rect,scene_ring};
    if (!id) return false;
    if (first) { clear(s,BLACK); s->scene.image=-1; }
    if (first || id!=s->scene.id) {
        const show_text_t *word=scene_word(s->host->scene==SCENE_COUNT?SCENE_NEW_YEAR:id);
        if (!first) { ring(s,SHOW_FX_GO,0); ring(s,s->host->tune?s->host->tune:SHOW_TUNE_AULD,0); } // Midnight.
        s->since=t;
        scene_begin(&s->scene,s->host->canvas,id,word?word:&s->host->words[0]);
    }
    scene_frame(&s->scene,t-s->since,n,clamp(n*15/10,6,600),&to);
    return true;
}

static void sparks(show_t *s,show_sparks_t *k,int bottom,uint32_t t,int n) {
    int cap=clamp(n*10/23,6,150), kept=0;
    if (t>k->next && k->count<cap*6/10 && k->rockets<4) {
        show_rocket_t *r=&k->up[k->rockets++];
        r->x=rnd(s,60,420); r->y=bottom-7; r->to=rnd(s,25,bottom/2); r->color=colors(s)[rnd(s,0,6)];
        ring(s,SHOW_FX_LAUNCH,r->x/60-4);
        k->next=t+rnd(s,250,900);
    }
    for (int i=0;i<k->rockets;++i) {
        show_rocket_t r=k->up[i];
        fill(s,r.x,r.y,3,7,BLACK);
        r.y-=9;
        if (r.y>r.to) { fill(s,r.x,r.y,3,7,YELLOW); k->up[kept++]=r; continue; }
        ring(s,SHOW_FX_BOOM,r.x/7%7-3);
        int room=cap-k->count, m=clamp(cap*10/22,6,46), speed=rnd(s,192,346);
        if (m>room) m=room;
        for (int j=0;j<m;++j) {
            show_spark_t *p=&k->list[k->count++];
            int v=speed*rnd(s,55,100)/100, a=j*256/m;
            p->x=r.x*64; p->y=r.y*64;
            p->vx=wave(a+64)*v/127; p->vy=wave(a)*v/127;
            p->life=rnd(s,16,30); p->color=r.color; p->size=4; p->on=0;
        }
    }
    k->rockets=kept;
    kept=0;
    for (int i=0;i<k->count;++i) {
        show_spark_t p=k->list[i];
        if (p.on) fill(s,p.x>>6,p.y>>6,p.size,p.size,BLACK);
        p.x+=p.vx; p.y+=p.vy; p.vy+=8; p.vx-=p.vx/32;
        if (--p.life<9) p.size=2;
        int x=p.x>>6, y=p.y>>6;
        p.on=x>0 && x<476 && y>=0 && y<bottom-p.size;
        if (!p.life || (!p.on && y>=0)) continue;
        if (p.on) fill(s,x,y,p.size,p.size,p.color);
        k->list[kept++]=p;
    }
    k->count=kept;
}
static void fireworks(show_t *s,bool first,uint32_t t,int n) {
    const show_text_t *word=&s->host->words[0];
    if (first) { clear(s,BLACK); place(s,word,232,440,64,colors(s)[2]); }
    if (t-s->u.fire.last>2600 && n>60) {
        s->u.fire.hue=(s->u.fire.hue+1)%6;
        place(s,word,232,440,64,colors(s)[s->u.fire.hue]);
        s->u.fire.last=t;
    }
    sparks(s,&s->u.fire.sky,192,t,n);
}
static void confetti(show_t *s,bool first,uint32_t t,int n) {
    const unsigned back=s->host->theme ? s->host->theme->back : RGB(20,24,60);
    if (first) {
        clear(s,back);
        int h=place(s,&s->host->words[s->word],136,400,100,WHITE);
        s->u.confetti.top=130-h/2; s->u.confetti.bottom=142+h/2;
    }
    show_piece_t *list=s->u.confetti.list;
    int cap=clamp(n*10/21,6,110), count=s->u.confetti.count;
    while (count<cap) {
        show_piece_t *p=&list[count++];
        p->x=rnd(s,0,470)*64; p->y=rnd(s,-250,-10)*64; p->v=rnd(s,128,352);
        p->w=rnd(s,5,10); p->h=rnd(s,7,14); p->color=colors(s)[rnd(s,0,6)]; p->phase=rnd(s,0,256); p->on=0;
    }
    while (count>cap) { show_piece_t *p=&list[--count]; if (p->on) fill(s,p->ox,p->oy,p->w,p->h,back); }
    s->u.confetti.count=count;
    for (int i=0;i<count;++i) {
        show_piece_t *p=&list[i];
        if (p->on) fill(s,p->ox,p->oy,p->w,p->h,back);
        p->y+=p->v;
        p->x=clamp(p->x+wave((int)(t/7&255)+p->phase)*102/127,0,470*64);
        if (p->y>272*64) { p->y=rnd(s,-60,-14)*64; p->x=rnd(s,0,470)*64; }
        int y=p->y>>6;
        p->on=y>=0 && y+p->h<272 && (y+p->h<s->u.confetti.top || y>s->u.confetti.bottom);
        if (p->on) { p->ox=p->x>>6; p->oy=y; fill(s,p->ox,p->oy,p->w,p->h,p->color); }
    }
}
static void countdown(show_t *s,bool first,uint32_t t,int n) {
    if (first) { s->u.count.left=6; s->u.count.last=t; }
    if (!s->u.count.left) { sparks(s,&s->u.count.sky,185,t,n); return; }
    if (!first && t-s->u.count.last<1000) return;
    s->u.count.last=t;
    clear(s,BLACK);
    if (--s->u.count.left) {
        ring(s,SHOW_FX_BEEP,0);
        place(s,&show_digits[s->u.count.left],136,400,200,party[s->u.count.left%6]);
    } else {
        ring(s,SHOW_FX_GO,0);
        ring(s,s->host->tune?s->host->tune:SHOW_TUNE_AULD,0);
        place(s,&s->host->words[0],230,440,72,YELLOW);
    }
}
static void jackpot(show_t *s,bool first,uint32_t t) {
    static const uint16_t stops[3]={1500,2300,3300};
    const unsigned back=RGB(90,14,40), box=RGB(30,38,70);
    if (first) { clear(s,back); text(s,0,8,480,34,YELLOW,back,1,"LUCKY KEYNEST"); }
    if (first || t-s->u.jackpot.last>90) {
        s->u.jackpot.last=t;
        if (!s->u.jackpot.done[2]) ring(s,SHOW_FX_TICK,0);
        for (int i=0;i<3;++i) if (!s->u.jackpot.done[i]) {
            bool stop=t>stops[i];
            s->u.jackpot.done[i]=stop;
            s->u.jackpot.value[i]=stop?7:rnd(s,0,10);
            const show_text_t *d=&show_digits[s->u.jackpot.value[i]];
            fill(s,42+i*138,58,120,150,box);
            stamp(s,d,102+i*138-d->w*3,133-d->h*3,6,stop?YELLOW:WHITE);
            if (stop) ring(s,i<2?SHOW_FX_DING:SHOW_FX_WIN,i*4);
        }
    }
    if (s->u.jackpot.done[2] && t-s->u.jackpot.win>260) {
        s->u.jackpot.win=t;
        bool lit=t/260%2;
        text(s,0,224,480,36,lit?BLACK:YELLOW,lit?YELLOW:back,1,"*** JACKPOT ***");
    }
    if (t>12000) again(s);
}
static void crash(show_t *s,bool first,uint32_t t) {
    const unsigned back=RGB(0,90,170);
    if (first) {
        clear(s,back);
        ring(s,SHOW_FX_ERROR,0);
        stamp(s,&show_sad,36,14,5,WHITE);
        text(s,36,150,430,28,WHITE,back,0,"YOUR KEYBOARD RAN INTO A");
        text(s,36,178,430,28,WHITE,back,0,"PROBLEM AND NEEDS COFFEE.");
    }
    if (s->u.crash.percent==100) { // Reveal the prank.
        if (t-s->u.crash.last>1100) { s->run=SHOW_CONFETTI; s->word=7; again(s); ring(s,SHOW_FX_TADA,0); }
    } else if (first || t-s->u.crash.last>170) {
        char line[24];
        s->u.crash.last=t;
        s->u.crash.percent=clamp(s->u.crash.percent+rnd(s,0,7),0,100);
        snprintf(line,sizeof(line),"%d%% COMPLETE",s->u.crash.percent);
        text(s,36,220,300,28,WHITE,back,0,line);
    }
}
static void update(show_t *s,bool first,uint32_t t) {
    const unsigned back=RGB(0,70,130), pale=RGB(170,200,230);
    if (first) {
        clear(s,back);
        text(s,0,214,480,30,pale,back,1,"DO NOT TURN OFF YOUR KEYBOARD");
        s->u.update.spin=-1; s->u.update.percent=8700;
        ring(s,SHOW_FX_BLIP,0);
    }
    int k=t/90;
    if (k!=s->u.update.spin) {
        const unsigned dots[8]={WHITE,pale,RGB(90,140,190),back,back,back,back,back};
        s->u.update.spin=k;
        for (int i=0;i<8;++i) disc(s,240+wave(i*32+64)*34/127,84+wave(i*32)*34/127,5,dots[(k-i)&7]);
    }
    int p=s->u.update.percent;
    if (first || t-s->u.update.last>(p<9900?260u:900u)) {
        char line[40];
        s->u.update.last=t;
        if (p==9800) ring(s,SHOW_FX_FAIL,0); // It never gets past 99.
        p=p<9900?p+100:clamp(p+1,0,9999);
        s->u.update.percent=p;
        if (p<=9900) snprintf(line,sizeof(line),"INSTALLING UPDATES  %d%%",p/100);
        else snprintf(line,sizeof(line),"INSTALLING UPDATES  %d.%02d%%",p/100,p%100);
        text(s,0,150,480,40,WHITE,back,1,line);
    }
}
static void eyes(show_t *s,bool first,uint32_t t,unsigned keys) {
    static const int16_t look[4]={-36,-13,13,36};
    const unsigned back=RGB(255,205,60), line=RGB(120,70,20);
    if (first) {
        clear(s,back);
        disc(s,150,128,74,WHITE); disc(s,330,128,74,WHITE);
        fill(s,200,232,80,8,line);
        s->u.eyes.blink=1800;
    }
    if (keys) {
        for (int i=0;i<4;++i) if (keys>>i&1) { s->u.eyes.tx=look[i]*16; ring(s,SHOW_FX_SQUEAK,i*3-4); }
        s->u.eyes.ty=22*16; s->u.eyes.next=t+1500;
    } else if (t>s->u.eyes.next) {
        s->u.eyes.tx=rnd(s,-34,35)*16; s->u.eyes.ty=rnd(s,-24,25)*16; s->u.eyes.next=t+rnd(s,700,2200);
    }
    if (s->u.eyes.shut) {
        if (t<s->u.eyes.blink) return;
        s->u.eyes.shut=0; s->u.eyes.blink=t+rnd(s,1600,4200); s->u.eyes.seen=0;
        disc(s,150,128,74,WHITE); disc(s,330,128,74,WHITE);
    } else if (t>s->u.eyes.blink) {
        s->u.eyes.shut=1; s->u.eyes.blink=t+150;
        for (int x=150;x<=330;x+=180) { disc(s,x,128,74,RGB(230,170,40)); fill(s,x-66,126,132,6,line); }
        return;
    }
    s->u.eyes.x+=(s->u.eyes.tx-s->u.eyes.x)*3/10;
    s->u.eyes.y+=(s->u.eyes.ty-s->u.eyes.y)*3/10;
    int x=(s->u.eyes.x+8)>>4, y=(s->u.eyes.y+8)>>4;
    if (s->u.eyes.seen && x==s->u.eyes.px && y==s->u.eyes.py) return;
    for (int c=150;c<=330;c+=180) {
        if (s->u.eyes.seen) disc(s,c+s->u.eyes.px,128+s->u.eyes.py,31,WHITE);
        disc(s,c+x,128+y,30,RGB(30,30,40));
        disc(s,c+x+10,118+y,8,WHITE);
    }
    s->u.eyes.px=x; s->u.eyes.py=y; s->u.eyes.seen=1;
}
static void matrix_dot(show_t *s,int column,int row,unsigned color) {
    if (row<0 || row>=11) return;
    int v=rnd(s,0,36);
    out(s,"xstr %d,%d,16,24,0,%u,0,1,1,1,\"%c\"",column*16,row*24+4,color,v<10?'0'+v:'A'+v-10);
}
static void matrix(show_t *s,bool first,int n) {
    if (first) {
        clear(s,BLACK);
        for (int i=0;i<30;++i) { s->u.matrix.y[i]=rnd(s,-14,1); s->u.matrix.length[i]=rnd(s,4,9); }
    }
    for (int k=clamp(n*10/26,1,14);k>0;--k) {
        int i=s->u.matrix.at=(s->u.matrix.at+7)%30, y=s->u.matrix.y[i], tail=y-s->u.matrix.length[i];
        if (!y && i%10==0) ring(s,SHOW_FX_BLIP,i/2-5);
        matrix_dot(s,i,y-1,RGB(0,190,70));
        matrix_dot(s,i,y,RGB(210,255,220));
        if (tail>=0 && tail<11) fill(s,i*16,tail*24+4,16,24,BLACK);
        if (tail+1>11) { s->u.matrix.y[i]=rnd(s,-8,1); s->u.matrix.length[i]=rnd(s,4,9); }
        else s->u.matrix.y[i]=y+1;
    }
}
static void bounce(show_t *s,bool first) {
    enum { W=120, H=52 };
    if (first) { clear(s,BLACK); s->u.bounce.x=rnd(s,20,340); s->u.bounce.y=rnd(s,20,200); s->u.bounce.vx=3; s->u.bounce.vy=2; }
    int ox=s->u.bounce.x, oy=s->u.bounce.y, x=ox+s->u.bounce.vx, y=oy+s->u.bounce.vy;
    const bool side=x<=0 || x>=480-W, edge=y<=0 || y>=272-H;
    if (side || edge) ring(s,side && edge?SHOW_FX_TADA:SHOW_FX_BOING,s->u.bounce.hue%5-2);
    if (side) { s->u.bounce.vx=-s->u.bounce.vx; x=clamp(x,0,480-W); ++s->u.bounce.hue; }
    if (edge) { s->u.bounce.vy=-s->u.bounce.vy; y=clamp(y,0,272-H); ++s->u.bounce.hue; }
    text(s,x,y,W,H,BLACK,party[s->u.bounce.hue%6],1,"KEYNEST");
    if (x>ox) fill(s,ox,oy,x-ox,H,BLACK);
    if (x<ox) fill(s,x+W,oy,ox-x,H,BLACK);
    if (y>oy) fill(s,ox,oy,W,y-oy,BLACK);
    if (y<oy) fill(s,ox,y+H,W,oy-y,BLACK);
    s->u.bounce.x=x; s->u.bounce.y=y;
}

static void whack(show_t *s,bool first,uint32_t t,unsigned keys) {
    static const int16_t holes[4]={66,182,298,414};
    static const char *const words[3]={"HIT THE MOLE","NICE!","MISS"};
    const unsigned back=RGB(60,130,60), hole=RGB(50,32,22);
    char line[40];
    if (first) {
        clear(s,back);
        for (int i=0;i<4;++i) {
            disc(s,holes[i],158,48,hole);
            snprintf(line,sizeof(line),"%d",i+1);
            text(s,holes[i]-30,220,60,32,WHITE,back,1,line);
        }
        s->u.whack.next=700; s->u.whack.up=s->u.whack.last=s->u.whack.flash=-1; s->u.whack.left=-1;
    }
    if (s->u.whack.over) { if (keys && t-s->u.whack.end>1200) again(s); return; }
    for (int i=0;i<4;++i) if (keys>>i&1) {
        s->u.whack.dirty=1;
        if (i==s->u.whack.up) {
            ++s->u.whack.score; s->u.whack.said=1;
            ring(s,SHOW_FX_HIT,0);
            disc(s,holes[i],158,40,YELLOW);
            s->u.whack.flash=i; s->u.whack.up=-1; s->u.whack.next=t+260;
        } else { if (s->u.whack.score) --s->u.whack.score; s->u.whack.said=2; ring(s,SHOW_FX_MISS,0); }
    }
    if (s->u.whack.up<0 && t>s->u.whack.next) {
        if (s->u.whack.flash>=0) disc(s,holes[s->u.whack.flash],158,48,hole);
        s->u.whack.flash=-1;
        int i;
        do i=rnd(s,0,4); while (i==s->u.whack.last);
        s->u.whack.last=s->u.whack.up=i; s->u.whack.at=t;
        ring(s,SHOW_FX_POP,i*2);
        int x=holes[i];
        disc(s,x,158,40,RGB(170,110,60));
        disc(s,x-14,146,6,BLACK); disc(s,x+14,146,6,BLACK); disc(s,x,164,9,PINK);
        fill(s,x-6,176,5,9,WHITE); fill(s,x+1,176,5,9,WHITE);
    } else if (s->u.whack.up>=0 && (int)(t-s->u.whack.at)>clamp(1150-s->u.whack.score*35,480,1150)) {
        disc(s,holes[s->u.whack.up],158,48,hole);
        s->u.whack.up=-1; s->u.whack.next=t+rnd(s,150,500);
    }
    int left=20-clamp(t/1000,0,20);
    if (left!=s->u.whack.left || s->u.whack.dirty) {
        s->u.whack.left=left; s->u.whack.dirty=0;
        bar(s,WHITE,NAVY,"SCORE %d   TIME %d   %s",s->u.whack.score,left,words[s->u.whack.said]);
    }
    if (!left) {
        s->u.whack.over=1; s->u.whack.end=t;
        ring(s,s->u.whack.score?SHOW_FX_WIN:SHOW_FX_FAIL,0);
        clear(s,NAVY);
        int tens=clamp(s->u.whack.score/10,0,9), ones=s->u.whack.score%10, x=tens?146:198;
        if (tens) { stamp(s,&show_digits[tens],x,50,6,YELLOW); x+=104; }
        stamp(s,&show_digits[ones],x,50,6,YELLOW);
        text(s,0,214,480,36,WHITE,NAVY,1,"PRESS ANY KEY TO PLAY AGAIN");
    }
}
static void rhythm(show_t *s,bool first,uint32_t t,unsigned keys) {
    enum { LINE=222 };
    static const char *const words[4]={"READY","PERFECT","GOOD","MISS"};
    static const uint16_t gaps[4]={360,360,540,720};
    static const uint8_t tones[4]={0,4,7,12};
    const unsigned back=RGB(14,14,30), pad=RGB(50,54,90);
    #define LANE(i) (32+(i)*106)
    show_note_t *notes=s->u.rhythm.list;
    unsigned lines=0;
    bool show=first;
    if (first) {
        clear(s,back);
        for (int i=0;i<4;++i) fill(s,LANE(i),LINE+20,98,24,pad);
        s->u.rhythm.next=600; lines=15;
    }
    if (t>s->u.rhythm.next) {
        int lane=rnd(s,0,4), two=rnd(s,0,100)<18;
        for (int i=0;i<=two && s->u.rhythm.count<24;++i) {
            show_note_t *q=&notes[s->u.rhythm.count++];
            q->born=t; q->y=-1; q->lane=(lane+i*2)%4; q->dead=0;
        }
        s->u.rhythm.next=t+gaps[rnd(s,0,4)];
    }
    for (int i=0;i<4;++i) if (keys>>i&1) {
        int best=-1, gap=99;
        for (int j=0;j<s->u.rhythm.count;++j) if (notes[j].lane==i && !notes[j].dead && notes[j].y>=0) {
            int d=notes[j].y>LINE?notes[j].y-LINE:LINE-notes[j].y;
            if (d<gap) { gap=d; best=j; }
        }
        bool hit=best>=0 && gap<30;
        if (hit) {
            notes[best].dead=1;
            if (++s->u.rhythm.combo>s->u.rhythm.best) s->u.rhythm.best=s->u.rhythm.combo;
            s->u.rhythm.said=gap<12?1:2;
        } else { s->u.rhythm.combo=0; s->u.rhythm.said=3; }
        show=true; s->u.rhythm.glow[i]=t+120;
        ring(s,hit?SHOW_FX_NOTE:SHOW_FX_MISS,hit?tones[i]:0);
        fill(s,LANE(i),LINE+20,98,24,hit?lanes[i]:RGB(130,40,60));
    }
    for (int i=0;i<4;++i) if (s->u.rhythm.glow[i] && t>s->u.rhythm.glow[i]) { s->u.rhythm.glow[i]=0; fill(s,LANE(i),LINE+20,98,24,pad); }
    int kept=0;
    for (int j=0;j<s->u.rhythm.count;++j) {
        show_note_t q=notes[j];
        int x=LANE(q.lane), y=34+(int)(t-q.born)*11/100;
        bool gone=y>LINE+7;
        if (q.dead || gone) {
            if (q.y>=0) { fill(s,x,q.y,98,12,back); lines|=1u<<q.lane; }
            if (!q.dead) { s->u.rhythm.combo=0; s->u.rhythm.said=3; show=true; }
            continue;
        }
        if (q.y<0) fill(s,x,y,98,12,lanes[q.lane]);
        else if (y>q.y) {
            int d=clamp(y-q.y,1,12);
            fill(s,x,q.y,98,d,back); fill(s,x,y+12-d,98,d,lanes[q.lane]);
        }
        if (y+12>=LINE-4) lines|=1u<<q.lane;
        q.y=y; notes[kept++]=q;
    }
    s->u.rhythm.count=kept;
    for (int i=0;i<4;++i) if (lines>>i&1) fill(s,LANE(i),LINE+4,98,2,WHITE);
    if (show) bar(s,WHITE,NAVY,"COMBO %d   BEST %d   %s",s->u.rhythm.combo,s->u.rhythm.best,words[s->u.rhythm.said]);
    #undef LANE
}
static bool snake_on(show_t *s,int x,int y) {
    for (int i=0;i<s->u.snake.length;++i) if (s->u.snake.body[i][0]==x && s->u.snake.body[i][1]==y) return true;
    return false;
}
static void snake_food(show_t *s) {
    int x,y;
    do { x=rnd(s,0,30); y=rnd(s,0,14); } while (snake_on(s,x,y));
    s->u.snake.food[0]=x; s->u.snake.food[1]=y;
    disc(s,x*16+8,y*16+40,6,RED);
}
static void snake_cell(show_t *s,int x,int y,unsigned color) { fill(s,x*16+1,y*16+33,14,14,color); }
static void snake(show_t *s,bool first,uint32_t t,unsigned keys) {
    static const int8_t dx[4]={-1,0,0,1}, dy[4]={0,-1,1,0}; // Keys: left, up, down, right.
    const unsigned back=RGB(12,30,24);
    uint8_t (*body)[2]=s->u.snake.body;
    if (keys && ((!s->playing && !first) || (s->u.snake.over && t-s->u.snake.end>1000))) { s->playing=true; again(s); return; }
    if (first) {
        clear(s,back);
        fill(s,0,256,480,16,NAVY);
        s->u.snake.length=3; s->u.snake.dir=s->u.snake.want=3; s->u.snake.last=t;
        for (int i=0;i<3;++i) { body[i][0]=8-i; body[i][1]=7; snake_cell(s,8-i,7,GREEN); }
        snake_food(s);
        bar(s,WHITE,NAVY,s->playing?"SCORE 0":"PRESS A KEY TO START");
    }
    if (s->u.snake.over) return;
    for (int i=0;i<4;++i) if (s->playing && keys>>i&1) s->u.snake.want=i;
    if ((int)(t-s->u.snake.last)<(s->playing?clamp(170-s->u.snake.score*4,85,170):90)) return;
    s->u.snake.last=t;
    int hx=body[0][0], hy=body[0][1];
    if (!s->playing) {
        int best=999;
        for (int i=0;i<4;++i) {
            int x=(hx+dx[i]+30)%30, y=(hy+dy[i]+14)%14;
            int far=(x>s->u.snake.food[0]?x-s->u.snake.food[0]:s->u.snake.food[0]-x)+(y>s->u.snake.food[1]?y-s->u.snake.food[1]:s->u.snake.food[1]-y);
            if (far<best && !snake_on(s,x,y)) { best=far; s->u.snake.want=i; }
        }
    }
    if (s->u.snake.want!=3-s->u.snake.dir) s->u.snake.dir=s->u.snake.want; // Never turn straight back.
    int x=(hx+dx[s->u.snake.dir]+30)%30, y=(hy+dy[s->u.snake.dir]+14)%14, n=s->u.snake.length;
    bool tail=body[n-1][0]==x && body[n-1][1]==y;
    if ((snake_on(s,x,y) && !tail) || n>=410) {
        if (!s->playing) { again(s); return; }
        s->u.snake.over=1; s->u.snake.end=t;
        ring(s,SHOW_FX_FAIL,0);
        for (int i=0;i<n;++i) snake_cell(s,body[i][0],body[i][1],RED);
        bar(s,YELLOW,NAVY,"GAME OVER   SCORE %d   PRESS A KEY",s->u.snake.score);
        return;
    }
    int ox=body[n-1][0], oy=body[n-1][1];
    memmove(body[1],body[0],n*2);
    body[0][0]=x; body[0][1]=y;
    snake_cell(s,hx,hy,GREEN); snake_cell(s,x,y,RGB(190,255,200));
    if (x==s->u.snake.food[0] && y==s->u.snake.food[1]) {
        ++s->u.snake.length; ++s->u.snake.score;
        snake_food(s);
        if (s->playing) { bar(s,WHITE,NAVY,"SCORE %d",s->u.snake.score); ring(s,SHOW_FX_EAT,0); }
    } else if (!tail) snake_cell(s,ox,oy,back);
}
static void duel_column(show_t *s,int i,unsigned color) {
    const show_text_t *d=&show_digits[i+1];
    fill(s,i*120+4,36,112,166,color);
    stamp(s,d,i*120+60-d->w*5/2,119-d->h*5/2,5,BLACK);
}
static void duel_say(show_t *s,unsigned ink,unsigned back,const char *value) { text(s,0,210,480,58,ink,back,1,value); }
static void duel(show_t *s,uint32_t t,unsigned keys,const uint32_t when[4]) {
    enum { SETUP, WAIT, GO, DONE };
    const unsigned dark=RGB(60,60,70), stop=RGB(150,30,40);
    char line[40];
    if (s->u.duel.mode==SETUP) {
        clear(s,BLACK);
        bar(s,WHITE,NAVY,"FIRST KEY AFTER GO WINS");
        for (int i=0;i<4;++i) duel_column(s,i,lanes[i]);
        duel_say(s,WHITE,stop,"WAIT ...");
        s->u.duel.out=0; s->u.duel.go=t+rnd(s,1600,4200); s->u.duel.mode=WAIT;
        return;
    }
    if (s->u.duel.mode==WAIT && t>=s->u.duel.go) { s->u.duel.mode=GO; duel_say(s,BLACK,GREEN,"GO !!!"); s->u.duel.at=t; ring(s,SHOW_FX_GO,0); }
    while (keys) { // Judge by the time each key went down, not by its number.
        int i=-1;
        uint32_t at=0;
        for (int k=0;k<4;++k) if (keys>>k&1) {
            uint32_t down=when[k]>s->t0?when[k]-s->t0:0;
            if (i<0 || down<at) { i=k; at=down; }
        }
        keys&=~(1u<<i);
        if (s->u.duel.out>>i&1 || s->u.duel.mode==DONE) continue;
        if (s->u.duel.mode==WAIT || at<s->u.duel.at) {
            s->u.duel.out|=1u<<i;
            duel_column(s,i,dark);
            ring(s,SHOW_FX_MISS,0);
            snprintf(line,sizeof(line),"PLAYER %d TOO EARLY",i+1);
            duel_say(s,WHITE,stop,line);
            if (s->u.duel.out==15) { s->u.duel.mode=DONE; s->u.duel.at=t; duel_say(s,BLACK,ORANGE,"NOBODY WINS"); }
        } else {
            s->u.duel.mode=DONE;
            for (int k=0;k<4;++k) if (k!=i) duel_column(s,k,dark);
            ring(s,SHOW_FX_WIN,0);
            snprintf(line,sizeof(line),"PLAYER %d WINS   %d MS",i+1,clamp(at-s->u.duel.at,1,9999));
            duel_say(s,BLACK,YELLOW,line);
            s->u.duel.at=t;
        }
    }
    if ((s->u.duel.mode==GO && t-s->u.duel.at>5000) || (s->u.duel.mode==DONE && t-s->u.duel.at>2800)) s->u.duel.mode=SETUP;
}

static void clock_face(show_t *s,bool first) {
    static const uint8_t masks[10]={0x77,0x24,0x5d,0x6d,0x2e,0x6b,0x7b,0x25,0x7f,0x6f};
    static const uint8_t parts[7][4]={{12,0,60,12},{0,12,12,52},{72,12,12,52},{12,64,60,12},{0,76,12,52},{72,76,12,52},{12,128,60,12}};
    static const int16_t left[4]={22,122,266,366};
    static const char days[]="SUNMONTUEWEDTHUFRISAT", months[]="JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
    static const uint8_t length[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    const unsigned on=CYAN, off=RGB(16,30,50);
    uint32_t local=s->host->local;
    if (!first && s->u.clock.known!=(local!=0)) { again(s); return; }
    if (first) {
        clear(s,BLACK);
        fill(s,20,226,440,10,off);
        s->u.clock.known=local!=0; s->u.clock.day=s->u.clock.second=-1;
        for (int i=0;i<4;++i) {
            s->u.clock.digit[i]=-1;
            for (int k=0;k<7;++k) fill(s,left[i]+parts[k][0],58+parts[k][1],parts[k][2],parts[k][3],off);
        }
        if (!local) text(s,0,8,480,32,ORANGE,BLACK,1,"OPEN THE KEYNEST PAGE TO SET TIME");
    }
    if (!local) return;
    int day=local/86400, second=local%60, minute=local/60%60, hour=local/3600%24;
    if (day!=s->u.clock.day) {
        char line[24];
        int year=1970, month=0, date=day, leap;
        s->u.clock.day=day;
        for (;;++year) { leap=year%4==0 && (year%100!=0 || year%400==0); if (date<365+leap) break; date-=365+leap; }
        for (;;++month) { int n=length[month]+(month==1?leap:0); if (date<n) break; date-=n; }
        snprintf(line,sizeof(line),"%.3s, %.3s %d",days+(day+4)%7*3,months+month*3,date+1);
        text(s,0,8,480,32,ORANGE,BLACK,1,line);
    }
    const int value[4]={hour/10,hour%10,minute/10,minute%10};
    for (int i=0;i<4;++i) if (value[i]!=s->u.clock.digit[i]) {
        int was=s->u.clock.digit[i]<0?0:masks[s->u.clock.digit[i]], now=masks[value[i]];
        for (int k=0;k<7;++k) if ((was^now)>>k&1) fill(s,left[i]+parts[k][0],58+parts[k][1],parts[k][2],parts[k][3],now>>k&1?on:off);
        s->u.clock.digit[i]=value[i];
    }
    if (second!=s->u.clock.second) {
        s->u.clock.second=second;
        if (!second) fill(s,20,226,440,10,off);
        fill(s,20,226,440*second/59,10,on);
        fill(s,230,96,14,14,second%2?on:off); fill(s,230,146,14,14,second%2?on:off);
    }
}
enum { PET_IDLE, PET_EAT, PET_LOVE, PET_BALL, PET_SLEEP };
enum { EYES_OPEN, EYES_HAPPY, EYES_SHUT };
#define PET_BACK RGB(40,50,96)
#define PET_SKIN RGB(255,170,90)
#define PET_LINE RGB(60,34,20)
static void pet_eyes(show_t *s,int kind,int dx) {
    int face=1+kind*100+dx+20;
    if (face==s->u.pet.face) return;
    s->u.pet.face=face;
    fill(s,186,112,108,34,PET_SKIN);
    for (int x=208;x<=272;x+=64) {
        if (kind==EYES_OPEN) { disc(s,x+dx,128,11,PET_LINE); disc(s,x+dx+4,124,3,WHITE); }
        else if (kind==EYES_HAPPY) { fill(s,x-10,128,5,8,PET_LINE); fill(s,x-6,122,12,6,PET_LINE); fill(s,x+5,128,5,8,PET_LINE); }
        else fill(s,x-11,128,22,4,PET_LINE);
    }
}
static void pet_mouth(show_t *s,bool open) {
    fill(s,216,150,48,24,PET_SKIN);
    if (open) disc(s,240,161,10,RGB(150,40,50));
    else fill(s,228,160,24,4,PET_LINE);
}
static void pet_toy(show_t *s,int x,int y,unsigned color) {
    if (s->u.pet.has) disc(s,s->u.pet.ox,s->u.pet.oy,14,PET_BACK);
    s->u.pet.has=x>=0;
    if (x>=0) { s->u.pet.ox=x; s->u.pet.oy=y; disc(s,x,y,13,color); }
}
static void pet_mode(show_t *s,int mode,uint32_t t) {
    pet_toy(s,-1,0,0);
    fill(s,0,0,150,230,PET_BACK); fill(s,330,0,150,230,PET_BACK);
    pet_mouth(s,false);
    s->u.pet.mode=mode; s->u.pet.since=t; s->u.pet.step=-1; s->u.pet.status=1;
}
static void pet(show_t *s,bool first,uint32_t t,unsigned keys) {
    static const char *const words[5]={"HELLO","YUMMY","HAPPY","CATCH IT","GOOD NIGHT"};
    if (first) {
        clear(s,PET_BACK);
        fill(s,172,56,30,44,PET_SKIN); fill(s,278,56,30,44,PET_SKIN);
        disc(s,240,146,74,PET_SKIN); disc(s,190,160,8,PINK); disc(s,290,160,8,PINK);
        pet_mouth(s,false);
        s->u.pet.joy=3; s->u.pet.blink=1500; s->u.pet.status=1; s->u.pet.step=-1;
    }
    for (int i=0;i<4;++i) if (keys>>i&1) { // Keys: feed, stroke, play, sleep.
        s->u.pet.joy=clamp(s->u.pet.joy+1,0,9);
        pet_mode(s,PET_EAT+i,t);
    }
    int u=t-s->u.pet.since, mode=s->u.pet.mode, step;
    if (mode!=PET_IDLE && mode!=PET_SLEEP && u>4200) { pet_mode(s,PET_IDLE,t); mode=PET_IDLE; }
    if (s->u.pet.status) {
        char line[32];
        s->u.pet.status=0;
        snprintf(line,sizeof(line),"%s   LOVE %d",words[mode],s->u.pet.joy);
        text(s,0,236,480,32,WHITE,PET_BACK,1,line);
    }
    if (mode==PET_IDLE) {
        if (t>s->u.pet.blink) { s->u.pet.shut=!s->u.pet.shut; s->u.pet.blink=t+(s->u.pet.shut?140:rnd(s,1200,3200)); }
        pet_eyes(s,s->u.pet.shut?EYES_SHUT:EYES_OPEN,s->u.pet.shut?0:(int)(t/1700%3)*4-4);
    } else if (mode==PET_EAT) {
        pet_eyes(s,EYES_HAPPY,0);
        if (u<1300) pet_toy(s,clamp(20+u*9/100,20,134),168,RGB(200,130,60));
        else if (s->u.pet.has) pet_toy(s,-1,0,0);
        step=u/180;
        if (u>1200 && step!=s->u.pet.step) { s->u.pet.step=step; pet_mouth(s,step%2); if (step%2) ring(s,SHOW_FX_EAT,-5); }
    } else if (mode==PET_LOVE) {
        pet_eyes(s,EYES_HAPPY,0);
        step=u/260;
        if (step!=s->u.pet.step) {
            int x=step%2?60:400, y=170-step%6*26;
            s->u.pet.step=step;
            ring(s,SHOW_FX_NOTE,step%6*2);
            disc(s,x-7,y,8,RED); disc(s,x+7,y,8,RED); fill(s,x-8,y+3,16,10,RED);
            if (step%6==5) { fill(s,0,0,150,230,PET_BACK); fill(s,330,0,150,230,PET_BACK); }
        }
    } else if (mode==PET_BALL) {
        int p=u%4000, q=p<2000?p:4000-p, x=q<1000?30+q*2/25:350+(q-1000)/10, y=wave(u*256/1319)*110/127;
        y=190-(y<0?-y:y);
        pet_eyes(s,EYES_OPEN,x<240?-10:10);
        pet_toy(s,x,y,CYAN);
        step=u*2/1319; // Each time it touches the ground.
        if (step!=s->u.pet.step) { if (step) ring(s,SHOW_FX_BOING,0); s->u.pet.step=step; }
    } else {
        static const char *const sleep[4]={" ","Z","ZZ","ZZZ"};
        pet_eyes(s,EYES_SHUT,0);
        step=u/700%4;
        if (step!=s->u.pet.step) { s->u.pet.step=step; text(s,336,40,120,40,WHITE,PET_BACK,0,sleep[step]); if (step==1) ring(s,SHOW_FX_SNORE,0); }
    }
}
static void decide(show_t *s,bool first,uint32_t t,unsigned keys) {
    const unsigned back=RGB(60,24,90);
    if (keys && !first) { again(s); return; }
    if (first) {
        clear(s,back);
        bar(s,YELLOW,RGB(40,14,64),"WHAT SHOULD I PICK ?");
        s->u.decide.gap=60; s->u.decide.at=rnd(s,0,6); s->u.decide.stop=rnd(s,330,480); s->u.decide.next=t;
    }
    if (s->u.decide.end || t<s->u.decide.next) return;
    s->u.decide.gap=s->u.decide.gap*113/100;
    s->u.decide.end=s->u.decide.gap>s->u.decide.stop;
    int at=s->u.decide.at, tries=0;
    do at=(at+1)%6; while (!s->host->words[1+at].w && ++tries<6); // Skip blank choices.
    s->u.decide.at=at; s->u.decide.next=t+s->u.decide.gap;
    ring(s,s->u.decide.end?SHOW_FX_DING:SHOW_FX_TICK,0);
    fill(s,20,52,440,172,back);
    if (s->host->words[1+at].w) place(s,&s->host->words[1+at],138,420,160,s->u.decide.end?YELLOW:WHITE);
    if (s->u.decide.end) text(s,0,232,480,34,back,YELLOW,1,"THAT IS IT !");
}

static void media(show_t *s,bool first,uint32_t t,int n) {
    const show_host_t *h=s->host;
    show_media_t *m=&s->u.media.info;
    unsigned slot=s->run-SHOW_MEDIA;
    if (first) {
        clear(s,BLACK);
        if (!h->grid || !h->media || !h->media(slot,m) || (m->w!=60 && m->w!=120) || m->h!=m->w*17/30 || !m->frames || !m->ms) {
            char line[24];
            m->w=0;
            snprintf(line,sizeof(line),"CLIP %u IS EMPTY",slot+1);
            text(s,0,110,480,48,WHITE,BLACK,1,line);
            return;
        }
        memset(h->grid,0,SHOW_CELLS*2*sizeof(uint16_t));
    }
    if (!m->w) return;
    int w=m->w, rows=m->h, cells=w*rows, size=480/w;
    uint16_t *want=h->grid, *have=h->grid+SHOW_CELLS;
    if ((int32_t)(t-s->u.media.next)>1000) s->u.media.next=t; // Do not race to catch up after a pause.
    for (int step=0;step<8 && t>=s->u.media.next && (m->frames>1 || !s->u.media.frame);++step) {
        uint8_t head[2], part[40*SHOW_RUN_BYTES];
        uint32_t at=s->u.media.offset;
        bool good=at+2<=m->bytes && h->read(slot,at,head,2);
        int runs=good?head[0]|head[1]<<8:0;
        at+=2;
        if (good && at+(uint32_t)runs*SHOW_RUN_BYTES>m->bytes) good=false;
        while (good && runs) {
            int count=runs>40?40:runs;
            good=h->read(slot,at,part,count*SHOW_RUN_BYTES);
            for (int i=0;good && i<count;++i) {
                const uint8_t *r=part+i*SHOW_RUN_BYTES;
                int from=r[0]|r[1]<<8, length=r[2];
                uint16_t color=r[3]|r[4]<<8;
                if (from+length>cells) { good=false; break; }
                while (length--) want[from++]=color;
            }
            at+=count*SHOW_RUN_BYTES; runs-=count;
        }
        if (!good) { m->w=0; text(s,0,110,480,48,WHITE,BLACK,1,"CLIP CANNOT BE READ"); return; }
        if (!s->u.media.frame) s->u.media.loop=at;
        s->u.media.offset=at; s->u.media.next+=m->ms;
        // Every round starts picture and sound together again.
        if (++s->u.media.frame==1 || s->u.media.frame>m->frames) if (h->track) h->track(h->to,slot,m->frames==1);
        if (s->u.media.frame>m->frames) { s->u.media.frame=1; s->u.media.offset=s->u.media.loop; }
    }
    // Send only what differs from the screen, as merged rectangles, and continue there next time.
    int budget=clamp(n*24/10,4,400);
    for (int step=0;step<rows;++step) {
        int j=(s->u.media.row+step)%rows;
        for (int i=0;i<w;++i) {
            uint16_t color=want[j*w+i];
            if (have[j*w+i]==color) continue;
            if (!budget--) { s->u.media.row=j; return; }
            int wide=1, tall=1;
            while (i+wide<w && want[j*w+i+wide]==color) ++wide;
            for (;j+tall<rows;++tall) {
                int same=0, change=0;
                for (int k=0;k<wide;++k) { int at=(j+tall)*w+i+k; same+=want[at]==color; change+=have[at]!=color; }
                if (same<wide || !change) break;
            }
            for (int y=0;y<tall;++y) for (int k=0;k<wide;++k) have[(j+y)*w+i+k]=color;
            fill(s,i*size,j*size,wide*size,tall*size,color);
        }
    }
    s->u.media.row=0;
}

static void begin(show_t *s,bool fresh) {
    const unsigned tune=s->host->tune;
    again(s);
    if (s->host->track) s->host->track(s->host->to,SHOW_SLOTS,false); // End the sound of the last clip.
    if (!fresh && tune) return; // The melody of a holiday plays on while the programs change.
    ring(s,SHOW_FX_STOP,0);
    if (s->id==SHOW_COUNTDOWN || (s->run==SHOW_COUNTDOWN && !tune)) return; // Its music waits for zero.
    if (tune) ring(s,tune,0);
    else if (s->run==SHOW_CONFETTI) ring(s,SHOW_TUNE_BIRTHDAY,0);
}
static void shuffle(show_t *s,bool fresh) {
    static const uint8_t base[11]={SHOW_FIREWORKS,SHOW_CONFETTI,SHOW_COUNTDOWN,SHOW_JACKPOT,SHOW_CRASH,SHOW_UPDATE,SHOW_EYES,
        SHOW_MATRIX,SHOW_BOUNCE,SHOW_PET,SHOW_DECIDE};
    if (!s->mix.left) {
        int n=0;
        for (;n<11;++n) s->mix.list[n]=base[n];
        if (s->host->local) s->mix.list[n++]=SHOW_CLOCK;
        for (unsigned i=0;i<SHOW_FILES;++i) { show_media_t m; if (s->host->grid && s->host->media && s->host->media(i,&m)) s->mix.list[n++]=SHOW_MEDIA+i; }
        for (int i=n-1;i>0;--i) { int j=rnd(s,0,i+1); uint8_t v=s->mix.list[i]; s->mix.list[i]=s->mix.list[j]; s->mix.list[j]=v; }
        s->mix.left=n;
    }
    s->run=s->mix.list[--s->mix.left];
    s->word=0;
    s->mix.until=s->now+(s->run==SHOW_COUNTDOWN || s->run>=SHOW_MEDIA?14000:s->run==SHOW_CRASH?16000:8000);
    begin(s,fresh);
}
void show_start(show_t *s,const show_host_t *host,unsigned id,uint32_t now,uint32_t seed) {
    memset(s,0,sizeof(*s));
    s->host=host; s->rng=seed?seed:1; s->id=s->run=id; s->now=now;
    if (id==SHOW_SHUFFLE) shuffle(s,true);
    else begin(s,true);
}
void show_frame(show_t *s,uint32_t now,int budget,unsigned keys,const uint32_t when[4]) {
    s->now=now;
    if (s->id==SHOW_SHUFFLE && (int32_t)(now-s->mix.until)>=0) shuffle(s,false);
    uint32_t t=now-s->t0;
    bool first=s->first;
    s->first=false;
    if (scene(s,first,t,budget)) return;
    switch (s->run) {
        case SHOW_FIREWORKS: fireworks(s,first,t,budget); break;
        case SHOW_CONFETTI: confetti(s,first,t,budget); break;
        case SHOW_COUNTDOWN: countdown(s,first,t,budget); break;
        case SHOW_JACKPOT: jackpot(s,first,t); break;
        case SHOW_CRASH: crash(s,first,t); break;
        case SHOW_UPDATE: update(s,first,t); break;
        case SHOW_EYES: eyes(s,first,t,keys); break;
        case SHOW_MATRIX: matrix(s,first,budget); break;
        case SHOW_BOUNCE: bounce(s,first); break;
        case SHOW_WHACK: whack(s,first,t,keys); break;
        case SHOW_RHYTHM: rhythm(s,first,t,keys); break;
        case SHOW_SNAKE: snake(s,first,t,keys); break;
        case SHOW_DUEL: duel(s,t,keys,when); break;
        case SHOW_CLOCK: clock_face(s,first); break;
        case SHOW_PET: pet(s,first,t,keys); break;
        case SHOW_DECIDE: decide(s,first,t,keys); break;
        default: if (s->run>=SHOW_MEDIA && s->run<SHOW_COUNT) media(s,first,t,budget);
    }
}
