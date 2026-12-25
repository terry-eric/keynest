// When a holiday program starts, and the calendar as JSON for tools/test-show.cjs.
#include "show_json.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define AT(y,m,d,h,min,s) ((uint32_t)(days_from(y,m,d)*86400u+(h)*3600u+(min)*60u+(s)))
static int days_from(int y,int m,int d) { y-=m<=2; const int era=y/400, yoe=y-era*400, doy=(153*(m+(m>2?-3:9))+2)/5+d-1; return era*146097+yoe*365+yoe/4-yoe/100+doy-719468; }
static show_days_t p;
static uint32_t done;
static show_media_t own; // The clip of one day.
static unsigned own_day=DAY_COUNT;
static bool find(unsigned slot,show_media_t *out) { if (slot!=SHOW_FILES+own_day) return false; *out=own; return true; }
static unsigned count(uint32_t from,uint32_t to,unsigned want) { // Starts between two times, one look a second.
    unsigned n=0;
    for (uint32_t t=from;t<to;++t) { unsigned day=show_days_due(&done,&p,t); if (day<DAY_COUNT) { assert(day==want); ++n; } }
    return n;
}
static void list(const char *name,const uint8_t *v,unsigned n) { printf("\"%s\":[",name); for (unsigned i=0;i<n;++i) printf("%s%u",i?",":"",v[i]); printf("]"); }
static void print(const show_days_t *d) {
    printf("{\"volume\":%u,\"hourly\":%u,\"from\":%u,\"to\":%u,\"seconds\":%u,",d->volume,d->hourly,d->from,d->to,d->seconds);
    list("show",d->show,DAY_COUNT); printf(","); list("sound",d->sound,DAY_COUNT); printf(","); list("month",d->month,DAY_OWN); printf(","); list("date",d->date,DAY_OWN);
    uint8_t mine[DAY_COUNT]; for (unsigned i=0;i<DAY_COUNT;++i) mine[i]=d->mine>>i&1;
    printf(","); list("mine",mine,DAY_COUNT); printf("}");
}
int main(void) {
    show_days_defaults(&p);
    assert(show_days_valid(&p) && show_days_due(&done,&p,0)==DAY_COUNT);
    // Christmas: at once when the time is known, then on the hour, from 9 to 22.
    assert(show_days_due(&done,&p,AT(2026,12,25,14,20,5))==DAY_CHRISTMAS && show_days_due(&done,&p,AT(2026,12,25,14,20,6))==DAY_COUNT);
    assert(count(AT(2026,12,25,14,20,7),AT(2026,12,25,15,0,0),DAY_CHRISTMAS)==0 && show_days_due(&done,&p,AT(2026,12,25,15,0,0))==DAY_CHRISTMAS);
    assert(count(AT(2026,12,25,15,0,1),AT(2026,12,26,12,0,0),DAY_CHRISTMAS)==6); // 16 to 21.
    done=0; // The clock is set back over the hour that has just played.
    assert(show_days_due(&done,&p,AT(2026,12,25,16,0,0))==DAY_CHRISTMAS && show_days_due(&done,&p,AT(2026,12,25,15,59,58))==DAY_COUNT);
    assert(show_days_due(&done,&p,AT(2026,12,25,16,0,0))==DAY_COUNT && show_days_due(&done,&p,AT(2026,12,25,17,0,0))==DAY_CHRISTMAS);
    done=0; assert(count(AT(2026,12,24,0,0,0),AT(2026,12,26,0,0,0),DAY_CHRISTMAS)==26);
    p.hourly=0; done=0; assert(count(AT(2026,12,24,0,0,0),AT(2026,12,26,0,0,0),DAY_CHRISTMAS)==2); p.hourly=1;
    p.show[DAY_CHRISTMAS]=0; assert(count(AT(2026,12,24,0,0,0),AT(2026,12,26,0,0,0),DAY_COUNT)==0);
    // New Year's Eve: once, five seconds before midnight, also outside the hours of the day. Then New Year.
    done=0; assert(count(AT(2026,12,31,20,0,0),AT(2026,12,31,23,59,55),DAY_COUNT)==0);
    assert(show_days_due(&done,&p,AT(2026,12,31,23,59,55))==DAY_COUNTDOWN && show_days_due(&done,&p,AT(2026,12,31,23,59,56))==DAY_COUNT);
    assert(count(AT(2027,1,1,0,0,0),AT(2027,1,1,8,59,59),DAY_COUNT)==0 && show_days_due(&done,&p,AT(2027,1,1,9,0,0))==DAY_NEW_YEAR);
    assert(count(AT(2026,11,30,23,59,50),AT(2026,12,1,0,0,5),DAY_COUNT)==0 && show_day_seconds(&p,DAY_COUNTDOWN)==60 && show_day_seconds(&p,DAY_MOON)==20);
    p.show[DAY_COUNTDOWN]=0; done=0; assert(count(AT(2026,12,31,23,59,50),AT(2027,1,1,0,0,5),DAY_COUNT)==0);
    show_days_defaults(&p);
    // Known dates.
    static const struct { short y,m,d; uint8_t day; } known[]={{2026,2,16,DAY_EVE},{2026,2,17,DAY_SPRING},{2026,2,19,DAY_SPRING},{2026,3,3,DAY_LANTERN},{2026,5,10,DAY_MOTHER},{2026,6,19,DAY_DRAGON},{2026,8,19,DAY_QIXI},
        {2026,9,25,DAY_MOON},{2027,2,5,DAY_EVE},{2027,2,6,DAY_SPRING},{2027,5,9,DAY_MOTHER},{2028,5,14,DAY_MOTHER},{2030,2,3,DAY_SPRING},{2026,2,14,DAY_VALENTINE},{2026,4,4,DAY_CHILDREN},{2026,8,8,DAY_FATHER},{2026,10,10,DAY_NATIONAL},{2026,10,31,DAY_HALLOWEEN},{2026,1,1,DAY_NEW_YEAR},{2026,7,1,DAY_COUNT},{2026,2,20,DAY_COUNT}};
    for (unsigned i=0;i<sizeof(known)/sizeof(known[0]);++i) assert(show_days_today(&p,AT(known[i].y,known[i].m,known[i].d,12,0,0))==known[i].day);
    // Own days win over a holiday on the same day. 29 February moves to the 28th in other years.
    p.month[0]=12; p.date[0]=25; p.month[1]=2; p.date[1]=29;
    assert(show_days_valid(&p) && show_days_today(&p,AT(2026,12,25,9,0,0))==0 && show_days_today(&p,AT(2027,2,28,9,0,0))==1 && show_days_today(&p,AT(2028,2,28,9,0,0))==DAY_COUNT && show_days_today(&p,AT(2028,2,29,9,0,0))==1);

    // Together with the control: a holiday waits for programs, games and quiet, and any key ends it.
    static show_control_t c; static show_prefs_t prefs; show_input_t in={0};
    show_prefs_defaults(&prefs); done=0; in.online=true; in.now=5000; uint32_t noon=AT(2026,10,31,12,0,0);
    show_control_tick(&c,&prefs,&in);
    show_control_play(&c,SHOW_PET,0,SHOW_BY_WEB,5000); show_control_days(&c,&done,&p,find,noon,true,5000); assert(c.playing==SHOW_PET);
    show_control_play(&c,0,0,SHOW_BY_WEB,5000); show_control_days(&c,&done,&p,find,noon+1,false,5000); assert(!c.playing);
    show_control_days(&c,&done,&p,find,noon+2,true,5000); assert(c.playing==SHOW_CONFETTI && c.origin==SHOW_BY_DAY && c.day==1+DAY_HALLOWEEN);
    in.now=24900; show_control_tick(&c,&prefs,&in); assert(c.playing); in.now=25100; show_control_tick(&c,&prefs,&in); assert(!c.playing);
    show_control_days(&c,&done,&p,find,noon+3600,true,30000); assert(c.playing); in.now=30005; in.down=in.pressed=2;
    assert(show_control_tick(&c,&prefs,&in)==2 && !c.playing); // The key still does its work.
    show_control_play(&c,SHOW_CLOCK,0,SHOW_BY_IDLE,31000); show_control_days(&c,&done,&p,find,noon+7200,true,31000); assert(c.origin==SHOW_BY_DAY); // It replaces the idle clock.
    show_control_play(&c,SHOW_EYES,0,SHOW_BY_KEY,31000); assert(!c.day);
    show_control_day(&c,&p,DAY_MOON,find,32000); assert(c.playing==SHOW_FIREWORKS && c.day==1+DAY_MOON); show_control_day(&c,&p,DAY_COUNT,find,32000); assert(c.day==1+DAY_MOON);

    // A clip of the day's own: only when chosen and present, and always to its end.
    own=(show_media_t){60,34,100,75,5000,0}; own_day=DAY_MOON;
    show_control_day(&c,&p,DAY_MOON,find,40000); assert(c.playing==SHOW_FIREWORKS); p.mine=1u<<DAY_MOON;
    show_control_day(&c,&p,DAY_MOON,find,40000); assert(c.playing==SHOW_CHOICES+DAY_MOON && c.day==1+DAY_MOON && c.until==40000+22500); // Three rounds of 7.5 seconds.
    in.pressed=in.down=0; in.now=62400; show_control_tick(&c,&prefs,&in); assert(c.playing); in.now=62500; show_control_tick(&c,&prefs,&in); assert(!c.playing);
    own.frames=600; show_control_day(&c,&p,DAY_MOON,find,40000); assert(c.until==100000); own.frames=1; show_control_day(&c,&p,DAY_MOON,find,40000); assert(c.until==60000);
    own.audio=256*713; show_control_day(&c,&p,DAY_MOON,find,40000); assert(c.until==40000+30005); own.audio=0; own.frames=20000; own.ms=10000; show_control_day(&c,&p,DAY_MOON,find,40000); assert(c.until==640000);
    own_day=DAY_EVE; show_control_day(&c,&p,DAY_MOON,find,40000); assert(c.playing==SHOW_FIREWORKS); show_control_day(&c,&p,DAY_MOON,NULL,40000); assert(c.playing==SHOW_FIREWORKS);
    // New Year's Eve: five seconds are counted first. Any key, or another program, also ends what would follow.
    own=(show_media_t){60,34,100,300,5000,0}; own_day=DAY_COUNTDOWN; p.mine=1u<<DAY_COUNTDOWN; done=0; c.playing=0;
    show_control_days(&c,&done,&p,find,AT(2026,12,31,23,59,55),true,70000); assert(c.playing==SHOW_COUNTDOWN && c.next==SHOW_CHOICES+DAY_COUNTDOWN);
    in.now=74990; show_control_tick(&c,&prefs,&in); assert(c.playing==SHOW_COUNTDOWN); in.now=75000; show_control_tick(&c,&prefs,&in);
    assert(c.playing==SHOW_CHOICES+DAY_COUNTDOWN && c.day==1+DAY_COUNTDOWN && c.origin==SHOW_BY_DAY && !c.next); in.now=105000; show_control_tick(&c,&prefs,&in); assert(!c.playing);
    show_control_day(&c,&p,DAY_COUNTDOWN,find,110000); in.now=111000; in.pressed=in.down=1; show_control_tick(&c,&prefs,&in); assert(!c.playing && !c.next); in.pressed=in.down=0; in.now=120000; show_control_tick(&c,&prefs,&in); assert(!c.playing);
    show_control_day(&c,&p,DAY_COUNTDOWN,find,130000); show_control_play(&c,SHOW_EYES,0,SHOW_BY_WEB,131000); in.now=140000; show_control_tick(&c,&prefs,&in); assert(c.playing==SHOW_EYES);
    p.mine=0;

    printf("{\"defaults\":"); show_days_defaults(&p); print(&p);
    p.month[0]=12; p.date[0]=25; p.month[1]=2; p.date[1]=29;
    printf(",\"own\":{"); list("month",p.month,DAY_OWN); printf(","); list("date",p.date,DAY_OWN); printf("},\"first\":[");
    for (int y=2024;y<2048;++y) { printf("%s[",y>2024?",":""); for (unsigned i=0;i<DAY_COUNT;++i) printf("%s%d",i?",":"",show_day_first(&p,i,y)); printf("]"); }
    const uint32_t from=AT(2025,12,30,0,0,0);
    printf("],\"from\":%lu,\"today\":[",(unsigned long)from);
    for (int i=0;i<7400;++i) printf("%s%u",i?",":"",show_days_today(&p,from+i*86400u));
    printf("],\"themes\":[");
    for (unsigned i=0;i<DAY_COUNT;++i) {
        const show_theme_t *t=show_day_theme(i);
        if (!t) { printf("%snull",i?",":""); continue; }
        printf(",{\"back\":%u,\"colors\":[",t->back); for (int k=0;k<6;++k) printf("%s%u",k?",":"",t->colors[k]); printf("]}");
    }
    printf("],\"greetings\":[");
    for (unsigned i=0;i<DAY_COUNT;++i) {
        const show_text_t *g=show_day_greeting(i);
        if (!g) { printf("%snull",i?",":""); continue; }
        printf(",[%u,%u,\"",g->w,g->h); for (int k=0;k<(g->w+7)/8*g->h;++k) printf("%02x",g->bits[k]); printf("\"]");
    }
    printf("],\"music\":[");
    for (unsigned day=0,n=0;day<DAY_COUNT;++day) for (unsigned sound=0;sound<DAY_SOUND_COUNT;++sound) for (int audio=0;audio<2;++audio) {
        p.sound[day]=sound; const show_day_music_t m=show_day_music(&p,day,audio);
        printf("%s[%u,%u,%d,%u,%d,%d,%d]",n++?",":"",day,sound,audio,m.tune,m.clip,m.effects,m.track);
    }
    // Settings that must be refused, judged by both sides.
    printf("],\"checks\":[");
    struct { size_t at; uint8_t value; } bad[]={{0,1},{offsetof(show_days_t,volume),101},{offsetof(show_days_t,volume),0},{offsetof(show_days_t,hourly),2},{offsetof(show_days_t,from),22},{offsetof(show_days_t,to),25},{offsetof(show_days_t,to),24},{offsetof(show_days_t,seconds),4},{offsetof(show_days_t,seconds),121},
        {offsetof(show_days_t,show)+5,SHOW_SNAKE},{offsetof(show_days_t,show)+5,SHOW_DECIDE},{offsetof(show_days_t,show)+5,SHOW_CHOICES},{offsetof(show_days_t,show)+5,SHOW_MEDIA+3},{offsetof(show_days_t,show)+DAY_COUNTDOWN,SHOW_FIREWORKS},{offsetof(show_days_t,show)+DAY_COUNTDOWN,0},
        {offsetof(show_days_t,sound)+3,DAY_SOUND_COUNT},{offsetof(show_days_t,sound)+3,DAY_SOUND_COUNT-1},{offsetof(show_days_t,month)+2,3},{offsetof(show_days_t,date)+2,3},{offsetof(show_days_t,month),13},{offsetof(show_days_t,date),31},{offsetof(show_days_t,date),32},{offsetof(show_days_t,date)+1,30}};
    for (unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
        show_days_defaults(&p); p.month[0]=12; p.date[0]=25; p.month[1]=2; p.date[1]=29;
        ((uint8_t*)&p)[bad[i].at]=bad[i].value;
        cJSON *j=cJSON_CreateObject(); show_days_json(j,&p); show_days_t q={0}; const bool ok=show_days_parse(j,&q);
        assert(ok==show_days_valid(&p) && (!ok || !memcmp(&p,&q,sizeof(p))));
        cJSON *copy=cJSON_Duplicate(j,1); cJSON_AddNumberToObject(copy,"more",1); assert(!show_days_parse(copy,&q)); cJSON_Delete(copy);
        copy=cJSON_Duplicate(j,1); cJSON_DeleteItemFromObjectCaseSensitive(copy,"mine"); q.mine=5; assert(show_days_parse(copy,&q)==ok && (!ok || q.mine==5)); cJSON_AddNumberToObject(copy,"mine",1); assert(!show_days_parse(copy,&q)); cJSON_Delete(copy);
        char *text=cJSON_PrintUnformatted(j); cJSON *quoted=cJSON_CreateString(text); char *line=cJSON_PrintUnformatted(quoted);
        printf("%s[%s,%d]",i?",":"",line,ok); cJSON_free(text); cJSON_free(line); cJSON_Delete(quoted); cJSON_Delete(j);
    }
    printf("]}\n");
    return 0;
}
