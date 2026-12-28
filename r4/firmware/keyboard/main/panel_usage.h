#pragma once
#include "panel.h"
#include "usage_data.h"
#include "usage_glyphs.h"

// The AI usage page. For Codex or Claude alone it has the limits, three totals and one square for each day
// of 26 weeks. The other page has one row for each account, with the 5 hours and the week side by side.
// The computer sends the numbers, see r4/tools/usage-feed.py. web-console/usage-screen.js draws
// the same page; r4/tools/test-screen.py compares both.
typedef struct {
    const usage_t *data; // NULL until the computer has sent something.
    uint32_t age;        // Seconds since it arrived.
    unsigned page;       // One of the values below.
    unsigned dim, theme, hint, volume, brightness, mic_gain; // hint as in panel_view_t.
} usage_view_t;
enum { USAGE_CODEX, USAGE_ONLY_CLAUDE, USAGE_BOTH }; // As PANEL_USAGE and the two layouts after it.
// What is on the screen now, so that only changed areas are sent. Clear it for a full repaint.
enum { USAGE_FRAME, USAGE_STATUS, USAGE_ROW, USAGE_TOTAL=USAGE_ROW+USAGE_CARDS*(1+USAGE_KINDS),
    USAGE_WEEK_SLOT=USAGE_TOTAL+USAGE_TOTALS, USAGE_SLOTS=USAGE_WEEK_SLOT+USAGE_WEEKS };
typedef struct { uint32_t slot[USAGE_SLOTS]; } usage_drawn_t;

// Colours are 0xRRGGBB until they are sent. The look is a pale gradient with translucent cards; every
// blend happens here, because the screen itself can only fill rectangles with one of 65536 colours.
enum { USAGE_TOP=0xf1f2f4, USAGE_INK=0x343946, USAGE_SOFT=0x707788, USAGE_LABEL=0x505665, USAGE_WHITE=0xffffff, USAGE_WARN=0xf49628, USAGE_DANGER=0xe84858, USAGE_LIVE=0x2fae6b,
    USAGE_GRADIENT=0x1000000 };
enum { USAGE_PILL=36, USAGE_SQUARE=14, USAGE_PITCH=17, USAGE_GREY=PANEL_THEMES-1, USAGE_CLAUDE=PANEL_THEMES };
// Claude has its own colour; everything else follows the theme of the keyboard.
static const uint32_t usage_accents[PANEL_THEMES+1]={0x129e78,0x2d6cfa,0xec7828,0xe2548c,0x5c6476,0xd97757};
static inline bool usage_claude(const usage_card_t *c) { return !strncmp(c->name,"Claude",6); }

static inline uint32_t usage_mix(uint32_t a, uint32_t b, unsigned part, unsigned of) {
    uint32_t out=0;
    for (int s=16;s>=0;s-=8) out|=(((a>>s&255)*(of-part)+(b>>s&255)*part+of/2)/of)<<s;
    return out;
}
// Green uses the steps of red and blue, so pale greys get no tint. round is 8, or 1 to 15 in the gradient.
static inline unsigned usage_565(uint32_t c, unsigned round) {
    const unsigned r=((c>>16&255)*496+round*255)/4080, g=((c>>8&255)*496+round*255)/4080, b=((c&255)*496+round*255)/4080;
    return r<<11|(g*2+(g>>4))<<5|b;
}
static inline uint32_t usage_row(unsigned theme, unsigned y) {
    static const uint32_t low[PANEL_THEMES+1]={0xcde8e0,0xc9d6f6,0xf6deca,0xf6d4e2,0xd6dae2,0xf3dacd};
    const unsigned t=y*256/271;
    return usage_mix(USAGE_TOP,low[theme],t*t*(768-2*t)/65536,256);
}
// Rows of two neighbouring colours alternate, otherwise wide stripes would show.
static inline void usage_gradient(panel_send_t send, unsigned theme, unsigned x, unsigned y, unsigned w, unsigned h) {
    static const uint8_t order[]={1,9,5,13,3,11,7,15};
    unsigned from=y, color=usage_565(usage_row(theme,y),order[y&7]);
    for (unsigned at=y+1;at<=y+h;++at) {
        const unsigned next=at<y+h?usage_565(usage_row(theme,at),order[at&7]):0x10000;
        if (next==color) continue;
        send("fill %u,%u,%u,%u,%u",x,from,w,at-from,color);
        from=at; color=next;
    }
}
// Sixteenths of one pixel inside a round rectangle; the radius is in eighths of a pixel.
static inline unsigned usage_cover(unsigned i, unsigned j, unsigned w, unsigned h, unsigned radius) {
    const int r=radius, x=i*8, y=j*8, right=w*8-r, low=h*8-r;
    if ((x>=r && x+8<=right) || (y>=r && y+8<=low)) return 16;
    unsigned n=0;
    for (int b=1;b<8;b+=2) for (int a=1;a<8;a+=2) {
        const int dx=x+a<r?r-x-a:x+a>right?x+a-right:0, dy=y+b<r?r-y-b:y+b>low?y+b-low:0;
        n+=dx*dx+dy*dy<=r*r;
    }
    return n>13?16:n<3?0:n; // Nearly full and nearly empty pixels are not worth a command.
}
// A round rectangle with smooth corners, of which the first "fill" columns can have another colour.
// "out" is the colour around it. Equal rows are sent together.
static inline void usage_shape(panel_send_t send, unsigned theme, unsigned x, unsigned y, unsigned w, unsigned h, unsigned radius, uint32_t inside, uint32_t out, unsigned fill, uint32_t color) {
    static uint16_t rows[2][440]; // Only the display task draws.
    const unsigned flat=usage_565(inside,8), end=fill*4<72?fill*4:72;
    unsigned from=0, skip=0;
    for (unsigned j=0;j<=h;++j) {
        unsigned first=0;
        if (j<h) {
            const uint32_t around=out==USAGE_GRADIENT?usage_row(theme,y+j):out;
            for (unsigned i=0;i<w;++i) {
                const unsigned c=usage_cover(i,j,w,h,radius);
                rows[j&1][i]=flat;
                if (!c) { if (i<w/2) first=i+1; continue; }
                const uint32_t in=i<fill?usage_mix(inside,color,usage_cover(i+40,j,fill+40,h,end),16):inside;
                if (c<16 || i<fill) rows[j&1][i]=usage_565(usage_mix(around,in,c,16),8);
            }
            if (!j) skip=first;
            if (!j || (first==skip && !memcmp(rows[0],rows[1],w*sizeof(rows[0][0])))) continue;
        }
        const uint16_t *row=rows[(j-1)&1];
        for (unsigned a=skip,b;a<w-skip;a=b) {
            for (b=a+1;b<w-skip && row[b]==row[a];) ++b;
            send("fill %u,%u,%u,%u,%u",x+a,y+from,b-a,j-from,row[a]);
        }
        from=j; skip=first;
    }
}
static inline const usage_glyph_t *usage_glyph(const usage_font_t *f, const char **text) {
    const uint8_t *s=(const uint8_t *)*text;
    unsigned code=*s++;
    // The texts are ASCII or come from this file, where every other letter has three bytes.
    if (code>=0xe0) { code=(code&15)<<12|(s[0]&63)<<6|(s[1]&63); s+=2; }
    *text=(const char *)s;
    unsigned low=0, high=f->count;
    while (low<high) {
        const unsigned mid=(low+high)/2;
        if (f->glyph[mid].code<code) low=mid+1; else high=mid;
    }
    return low<f->count && f->glyph[low].code==code ? &f->glyph[low] : NULL;
}
static inline unsigned usage_width(const usage_font_t *f, const char *text) {
    unsigned width=0;
    while (*text) { const usage_glyph_t *g=usage_glyph(f,&text); if (g) width+=g->width; }
    return width;
}
// The background is "from" up to the column "edge" and "back" after it, because a text may cross the end of a fill.
static inline unsigned usage_text(panel_send_t send, const usage_font_t *f, unsigned x, unsigned y, uint32_t ink, uint32_t from, unsigned edge, uint32_t back, const char *text) {
    while (*text) {
        const usage_glyph_t *g=usage_glyph(f,&text);
        if (!g) continue;
        for (unsigned i=0;i<g->count;++i) {
            const uint8_t *r=f->rect[g->first+i];
            const unsigned left=x+(r[0]&31), right=left+r[2], cut=edge<left?left:edge>right?right:edge;
            if (cut>left) send("fill %u,%u,%u,%u,%u",left,y+r[1],cut-left,r[3],usage_565(usage_mix(from,ink,r[0]>>5,7),8));
            if (right>cut) send("fill %u,%u,%u,%u,%u",cut,y+r[1],right-cut,r[3],usage_565(usage_mix(back,ink,r[0]>>5,7),8));
        }
        x+=g->width;
    }
    return x;
}
static inline unsigned usage_plain(panel_send_t send, const usage_font_t *f, unsigned x, unsigned y, uint32_t ink, uint32_t back, const char *text) {
    return usage_text(send,f,x,y,ink,back,0,back,text);
}
static inline void usage_cut(char name[13], const char *from, unsigned most) { // A long name is cut.
    strcpy(name,from);
    for (size_t n=strlen(name);n && usage_width(&usage_name,name)>most;) name[--n]=0;
}
static inline uint32_t usage_hash(uint32_t h, const void *data, size_t n) {
    for (const uint8_t *b=data;n--;) h=(h^*b++)*16777619u;
    return h;
}
// True when the area must be drawn again.
static inline bool usage_changed(usage_drawn_t *d, unsigned slot, uint32_t h) {
    h|=1; // 0 means nothing has been drawn.
    if (d->slot[slot]==h) return false;
    d->slot[slot]=h;
    return true;
}
static inline void usage_left(char out[40], uint32_t s, bool narrow) {
    const unsigned d=s/86400, h=s/3600%24, m=s/60%60;
    if (d>1 || (d && narrow)) snprintf(out,40,"%u天",d);
    else if (d) snprintf(out,40,"1天%u小時",h);
    else if (h && narrow) snprintf(out,40,"%u小時",h);
    else if (h) snprintf(out,40,"%u小時%u分",h,m);
    else if (s) snprintf(out,40,"%u分",m?m:1);
    else snprintf(out,40,"已重置");
}
// One limit: a capsule with its name, the percentage and the time until the reset inside. "out" is the
// colour around it. A wide one has room for more words. The page about one account shows what is left, as
// Codex does, and its fill gets shorter; the page with all accounts shows what is used.
static inline void usage_limit(panel_send_t send, usage_drawn_t *d, const usage_view_t *v, const usage_card_t *card, unsigned slot, unsigned theme, unsigned kind, unsigned x, unsigned y, unsigned size, uint32_t out) {
    const usage_window_t *u=&card->window[kind];
    const bool narrow=size<200, rest=out==USAGE_GRADIENT;
    const unsigned used=u->used>100?100:u->used, shown=rest?100-used:used;
    const unsigned part=size*shown/100, fill=u->on && shown?part<6?6:part:0; // 1 % must be visible.
    char number[5]="", wait[40]="";
    if (u->on) snprintf(number,sizeof(number),"%u%%",shown);
    if (u->on && u->timed) {
        usage_left(wait,u->left>v->age?u->left-v->age:0,narrow);
        if (!narrow && u->left>v->age) strcat(wait,"後重置");
    }
    const uint32_t accent=usage_accents[usage_claude(card)?USAGE_CLAUDE:theme];
    if (!usage_changed(d,slot,usage_hash(usage_hash(accent*2+u->on,number,strlen(number))*31,wait,strlen(wait)))) return;
    if (!u->on && out!=USAGE_GRADIENT) { send("fill %u,%u,%u,%u,%u",x,y,size,USAGE_PILL,usage_565(out,8)); return; }
    const uint32_t track=usage_mix(out==USAGE_GRADIENT?usage_row(theme,y+USAGE_PILL/2):out,USAGE_WHITE,55,100);
    const uint32_t strong=theme==USAGE_GREY && v->age>=USAGE_STALE?USAGE_SOFT:used>=85?USAGE_DANGER:used>=60?USAGE_WARN:accent;
    const uint32_t color=usage_mix(track,strong,34,100);
    usage_shape(send,theme,x,y,size,USAGE_PILL,USAGE_PILL*4,track,out,fill,color);
    if (!u->on) return;
    const unsigned pad=!narrow?15:rest?10:13;
    unsigned next=usage_text(send,&usage_small,x+pad,y+8,USAGE_LABEL,color,x+fill,track,kind==USAGE_5H?"5小時":"每週");
    if (rest) next=usage_text(send,&usage_small,next,y+8,USAGE_LABEL,color,x+fill,track,narrow?"剩":"剩餘");
    usage_text(send,&usage_mid,next+6,y+6,USAGE_INK,color,x+fill,track,number);
    usage_text(send,&usage_small,x+size-pad-usage_width(&usage_small,wait),y+8,USAGE_LABEL,color,x+fill,track,wait);
}
// The dot to the right of a name: green, orange when an update is missing, red when the numbers are old
// or could not be read. The website explains it.
static inline uint32_t usage_state(const usage_view_t *v, bool ok) {
    return !ok || v->age>=USAGE_STALE?USAGE_DANGER:v->age>=USAGE_LATE?USAGE_WARN:USAGE_LIVE;
}
// Empty, unless a key has changed something a moment ago.
static inline void usage_hint(char out[40], const usage_view_t *v) {
    out[0]=0;
    if (v->hint==3) snprintf(out,40,"麥克風增益 %u",v->mic_gain);
    else if (v->hint) snprintf(out,40,v->hint==1?"音量 %u%%":"燈光 %u%%",v->hint==1?v->volume:(v->brightness*100+127)/255);
}
static inline void usage_accounts(panel_send_t send, usage_drawn_t *d, const usage_view_t *v, unsigned theme) {
    const usage_t *u=v->data;
    const unsigned top=(262-82*u->cards)/2;
    char text[40], name[13];
    usage_hint(text,v);
    if (usage_changed(d,USAGE_STATUS,usage_hash(1,text,strlen(text)))) {
        usage_gradient(send,theme,300,251,160,21);
        usage_plain(send,&usage_small,460-usage_width(&usage_small,text),251,USAGE_INK,usage_row(theme,261),text);
    }
    for (unsigned i=0;i<u->cards;++i) {
        const usage_card_t *c=&u->card[i];
        const unsigned slot=USAGE_ROW+(1+USAGE_KINDS)*i, y=top+82*i;
        const uint32_t card=usage_mix(usage_row(theme,y+37),USAGE_WHITE,42,100);
        usage_cut(name,c->name,85);
        if (!d->slot[slot]) usage_shape(send,theme,20,y,440,74,128,card,USAGE_GRADIENT,0,0);
        const uint32_t dot=usage_state(v,c->ok);
        if (usage_changed(d,slot,usage_hash(dot*2+c->ok,name,strlen(name)))) {
            send("fill 31,%u,98,60,%u",y+7,usage_565(card,8));
            usage_plain(send,&usage_name,31,c->ok?y+22:y+12,USAGE_INK,card,name);
            usage_shape(send,theme,36+usage_width(&usage_name,name),c->ok?y+31:y+21,8,8,32,dot,card,0,0);
            if (!c->ok) usage_plain(send,&usage_small,31,y+40,USAGE_DANGER,card,"讀不到用量");
        }
        for (unsigned k=0;k<USAGE_KINDS;++k) usage_limit(send,d,v,c,slot+1+k,theme,k,136+159*k,y+19,151,card);
    }
}
static inline void usage_activity(panel_send_t send, usage_drawn_t *d, const usage_view_t *v, const usage_card_t *c, unsigned theme) {
    static const uint8_t strength[]={7,20,40,64,90};
    char text[40], name[13];
    const uint32_t dot=usage_state(v,c->ok);
    usage_hint(text,v);
    usage_cut(name,c->name,100);
    if (usage_changed(d,USAGE_STATUS,usage_hash(usage_hash(dot,text,strlen(text)),name,strlen(name)))) {
        const unsigned y=text[0]?6:18;
        usage_gradient(send,theme,20,4,116,52);
        usage_plain(send,&usage_name,22,y,USAGE_INK,usage_row(theme,y+14),name);
        usage_shape(send,theme,28+usage_width(&usage_name,name),y+9,8,8,32,dot,USAGE_GRADIENT,0,0);
        usage_plain(send,&usage_small,22,33,USAGE_INK,usage_row(theme,43),text);
    }
    if (c->window[USAGE_5H].on && c->window[USAGE_WEEK].on)
        for (unsigned k=0;k<USAGE_KINDS;++k) usage_limit(send,d,v,c,USAGE_ROW+1+k,theme,k,138+166*k,14,156,USAGE_GRADIENT);
    else usage_limit(send,d,v,c,USAGE_ROW+1,theme,c->window[USAGE_5H].on?USAGE_5H:USAGE_WEEK,138,14,322,USAGE_GRADIENT);
    for (unsigned i=0;i<USAGE_TOTALS;++i) {
        const unsigned x=20+150*i;
        const uint32_t card=usage_mix(usage_row(theme,94),USAGE_WHITE,55,100);
        if (!usage_changed(d,USAGE_TOTAL+i,usage_hash(2+c->yesterday,c->total[i],strlen(c->total[i])))) continue;
        usage_shape(send,theme,x,64,140,60,96,card,USAGE_GRADIENT,0,0);
        usage_plain(send,&usage_small,x+14,69,USAGE_SOFT,card,i==0?c->yesterday?"昨天":"今天":i==1?"7天":"30天");
        usage_plain(send,&usage_big,x+14,84,USAGE_INK,card,c->total[i]);
    }
    for (unsigned w=0;w<USAGE_WEEKS;++w) {
        const unsigned first=w*7, count=c->days>first+7?7:c->days-first, x=20+USAGE_PITCH*w;
        if (!usage_changed(d,USAGE_WEEK_SLOT+w,usage_hash(count,c->level+first,count))) continue;
        if (count<7) usage_gradient(send,theme,x,140,USAGE_SQUARE,USAGE_PITCH*7-3); // A new week has begun.
        for (unsigned i=0;i<count;++i) {
            const unsigned level=c->level[first+i], y=140+USAGE_PITCH*i;
            const uint32_t color=usage_mix(usage_row(theme,y+7),level?usage_accents[theme]:USAGE_INK,strength[level],100);
            usage_shape(send,theme,x,y,USAGE_SQUARE,USAGE_SQUARE,28,color,USAGE_GRADIENT,0,0);
        }
    }
}
// The account that fills the page, or NULL for the page with all of them. Without the chosen account it is
// the first one, so somebody with only one of the two always sees it.
static inline const usage_card_t *usage_one(const usage_view_t *v) {
    const usage_t *u=v->data;
    if (!u || (v->page==USAGE_BOTH && u->cards>1)) return NULL;
    const usage_card_t *one=&u->card[0];
    for (unsigned i=u->cards;i--;)
        if (v->page==USAGE_ONLY_CLAUDE?usage_claude(&u->card[i]):!strncmp(u->card[i].name,"Codex",5)) one=&u->card[i];
    return one->days?one:NULL;
}
static inline void usage_draw(panel_send_t send, const usage_view_t *v, usage_drawn_t *d) {
    const usage_t *u=v->data;
    const usage_card_t *one=usage_one(v);
    const bool old=u && v->age>=USAGE_STALE; // Old numbers make the whole page grey.
    const unsigned theme=old || v->theme>=PANEL_THEMES?USAGE_GREY:one && usage_claude(one)?USAGE_CLAUDE:v->theme;
    const unsigned kinds=one?(1+(unsigned)(one-u->card))*4+one->window[USAGE_5H].on*2+one->window[USAGE_WEEK].on:0;
    const uint32_t frame=(((v->dim*8+theme)*2+old)*8+(u?u->cards:0))*16+kinds;
    if (usage_changed(d,USAGE_FRAME,frame*2)) {
        memset(d,0,sizeof(*d));
        usage_changed(d,USAGE_FRAME,frame*2);
        send("dim=%u",v->dim);
        usage_gradient(send,theme,0,0,480,272);
        static const char *const wait[]={"等待電腦傳送用量資料","請在電腦執行 usage-feed"};
        for (unsigned i=0;!u && i<2;++i)
            usage_plain(send,&usage_small,240-usage_width(&usage_small,wait[i])/2,112+24*i,i?USAGE_SOFT:USAGE_INK,usage_row(theme,121+24*i),wait[i]);
    }
    if (!u) return;
    if (one) usage_activity(send,d,v,one,theme); else usage_accounts(send,d,v,theme);
}
