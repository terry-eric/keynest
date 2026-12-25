#include "show_control.h"
#include <string.h>

void show_prefs_defaults(show_prefs_t *p) {
    memset(p,0,sizeof(*p));
    p->schema=1; p->seconds=8; p->minutes=5; p->button=SHOW_SHUFFLE;
}
bool show_takes_keys(unsigned id) { return SHOW_IS_GAME(id) || id==SHOW_DECIDE; }
bool show_prefs_valid(const show_prefs_t *p) {
    for (int i=0;i<4;++i) if (p->keys[i]>=SHOW_CHOICES) return false;
    // An unattended screen must never take over the keys.
    return p->schema==1 && p->idle<SHOW_CHOICES && !show_takes_keys(p->idle) && p->button<SHOW_CHOICES &&
        p->minutes>=1 && p->minutes<=120 && p->seconds>=2 && p->seconds<=120;
}
void show_control_play(show_control_t *c, unsigned id, unsigned seconds, unsigned origin, uint32_t now) {
    if (id>=SHOW_COUNT) return;
    c->until=now+seconds*1000; c->timed=seconds!=0;
    if (id && id==c->playing && origin==SHOW_BY_KEY && c->origin==SHOW_BY_KEY) return; // Pressing again plays longer.
    c->playing=id; c->origin=origin; c->touched=now; c->chord=0; c->day=0; c->next=0;
    ++c->serial;
    if (!id) { c->quiet=now; c->timed=false; }
}
static void play_day(show_control_t *c, unsigned day, unsigned id, uint32_t ms, uint32_t now) {
    show_control_play(c,id,0,SHOW_BY_DAY,now);
    c->until=now+ms; c->timed=true; c->day=1+day;
}
void show_control_day(show_control_t *c, const show_days_t *days, unsigned day, show_find_t media, uint32_t now) {
    show_media_t own;
    if (day>=DAY_COUNT || !days->show[day]) return;
    const bool mine=(days->mine>>day&1) && media && media(SHOW_FILES+day,&own);
    const uint32_t ms=mine?show_day_clip_ms(days,&own):show_day_seconds(days,day)*1000u;
    if (mine && day==DAY_COUNTDOWN) { // The last five seconds are always counted. The clip takes the place of the fireworks.
        play_day(c,day,days->show[day],5000,now);
        c->next=SHOW_MEDIA+SHOW_FILES+day; c->next_ms=ms;
    } else play_day(c,day,mine?SHOW_MEDIA+SHOW_FILES+day:days->show[day],ms,now);
}
void show_control_days(show_control_t *c, uint32_t *done, const show_days_t *days, show_find_t media, uint32_t local, bool quiet, uint32_t now) {
    if (!quiet || (c->playing && c->origin!=SHOW_BY_IDLE)) return; // It follows as soon as this ends, within the same hour.
    const unsigned day=show_days_due(done,days,local);
    if (day<DAY_COUNT) show_control_day(c,days,day,media,now);
}
uint8_t show_control_tick(show_control_t *c, const show_prefs_t *p, const show_input_t *in) {
    const uint32_t now=in->now;
    #define STOP() show_control_play(c,SHOW_STOP,0,SHOW_BY_WEB,now)
    // The keyboard must never lose its shortcuts to a screen that is gone.
    if (c->playing && !in->online) STOP();
    if (c->playing && c->timed && (int32_t)(now-c->until)>=0) {
        if (c->next) play_day(c,c->day-1,c->next,c->next_ms,now);
        else STOP();
    }
    if (in->pressed) c->quiet=now;
    if (show_takes_keys(c->playing)) {
        if (in->pressed) c->touched=now;
        if ((in->down&9)!=9) c->chord=0;
        else if (!c->chord) c->chord=now?now:1;
        else if (now-c->chord>=SHOW_QUIT_MS) STOP();
        if (c->playing && now-c->touched>SHOW_GAME_IDLE_MS) STOP();
        c->blocked|=in->down;
    } else if (in->pressed) {
        if (c->playing && (c->origin==SHOW_BY_IDLE || c->origin==SHOW_BY_DAY)) STOP();
        for (int i=0;i<4 && in->online;++i) if ((in->pressed>>i&1) && p->keys[i]) {
            // This key now opens a game, so its shortcut is not sent.
            show_control_play(c,p->keys[i],show_takes_keys(p->keys[i])?0:p->seconds,SHOW_BY_KEY,now);
            if (show_takes_keys(p->keys[i])) { c->blocked|=in->down; break; }
        }
    }
    // SW2: a short press plays or stops. Holding it still changes the profile.
    if (!in->button) {
        if (c->held && c->ready && now-c->held>=30 && now-c->held<700) {
            if (c->playing) STOP();
            else if (p->button && in->online) show_control_play(c,p->button,0,SHOW_BY_BUTTON,now);
        }
        c->held=0; c->ready=now>=2000; // Ignore the button until it was released after startup.
    } else if (!c->held) c->held=now?now:1;
    if (!c->playing && in->online && p->idle && now-c->quiet>=p->minutes*60000u) show_control_play(c,p->idle,0,SHOW_BY_IDLE,now);
    #undef STOP
    c->blocked&=in->down; // A key held while a game ends stays silent until it is released.
    return in->down&~c->blocked;
}
