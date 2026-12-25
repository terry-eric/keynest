#include "show_scene.h"
#include "show_sounds.h"
#include "show_scenes.h"
#include <string.h>

enum { SPRITE, FALL, TWINKLE, LIGHTS, FIRE, SHOOT, TILE, TEXT, DIGIT };
enum { W=SCENE_W, H=SCENE_H, INK_W=SCENE_INK_W, INK_H=SCENE_INK_H, STEP=66 };
static const uint8_t quarter[65]={0,3,6,9,12,16,19,22,25,28,31,34,37,40,43,46,49,51,54,57,60,63,65,68,71,73,76,78,81,83,85,88,
    90,92,94,96,98,100,102,104,106,107,109,111,112,113,115,116,117,118,120,121,122,122,123,124,125,125,126,126,126,127,127,127,127};

static int clamp(int v,int low,int high) { return v<low?low:v>high?high:v; }
static int least(int a,int b) { return a<b?a:b; }
static int size(int v) { return v<0?-v:v; }
static int wave(int angle) { // 256 steps per turn, -127 to 127.
    int part=angle&63, v=angle&64?quarter[64-part]:quarter[part];
    return angle&128?-v:v;
}
static uint32_t hash(uint32_t v) { v=(v^v>>15)*0x2c1b3c6du; v=(v^v>>12)*0x297a2d39u; return v^v>>15; }
static unsigned mix(unsigned a,unsigned b,int k) { // k: 0 to 16
    int r=a>>11, g=a>>5&63, l=a&31;
    return (unsigned)(r+((int)(b>>11)-r)*k/16)<<11 | (unsigned)(g+((int)(b>>5&63)-g)*k/16)<<5 | (unsigned)(l+((int)(b&31)-l)*k/16);
}
static int wrap(int v,int span) { v%=span; return v<0?v+span:v; }

// Everything is drawn as rows of cells. The touched part of each row is remembered.
static void run(scene_t *u,int x,int y,int n,unsigned color) {
    if (y<0 || y>=H) return;
    if (x<0) { n+=x; x=0; }
    if (x+n>W) n=W-x;
    if (n<=0) return;
    uint16_t *p=u->want+y*W+x;
    for (int i=0;i<n;++i) p[i]=color;
    if (x<u->lo[y]) u->lo[y]=x;
    if (x+n>u->hi[y]) u->hi[y]=x+n;
}
static void box(scene_t *u,int x,int y,int w,int h,unsigned color) { for (int j=0;j<h;++j) run(u,x,y+j,w,color); }
static unsigned under(const scene_t *u,int x,int y) { return x<0 || x>=W || y<0 || y>=H ? 0 : u->base[y*W+x]; }
static void dim(scene_t *u,int x,int y,int n,unsigned color,int k) { if (k>0) box(u,x,y,n,n,mix(under(u,x,y),color,k)); }
// One run of a picture: the number of its colour, or 0 for a hole.
static unsigned next_run(const uint8_t **at,int *n) {
    const unsigned v=*(*at)++;
    *n=(v&3)<3?(int)(v&3)+1:*(*at)++ +4;
    return v>>2;
}
static void picture(scene_t *u,int id,int x,int y,bool flip,int swing) { // swing: how far the lowest row moves aside.
    const int w=scene_images[id].w, h=scene_images[id].h;
    const uint16_t *colors=scene_colors+scene_images[id].color;
    const uint8_t *at=scene_data+scene_images[id].data;
    for (int j=0;j<h;++j) {
        const int left=x+swing*j/h;
        for (int i=0,n;i<w;i+=n) {
            const unsigned v=next_run(&at,&n);
            if (v) run(u,flip?left+w-i-n:left+i,y+j,n,colors[v-1]);
        }
    }
}

static void sprite(scene_t *u,const int16_t *p,int t) {
    const int id=p[1]+t/p[3]%p[2], w=scene_images[id].w, h=scene_images[id].h, vx=p[6], vy=p[7], gap=p[13]>>1;
    const int turn=t%p[10]*256/p[10]+p[11];
    int x=p[4], y=p[5];
    if (vx) x=wrap(x+w+vx*t/1000,W+w+gap)-w;
    if (vy) y=wrap(y+h+vy*t/1000,H+h+gap)-h;
    picture(u,id,x+p[8]*wave(turn+64)/127,y+p[9]*wave(turn)/127,(p[13]&1)!=(vx<0),p[12]*wave(turn)/127);
}
static void fall(scene_t *u,const int16_t *p,int t) {
    const int style=p[2], n=p[3], count=clamp(p[1]*u->rate/16,1,p[1]);
    for (int i=0;i<count;++i) {
        const uint32_t h=hash(p[11]*1000+i);
        const int speed=p[6]+(int)((h>>8)%(unsigned)(p[7]-p[6]+1)), spin=(t/9+(int)(h>>16))&255;
        const int x=p[9]+(int)(h%(unsigned)(p[10]-p[9]))+p[8]*wave((t/(11+i%7)+(int)(h>>20))&255)/127, y=wrap((int)((h>>12)%(H+16))+speed*t/1000,H+16)-14;
        const unsigned color=scene_tints[p[4]+i%p[5]];
        if (style==0) box(u,x,y,n,n,color);
        else if (style==1) {
            if (i%5==0) { box(u,x-1,y,3,1,color); box(u,x,y-1,1,3,color); }
            else { const int k=i%3?1:n; box(u,x,y,k,k,color); }
        } else if (style==2) {
            if (spin<85) box(u,x,y,n,1,color); else if (spin<170) box(u,x,y,2,2,color); else box(u,x,y,1,n,color);
        } else if (style==3) {
            const int v=wave(spin), k=1+size(v)*(n-1)/127;
            box(u,x-(k>>1),y,k,n,v<0?mix(color,0,5):color);
        } else picture(u,p[12]+(p[13]?(t/130+i)%p[13]:i%4),x,y,false,0); // Turning, or four different pictures.
    }
}
static void twinkle(scene_t *u,const int16_t *p,int t) {
    for (int i=0;i<p[1];++i) {
        const uint32_t h=hash(p[9]*1000+i);
        const int k=wave((t*256/(p[8]+(int)((h>>20)%(unsigned)p[8]))+(int)(h>>8))&255);
        if (k<20) continue;
        const int x=p[2]+(int)(h%(unsigned)(p[4]-p[2])), y=p[3]+(int)((h>>12)%(unsigned)(p[5]-p[3]));
        const unsigned color=scene_tints[p[6]+i%p[7]];
        if (k>105 && i%3==0) { dim(u,x-2,y,1,color,7); dim(u,x+2,y,1,color,7); dim(u,x,y-2,1,color,7); dim(u,x,y+2,1,color,7); }
        if (k>80) { dim(u,x-1,y,1,color,11); dim(u,x+1,y,1,color,11); dim(u,x,y-1,1,color,11); dim(u,x,y+1,1,color,11); }
        run(u,x,y,1,k>60?color:mix(under(u,x,y),color,9));
    }
}
static void lights(scene_t *u,const int16_t *p,int t) {
    const int ms=p[3], n=p[6];
    for (int i=0;i<p[2];++i) {
        const int at=p[1]+i, x=scene_points[at*2], y=scene_points[at*2+1];
        const uint32_t h=hash(at);
        if (p[7]) { // Windows: each one changes at its own moment.
            const uint32_t v=hash(at*64+(t+(int)(h%(unsigned)ms))/ms)%8;
            box(u,x-(n>>1),y-(n>>1),n,n,scene_tints[p[4]+(v<5?(int)(h%(unsigned)(p[5]-1)):p[5]-1)]);
            continue;
        }
        const unsigned color=scene_tints[p[4]+(i+t/ms)%p[5]];
        const bool lit=(t/ms+i)%3!=0;
        if (lit) dim(u,x-1,y,n+2,color,3);
        box(u,x,y,n,n,lit?color:mix(color,0,7));
    }
}
static void spark(int shape,int a,int i,int *dx,int *dy) { // The direction of one spark, 127 for the edge of the round shape.
    int x=wave(a+64), y=wave(a);
    if (shape==3) { // Heart.
        const int v=y;
        x=v*v/127*v/127; y=-((13*wave(a+64)-5*wave(2*a+64)-2*wave(3*a+64)-wave(4*a+64))/17);
    } else if (shape==4) { const int k=100+28*wave(5*a)/127; x=x*k/128; y=y*k/128; }
    else if (shape==0 && i&1) { x=x*5/9; y=y*5/9; }
    *dx=x; *dy=y;
}
static void fire(scene_t *u,const int16_t *p,int t,const scene_out_t *out) {
    enum { RISE=700, OPEN=1500 };
    const int launchers=p[1], ground=p[6], seed=p[9], x0=p[10], lane=(p[11]-x0)/launchers;
    for (int j=0;j<launchers;++j) {
        const int period=2500+j*410, at=t+(seed+j*3)%7*330+j*900, cycle=at/period, v=at%period;
        const uint32_t h=hash(cycle*31+j*977+seed*7919);
        const int x=x0+(j*2+cycle)%launchers*lane+(int)(h%(unsigned)lane), y=p[4]+(int)((h>>8)%(unsigned)p[5]);
        const unsigned color=scene_tints[p[2]+(h>>14)%(unsigned)p[3]], second=scene_tints[p[2]+(h>>17)%(unsigned)p[3]];
        if (v<RISE) {
            if (u->fired[j]!=(uint32_t)cycle*2+1) { u->fired[j]=cycle*2+1; out->ring(out->to,SHOW_FX_LAUNCH,x/30-4); }
            const int q=(RISE-v)*64/RISE, r=y+(ground-y)*q*q/4096;
            for (int k=3;k>0;--k) dim(u,x,r+k*2,1,color,12-k*3);
            box(u,x,r,1,2,65535);
            continue;
        }
        if (v>=RISE+OPEN) continue;
        if (u->fired[j]!=(uint32_t)cycle*2+2) { u->fired[j]=cycle*2+2; out->ring(out->to,SHOW_FX_BOOM,(int)(h%7)-3); }
        int shape=(h>>20)%6;
        while (!(p[7]>>shape&1)) shape=(shape+1)%6;
        const int w=(v-RISE)*256/OPEN, wide=p[8]-3+(int)((h>>24)%8), count=clamp((shape==5?14:32)*u->rate/16,6,32);
        if (w<14) for (int k=-3;k<=3;++k) run(u,x-3+size(k),y+k,7-2*size(k),65535);
        for (int back=shape==2 || shape==5?4:3;back>=0;--back) { // The trail first, then the spark.
            const int q=256-(w-back*(shape==2?22:15));
            if (q>256) continue;
            const int go=256-q*q/256*q/256, sink=(shape==2?30:shape==5?22:12)*(256-q)*(256-q)/65536, fade=clamp((256-w)/6,0,16);
            for (int i=0;i<count;++i) {
                if (w>150 && (i+t/70)%3==0) continue; // The last sparks glitter.
                int dx, dy;
                spark(shape,i*256/count+(int)(h%32),i,&dx,&dy);
                const int px=x+dx*wide*go/32512, py=y+dy*wide*go/32512+sink;
                if (py>=ground) continue;
                const unsigned tone=shape==2?65184:i&1?second:color;
                if (back) dim(u,px,py,back==1 && w<110?2:1,tone,fade*(6-back)/7);
                else dim(u,px,py,w<190?2:1,w<40?65535:tone,fade);
            }
        }
    }
}
static void shoot(scene_t *u,const int16_t *p,int t) {
    const int cycle=t/p[1], v=t%p[1];
    const uint32_t h=hash(cycle*17+p[4]);
    if (v>620) return;
    const int x=40+(int)(h%170)+v/8, y=4+(int)((h>>8)%26)+v/18;
    for (int k=14;k>=0;--k) dim(u,x-k*2,y-k*8/9,k?1:2,scene_tints[p[2]],16-k);
}
static void tile(scene_t *u,const int16_t *p,int t) {
    const int w=scene_images[p[1]].w, y=p[3]+p[5]*wave(t%p[6]*256/p[6]+p[7])/127;
    for (int x=-wrap(p[4]*t/1000,w);x<W;x+=w) picture(u,p[1],x,y,false,0);
}
static bool dot(const show_text_t *t,int x,int y) { return x>=0 && y>=0 && x<t->w && y<t->h && t->bits[y*((t->w+7)/8)+x/8]>>(7-x%8)&1; }
// Small words are drawn twice as large, with round corners instead of steps.
static void letters(scene_t *u,const show_text_t *word) {
    const bool twice=word->w*2<=INK_W && word->h*2<=INK_H;
    const int k=twice?2:1;
    u->ink_w=least(word->w*k,INK_W); u->ink_h=least(word->h*k,INK_H);
    memset(u->ink,0,INK_W*INK_H);
    for (int y=0;y<u->ink_h;++y) for (int x=0;x<u->ink_w;++x) {
        bool v=dot(word,x/k,y/k);
        if (twice) {
            const int i=x>>1, j=y>>1, ex=x&1?1:-1, ey=y&1?1:-1;
            const bool side=dot(word,i+ex,j), end=dot(word,i,j+ey), far=dot(word,i-ex,j), foot=dot(word,i,j-ey);
            if (side==end && side!=foot && end!=far) v=side;
        }
        u->ink[y*INK_W+x]=v;
    }
}
static void text(scene_t *u,const int16_t *p,int t) {
    const int w=u->ink_w, h=u->ink_h, x=(W-w)>>1, y=p[1]-(h>>1), open=t<900?w*t/900:w, beam=t%4200/9-40;
    const uint16_t *tint=scene_tints+p[2]; // Top, middle, bottom, edge and shine.
    for (int pass=0;pass<2;++pass) for (int j=0;j<h;++j) for (int i=0;i<open;) { // The edge first, then the letters.
        const uint8_t *ink=u->ink+j*INK_W;
        if (!ink[i]) { ++i; continue; }
        int n=1;
        while (i+n<open && ink[i+n]) ++n;
        if (!pass) for (int k=-1;k<3;++k) run(u,x+i-1,y+j+k,n+2,tint[3]);
        else {
            run(u,x+i,y+j,n,j*2<h?mix(tint[0],tint[1],j*2*5/h*16/5):mix(tint[1],tint[2],(j*2-h)*5/h*16/5));
            const int from=beam-(j>>1)>i?beam-(j>>1):i, to=least(i+n,beam-(j>>1)+7);
            if (to>from) run(u,x+from,y+j,to-from,tint[4]);
        }
        i+=n;
    }
}
static void digit(scene_t *u,const int16_t *p,int t,const scene_out_t *out) { // Five seconds until midnight.
    const int second=least(t/1000,4), part=t%1000, id=p[1]+4-second, ready=part*41/1000;
    if (u->fired[0]!=(uint32_t)second+1) { u->fired[0]=second+1; out->ring(out->to,SHOW_FX_BEEP,0); }
    for (int i=0;i<40;++i) {
        const bool lit=i<ready;
        const int a=(i*256/40-64)&255, x=p[2]+wave(a+64)*p[4]/127, y=p[3]+wave(a)*p[4]/127;
        box(u,x-1,y-1,3,3,scene_tints[p[5]+(lit?0:1)]);
        if (lit && i==ready-1) box(u,x-2,y-2,5,5,scene_tints[p[5]+2]);
    }
    picture(u,id,p[2]-(scene_images[id].w>>1),p[3]-(scene_images[id].h>>1)+(part<120?(120-part)/20:0),false,0);
}

const show_text_t *scene_word(unsigned id) { return id>=SCENE_NEW_YEAR && id<SCENE_END?&scene_words[id-SCENE_NEW_YEAR]:NULL; }
void scene_begin(scene_t *u,void *canvas,unsigned id,const show_text_t *word) {
    const int image=scene_list[id-1].base;
    u->base=canvas; u->want=u->base+SCENE_CELLS; u->have=u->want+SCENE_CELLS; u->ink=(uint8_t*)(u->have+SCENE_CELLS);
    u->id=id; u->at=UINT32_MAX;
    if (u->image!=image) {
        const uint16_t *colors=scene_colors+scene_images[image].color;
        const uint8_t *at=scene_data+scene_images[image].data;
        u->image=image; u->row=u->late=0; u->done=u->painted=false;
        for (int o=0,n;o<SCENE_CELLS;) {
            const unsigned color=colors[next_run(&at,&n)-1];
            while (n--) u->base[o++]=color;
        }
        memcpy(u->want,u->base,SCENE_CELLS*sizeof(uint16_t));
        memset(u->have,0,SCENE_CELLS*sizeof(uint16_t));
        memset(u->lo,255,H); memset(u->hi,0,H); memset(u->from,0,H); memset(u->to,W,H);
    }
    memset(u->fired,0,sizeof(u->fired));
    letters(u,word);
}
static void widen(scene_t *u,int y) { // The part of a row that may differ from the screen.
    if (u->from[y]>=u->to[y]) { u->from[y]=u->lo[y]; u->to[y]=u->hi[y]; return; }
    if (u->lo[y]<u->from[y]) u->from[y]=u->lo[y];
    if (u->hi[y]>u->to[y]) u->to[y]=u->hi[y];
}
static void compose(scene_t *u,int t,int n,const scene_out_t *out) {
    u->rate=clamp(n*(16-u->late/8)/100,2,16); // Fewer moving parts when the link is slow.
    for (int y=0;y<H;++y) if (u->lo[y]<u->hi[y]) { // Take away what moved.
        memcpy(u->want+y*W+u->lo[y],u->base+y*W+u->lo[y],(u->hi[y]-u->lo[y])*sizeof(uint16_t));
        widen(u,y);
        u->lo[y]=255; u->hi[y]=0;
    }
    const int first=scene_list[u->id-1].first, last=first+scene_list[u->id-1].count;
    for (int i=first;i<last;++i) {
        const int16_t *p=scene_rows+i*SCENE_FIELDS;
        switch (p[0]) {
            case SPRITE: sprite(u,p,t); break;
            case FALL: fall(u,p,t); break;
            case TWINKLE: twinkle(u,p,t); break;
            case LIGHTS: lights(u,p,t); break;
            case FIRE: fire(u,p,t,out); break;
            case SHOOT: shoot(u,p,t); break;
            case TILE: tile(u,p,t); break;
            case TEXT: text(u,p,t); break;
            case DIGIT: digit(u,p,t,out); break;
        }
    }
    for (int y=0;y<H;++y) if (u->lo[y]<u->hi[y]) widen(u,y);
}
// Send only what differs from the screen, and continue there next time.
static void transmit(scene_t *u,int most,const scene_out_t *out) {
    const uint16_t *want=u->want;
    uint16_t *have=u->have;
    for (int step=0;step<H;++step) {
        const int j=(u->row+step)%H;
        for (int i=u->from[j];i<u->to[j];++i) {
            const uint16_t *row=want+j*W+i, *old=have+j*W+i, color=*row;
            if (*old==color) continue;
            if (!most--) { u->row=j; u->from[j]=i; u->done=false; return; }
            int wide=1, tall=1;
            for (int k=1;i+k<W && row[k]==color;++k) if (old[k]!=color) wide=k+1;
            for (;j+tall<H;++tall) {
                bool same=true, change=false;
                for (int k=0;same && k<wide;++k) { same=row[tall*W+k]==color; change|=old[tall*W+k]!=color; }
                if (!same || !change) break;
            }
            for (int y=0;y<tall;++y) for (int k=0;k<wide;++k) have[(j+y)*W+i+k]=color;
            out->rect(out->to,i*2,j*2,wide*2,tall*2,color);
        }
        u->from[j]=255; u->to[j]=0;
    }
    u->row=0; u->done=u->painted=true;
}
// The picture moves 15 times a second. Frames in between finish what did not fit.
void scene_frame(scene_t *u,uint32_t now,int n,int most,const scene_out_t *out) {
    const uint32_t t=now%3600000/STEP*STEP;
    if (t!=u->at) {
        if (u->painted) u->late=clamp(u->late+(u->done?-1:1),0,80); // Too much for the screen: draw a little less.
        u->at=t;
        compose(u,t,n,out);
    }
    transmit(u,most,out);
}
