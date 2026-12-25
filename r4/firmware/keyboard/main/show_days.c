#include "show_days.h"
#include "show_glyphs.h"
#include "show_sound.h"
#include <string.h>

#define DAY 86400u
#define NIGHT (DAY-5) // The countdown reaches zero at midnight.
#define RGB(r,g,b) ((r)>>3<<11|(g)>>2<<5|(b)>>3)
// Lunar New Year, Dragon Boat Festival, Qixi and Mid-Autumn as month*100+date, from the new moons in UTC+8.
enum { LUNAR_FIRST=2026, LUNAR_YEARS=20 };
static const uint16_t lunar[LUNAR_YEARS][4]={{217,619,819,925},{206,609,808,915},{126,528,826,1003},{213,616,816,922},{203,605,805,912},
    {123,624,824,1001},{211,612,812,919},{131,601,801,908},{219,620,820,927},{208,610,810,916},{128,530,828,1004},{215,618,817,924},
    {204,607,807,913},{124,527,826,1002},{212,614,814,920},{201,603,803,910},{122,622,822,928},{210,611,811,917},{130,531,731,1005},{217,619,819,925}};
enum { BY_DATE, BY_LUNAR, BY_SUNDAY };
typedef char every_day_has_a_clip[SHOW_SLOTS==SHOW_FILES+DAY_COUNT?1:-1];
typedef char every_day_has_a_scene[SCENE_NEW_YEAR+DAY_COUNT-DAY_NEW_YEAR==SCENE_END?1:-1];
// value: month*100+date; or the lunar column with days to add; or the month of the second Sunday.
static const struct { uint8_t rule, length, show, tune; int16_t value; int8_t add; show_theme_t theme; } days[DAY_COUNT-DAY_OWN]={
    {BY_DATE,1,SHOW_COUNTDOWN,SHOW_TUNE_AULD,1231,0,{0,{RGB(255,222,70),RGB(255,255,255),RGB(255,160,50),RGB(70,210,255),RGB(255,110,200),RGB(255,222,70)}}},
    {BY_DATE,1,SHOW_FIREWORKS,SHOW_TUNE_AULD,101,0,{0,{RGB(255,222,70),RGB(255,255,255),RGB(255,160,50),RGB(70,210,255),RGB(255,110,200),RGB(255,222,70)}}},
    {BY_LUNAR,1,SHOW_FIREWORKS,SHOW_TUNE_FESTIVE,0,-1,{0,{RGB(255,60,50),RGB(255,200,60),RGB(255,120,40),RGB(255,230,150),RGB(255,60,50),RGB(255,200,60)}}},
    {BY_LUNAR,3,SHOW_FIREWORKS,SHOW_TUNE_FESTIVE,0,0,{0,{RGB(255,60,50),RGB(255,200,60),RGB(255,120,40),RGB(255,230,150),RGB(255,60,50),RGB(255,200,60)}}},
    {BY_LUNAR,1,SHOW_CONFETTI,SHOW_TUNE_FESTIVE,0,14,{RGB(80,10,16),{RGB(255,80,50),RGB(255,200,60),RGB(255,130,40),RGB(255,235,160),RGB(255,80,50),RGB(255,200,60)}}},
    {BY_DATE,1,SHOW_CONFETTI,SHOW_TUNE_CANON,214,0,{RGB(70,10,40),{RGB(255,70,110),RGB(255,150,180),RGB(255,255,255),RGB(255,40,80),RGB(255,190,210),RGB(255,110,150)}}},
    {BY_DATE,1,SHOW_CONFETTI,SHOW_TUNE_CANON,404,0,{RGB(10,60,100),{RGB(255,70,80),RGB(255,160,50),RGB(255,222,70),RGB(70,230,130),RGB(70,210,255),RGB(255,110,200)}}},
    {BY_SUNDAY,1,SHOW_CONFETTI,SHOW_TUNE_CANON,5,0,{RGB(80,20,50),{RGB(255,130,160),RGB(255,190,210),RGB(255,255,255),RGB(255,90,120),RGB(255,220,160),RGB(255,160,190)}}},
    {BY_LUNAR,1,SHOW_CONFETTI,SHOW_TUNE_FESTIVE,1,0,{RGB(8,50,50),{RGB(70,230,130),RGB(160,240,120),RGB(255,222,70),RGB(70,210,200),RGB(255,255,255),RGB(255,160,50)}}},
    {BY_DATE,1,SHOW_CONFETTI,SHOW_TUNE_CANON,808,0,{RGB(12,30,70),{RGB(70,150,255),RGB(150,210,255),RGB(255,255,255),RGB(255,222,70),RGB(70,210,255),RGB(120,180,255)}}},
    {BY_LUNAR,1,SHOW_CONFETTI,SHOW_TUNE_MOON,2,0,{RGB(30,16,70),{RGB(200,160,255),RGB(255,190,230),RGB(255,255,255),RGB(255,222,120),RGB(160,190,255),RGB(255,140,200)}}},
    {BY_LUNAR,1,SHOW_FIREWORKS,SHOW_TUNE_MOON,3,0,{0,{RGB(255,230,140),RGB(255,200,80),RGB(255,255,255),RGB(255,170,60),RGB(200,210,255),RGB(255,230,140)}}},
    {BY_DATE,1,SHOW_FIREWORKS,SHOW_TUNE_FESTIVE,1010,0,{0,{RGB(255,60,60),RGB(255,255,255),RGB(80,130,255),RGB(255,200,60),RGB(255,60,60),RGB(80,130,255)}}},
    {BY_DATE,1,SHOW_CONFETTI,SHOW_TUNE_SPOOKY,1031,0,{RGB(24,10,36),{RGB(255,130,20),RGB(170,80,230),RGB(120,220,60),RGB(255,170,40),RGB(255,100,0),RGB(200,120,255)}}},
    {BY_DATE,2,SHOW_CONFETTI,SHOW_TUNE_JINGLE,1224,0,{RGB(6,50,36),{RGB(255,255,255),RGB(230,40,50),RGB(255,255,255),RGB(60,200,90),RGB(255,210,80),RGB(255,255,255)}}},
};
static bool leap(int y) { return y%4==0 && (y%100 || y%400==0); }
static int month_length(int y, int m) { static const uint8_t n[12]={31,28,31,30,31,30,31,31,30,31,30,31}; return n[m-1]+(m==2 && leap(y)); }
static int number(int y, int m, int d) { // Days since 1970.
    int n=(y-1970)*365+(y-1969)/4-(y-1901)/100+(y-1601)/400+d-1;
    while (--m) n+=month_length(y,m);
    return n;
}
void show_days_defaults(show_days_t *p) {
    memset(p,0,sizeof(*p));
    p->schema=1; p->volume=40; p->hourly=1; p->from=9; p->to=22; p->seconds=20;
    for (unsigned i=0;i<DAY_COUNT;++i) p->show[i]=i<DAY_OWN?SHOW_CONFETTI:days[i-DAY_OWN].show;
}
bool show_days_valid(const show_days_t *p) {
    if (p->schema!=1 || p->mine>>DAY_COUNT || p->volume>100 || p->hourly>1 || p->from>=p->to || p->to>24 || p->seconds<5 || p->seconds>120) return false;
    for (unsigned i=0;i<DAY_COUNT;++i)
        if (p->show[i]>=SHOW_CHOICES || SHOW_IS_GAME(p->show[i]) || p->show[i]==SHOW_DECIDE || p->sound[i]>=DAY_SOUND_COUNT) return false;
    if (p->show[DAY_COUNTDOWN] && p->show[DAY_COUNTDOWN]!=SHOW_COUNTDOWN) return false;
    for (unsigned i=0;i<DAY_OWN;++i)
        if (p->month[i]>12 || (p->month[i] ? !p->date[i] || p->date[i]>month_length(2028,p->month[i]) : p->date[i])) return false;
    return true;
}
int show_day_first(const show_days_t *p, unsigned day, int year) {
    if (day<DAY_OWN) {
        if (!p->month[day]) return -1;
        const int most=month_length(year,p->month[day]); // 29 February: one day earlier in other years.
        return number(year,p->month[day],p->date[day]>most?most:p->date[day]);
    }
    const int value=days[day-DAY_OWN].value;
    if (days[day-DAY_OWN].rule==BY_DATE) return number(year,value/100,value%100);
    if (days[day-DAY_OWN].rule==BY_SUNDAY) { // 1970 began on a Thursday.
        const int first=number(year,value,1);
        return first+(7-(first+4)%7)%7+7;
    }
    if (year<LUNAR_FIRST || year>=LUNAR_FIRST+LUNAR_YEARS) return -1;
    const int v=lunar[year-LUNAR_FIRST][value];
    return number(year,v/100,v%100)+days[day-DAY_OWN].add;
}
unsigned show_days_today(const show_days_t *p, uint32_t local) {
    const int today=local/DAY;
    int year=1970+today/366;
    while (number(year+1,1,1)<=today) ++year;
    for (unsigned i=0;i<DAY_COUNT;++i) {
        if (i==DAY_COUNTDOWN || !p->show[i]) continue;
        const int first=show_day_first(p,i,year);
        if (first>=0 && today>=first && today<first+(i<DAY_OWN?1:days[i-DAY_OWN].length)) return i;
    }
    return DAY_COUNT;
}
unsigned show_days_due(uint32_t *done, const show_days_t *p, uint32_t local) {
    if (!local) return DAY_COUNT;
    const uint32_t today=local/DAY, second=local%DAY, hour=second/3600;
    uint32_t slot=today*32+hour; // One number for each hour, and two more for the whole day and for midnight.
    if (p->show[DAY_COUNTDOWN] && second>=NIGHT) {
        slot=today*32+30;
        const uint32_t next=(today+1);
        int year=1970+today/366;
        while (number(year+1,1,1)<=(int)today) ++year;
        if (*done!=slot && number(year+1,1,1)==(int)next) { *done=slot; return DAY_COUNTDOWN; }
        return DAY_COUNT;
    }
    if (hour<p->from || hour>=p->to) return DAY_COUNT;
    if (!p->hourly) slot=today*32+31;
    if (*done==slot || *done==slot+1) return DAY_COUNT; // Or it has just played and the clock went back a little.
    const unsigned day=show_days_today(p,local);
    if (day<DAY_COUNT) *done=slot;
    return day;
}
unsigned show_day_seconds(const show_days_t *p, unsigned day) { return day==DAY_COUNTDOWN?60:p->seconds; }
uint32_t show_day_clip_ms(const show_days_t *p, const show_media_t *m) {
    const uint32_t wish=p->seconds*1000u, most=600000;
    const uint32_t once=m->frames>1?m->frames*m->ms:m->audio/SHOW_TRACK_BLOCK*SHOW_TRACK_SAMPLES/(SHOW_TRACK_RATE/1000);
    if (!once) return wish; // A picture without sound.
    const uint32_t rounds=(wish+once/2)/once;
    return once>most?most:once*(rounds?rounds:1);
}
show_day_music_t show_day_music(const show_days_t *p, unsigned day, bool audio) {
    const unsigned sound=p->sound[day];
    if (sound==DAY_SOUND_OFF) return (show_day_music_t){0,-1,false,false};
    if (sound>=DAY_SOUND_TUNE) return (show_day_music_t){SHOW_TUNE_FIRST+sound-DAY_SOUND_TUNE,-1,true,false};
    if (sound>=DAY_SOUND_CLIP) return (show_day_music_t){0,sound-DAY_SOUND_CLIP,false,false};
    if (audio) return (show_day_music_t){0,-1,true,true};
    return (show_day_music_t){day<DAY_OWN?SHOW_TUNE_BIRTHDAY:days[day-DAY_OWN].tune,-1,true,true};
}
const show_theme_t *show_day_theme(unsigned day) { return day>=DAY_OWN && day<DAY_COUNT?&days[day-DAY_OWN].theme:NULL; }
unsigned show_day_scene(unsigned day, unsigned show) {
    if (day>=DAY_COUNT || show!=(day<DAY_OWN?SHOW_CONFETTI:days[day-DAY_OWN].show)) return 0;
    return day<DAY_OWN?SCENE_PARTY:day==DAY_COUNTDOWN?SCENE_COUNT:SCENE_NEW_YEAR+day-DAY_NEW_YEAR;
}
const show_text_t *show_day_greeting(unsigned day) {
    if (day<DAY_OWN || day>=DAY_COUNT) return NULL;
    return &show_greetings[day==DAY_COUNTDOWN?0:day-DAY_NEW_YEAR];
}
