#include "../firmware/keyboard/main/panel_usage.h"
#include "../firmware/keyboard/main/usage_json.h"
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
enum { MOST=12000 };
static char output[MOST][64];
static int count;
static void capture(const char *fmt,...) {
    char line[112];
    va_list a;
    va_start(a,fmt);
    const int n=vsnprintf(line,sizeof line,fmt,a);
    va_end(a);
    assert(count<MOST && n>0 && n<64);
    unsigned x,y,w,h;
    if (sscanf(line,"fill %u,%u,%u,%u",&x,&y,&w,&h)==4 && !(w && h && x+w<=480 && y+h<=272)) { puts(line); abort(); }
    strcpy(output[count++],line);
}
static usage_drawn_t drawn;
static int again(const usage_view_t *v) { count=0; usage_draw(capture,v,&drawn); return count; }
static int fresh(const usage_view_t *v) { memset(&drawn,0,sizeof drawn); return again(v); }

static void busy(usage_card_t *c, unsigned n) {
    static const char *const totals[]={"0","268M","1.9B","999.0T"};
    c->days=(USAGE_WEEKS-1)*7+1+n%7; c->yesterday=n%8==1;
    for (unsigned i=0;i<USAGE_TOTALS;++i) strcpy(c->total[i],totals[(n/4+i)%4]);
    for (unsigned i=0;i<c->days;++i) c->level[i]=(i*i+n)%5;
}
static void make(usage_t *u, unsigned n) {
    static const uint32_t left[]={0,30,59,60,3599,3600,4560,86399,86400,579600,31*86400};
    static const char *const names[]={"Claude 1","Codex","A","WWWWWWWWWWWW"};
    memset(u,0,sizeof *u);
    snprintf(u->at,sizeof u->at,"%02u:%02u",n%24,n*7%60);
    u->cards=1+n%3;
    for (unsigned c=0;c<u->cards;++c) {
        usage_card_t *k=&u->card[c];
        strcpy(k->name,names[(n/3+c)%4]);
        k->ok=(n+c)%7!=0;
        for (unsigned i=0;i<2;++i)
            if ((n+c+i)%4) k->window[i]=(usage_window_t){.on=true,.timed=(n+i)%6!=0,.used=(n*13+i*37+c*50)%101,.left=(n+i)%6?left[(n+i*3+c)%11]:0};
    }
    if (n%4==1) { u->cards=1; busy(&u->card[0],n); } // One account with daily numbers.
    if (n%4==2) { // Both, as usage-feed.py sends them.
        u->cards=2; strcpy(u->card[0].name,"Claude"); strcpy(u->card[1].name,"Codex");
        busy(&u->card[0],n); busy(&u->card[1],n+3);
    }
}
static void dump(void) {
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    static usage_t u;
    for (unsigned n=0;n<200;++n) {
        make(&u,n);
        const usage_view_t v={.data=n%50==49?NULL:&u,.age=n%4==3?900:n*4%900,.dim=10+n%91,.theme=n%5,.page=n%3};
        fresh(&v);
        printf("{\"usage\":{\"page\":%u,\"age\":%u,\"dim\":%u,\"theme\":%u,\"data\":",v.page,v.age,v.dim,v.theme);
        if (!v.data) printf("null");
        else {
            printf("{\"at\":\"%s\",\"cards\":[",u.at);
            for (unsigned c=0;c<u.cards;++c) {
                const usage_card_t *k=&u.card[c];
                printf("%s{\"name\":\"%s\",\"ok\":%s,\"windows\":[",c?",":"",k->name,k->ok?"true":"false");
                for (unsigned i=0,some=0;i<2;++i) if (k->window[i].on) {
                    printf("%s{\"kind\":%u,\"used\":%u,\"left\":",some++?",":"",i,k->window[i].used);
                    if (k->window[i].timed) printf("%u}",k->window[i].left); else printf("null}");
                }
                printf("]");
                if (k->days) {
                    printf(",\"activity\":{\"yesterday\":%s,\"totals\":[\"%s\",\"%s\",\"%s\"],\"days\":\"",k->yesterday?"true":"false",k->total[0],k->total[1],k->total[2]);
                    for (unsigned i=0;i<k->days;++i) putchar('0'+k->level[i]);
                    printf("\"}");
                }
                printf("}");
            }
            printf("]");
            printf("}");
        }
        printf("},\"commands\":[");
        for (int i=0;i<count;++i) printf("%s\"%s\"",i?",":"",output[i]);
        puts("]}");
    }
}
static bool parse(const char *text, usage_t *u) {
    cJSON *json=cJSON_Parse(text);
    const bool ok=usage_parse(json,u);
    cJSON_Delete(json);
    return ok;
}
// Reads one body from a file, as r4/tools/test-usage-feed.py wrote it.
static int check(const char *path) {
    static char text[4096];
    static usage_t u;
    FILE *f=fopen(path,"rb");
    if (!f) return 2;
    text[fread(text,1,sizeof text-1,f)]=0;
    fclose(f);
    if (!parse(text,&u)) return 1;
    const usage_view_t v={.data=&u,.dim=100};
    return fresh(&v)>200?0:3;
}
#define CARD(windows) "{\"name\":\"Claude\",\"ok\":true,\"windows\":[" windows "]}"
#define WINDOW(kind,used,left) "{\"kind\":" kind ",\"used\":" used ",\"left\":" left "}"
#define BODY(cards) "{\"at\":\"16:52\",\"cards\":[" cards "]}"
int main(int argc, char **argv) {
    if (argc>1 && !strcmp(argv[1],"--dump")) { dump(); return 0; }
    if (argc>2) return check(argv[2]);
    static usage_t u;
    // Only what has changed is sent.
    make(&u,8);
    for (unsigned c=0;c<3;++c) u.card[c]=(usage_card_t){.name="Claude 1",.ok=true,.window={{true,true,54,4560},{true,true,56,183600}}};
    usage_view_t v={.data=&u,.dim=100,.volume=60,.brightness=179,.mic_gain=2};
    const int all=fresh(&v);
    assert(all>1000 && !strcmp(output[0],"dim=100") && !again(&v));
    v.age=59; assert(!again(&v)); // Whole hours and days are left, so a minute changes nothing.
    v.age=USAGE_LATE-1; again(&v); v.age=USAGE_LATE; assert(again(&v)>10 && count<900 && !again(&v)); v.age=0; again(&v); // Three names with their dots.
    v.hint=1; assert(again(&v)>10 && count<600);
    v.volume=70; assert(again(&v)>10); v.hint=0; assert(again(&v)>0 && count<30 && !again(&v));
    v.age=USAGE_STALE; assert(again(&v)>1000 && !again(&v)); // A grey page and a note.
    v.age=0; again(&v); u.card[1].window[1].used=86; assert(again(&v)>20 && count<600 && !again(&v));
    v.dim=50; assert(again(&v)>1000 && !strcmp(output[0],"dim=50")); v.theme=1; assert(again(&v)>1000);
    v.data=NULL; assert(again(&v)>100 && !again(&v)); v.data=&u; assert(again(&v)>1000);
    // The page about one account.
    static usage_t one;
    make(&one,1);
    strcpy(one.card[0].name,"Codex"); one.card[0].ok=true; one.card[0].window[0]=(usage_window_t){0}; one.card[0].window[1]=(usage_window_t){true,true,2,579600};
    v.data=&one;
    const int single=again(&v); assert(single>1500 && !strcmp(output[0],"dim=50") && !again(&v));
    v.age=60; assert(!again(&v)); v.age=USAGE_LATE; assert(again(&v)>10 && count<350 && !again(&v)); v.age=0; again(&v);
    assert(usage_width(&usage_name,"Claude 1")<=85); // Whole, with its dot.
    one.card[0].level[one.card[0].days-1]=(one.card[0].level[one.card[0].days-1]+1)%5; assert(again(&v)>0 && count<=250 && !again(&v)); // One week.
    strcpy(one.card[0].total[0],"5.5M"); assert(again(&v)>5 && count<600 && !again(&v));
    v.hint=2; assert(again(&v)>10 && count<600); v.hint=0; assert(again(&v)>10 && !again(&v));
    strcpy(one.card[0].name,"Claude"); assert(again(&v)>1500 && !again(&v)); // It has its own colours.
    strcpy(one.card[0].name,"Codex"); v.age=USAGE_STALE; assert(again(&v)>1500 && !again(&v)); v.age=0; again(&v);
    one.card[0].window[0]=(usage_window_t){true,true,5,600}; assert(again(&v)>1500 && !strcmp(output[0],"dim=50")); // Two limits now.
    assert(usage_width(&usage_big,"999.9T")<=140-2*14);
    // Both accounts are on the keyboard, and the layout chooses. A missing one is replaced by the other.
    static usage_t two; make(&two,2); v.data=&two; v.age=0;
    v.page=USAGE_CODEX; assert(usage_one(&v)==&two.card[1]); v.page=USAGE_ONLY_CLAUDE; assert(usage_one(&v)==&two.card[0]);
    fresh(&v); v.page=USAGE_CODEX; assert(again(&v)>1500 && !again(&v)); v.page=USAGE_BOTH; assert(!usage_one(&v) && again(&v)>1000 && !again(&v));
    two.card[0].days=0; v.page=USAGE_ONLY_CLAUDE; assert(!usage_one(&v)); // It could not be read: the page with all accounts says so.
    two.cards=1; busy(&two.card[0],3); v.page=USAGE_CODEX; assert(usage_one(&v)==&two.card[0]); v.page=USAGE_BOTH; assert(usage_one(&v)==&two.card[0]);
    v.page=USAGE_CODEX;
    // The texts inside a limit never touch.
    static const char *const waits[]={"4小時","59分","23小時","31天","已重置"};
    for (unsigned i=0;i<5;++i) assert(13+usage_width(&usage_small,"5小時")+6+usage_width(&usage_mid,"100%")+3+usage_width(&usage_small,waits[i])+13<=151);
    for (unsigned i=0;i<5;++i) if (i!=2) assert(10+usage_width(&usage_small,"5小時剩")+6+usage_width(&usage_mid,"100%")+2+usage_width(&usage_small,waits[i])+10<=156);
    // What is left: 2 % used is nearly a full bar, and all used is an empty one.
    memset(&one.card[0].window[0],0,sizeof one.card[0].window[0]); one.card[0].window[1].used=0; v.data=&one; fresh(&v);
    const int full=count; one.card[0].window[1].used=100; fresh(&v); assert(count<full);
    // Every text on the page has all its letters.
    static const char *const texts[]={"5小時","每週","讀不到用量","1天1小時","1分","已重置","等待電腦傳送用量資料","請在電腦執行 usage-feed","昨天","今天","30天","每週剩餘","6天後重置","麥克風增益 1","音量 1%","燈光 1%"};
    for (unsigned i=0;i<sizeof texts/sizeof *texts;++i) for (const char *t=texts[i];*t;) assert(usage_glyph(&usage_small,&t));
    char left[40]; usage_left(left,4560,false); assert(!strcmp(left,"1小時16分")); usage_left(left,4560,true); assert(!strcmp(left,"1小時"));
    usage_left(left,5,false); assert(!strcmp(left,"1分")); usage_left(left,0,true); assert(!strcmp(left,"已重置"));

    assert(parse(BODY(CARD(WINDOW("1","54","4560") "," WINDOW("0","3","null"))),&u) && u.cards==1 && !strcmp(u.at,"16:52"));
    assert(u.card[0].ok && u.card[0].window[1].left==4560 && u.card[0].window[1].timed && u.card[0].window[0].on && !u.card[0].window[0].timed);
#define DAYS25 "0123401234012340123401234"
#define DAYS175 DAYS25 DAYS25 DAYS25 DAYS25 DAYS25 DAYS25 DAYS25
#define ONE(totals,days) "{\"name\":\"Codex\",\"ok\":true,\"windows\":[],\"activity\":{\"yesterday\":true,\"totals\":" totals ",\"days\":\"" days "\"}}"
#define TOTALS "[\"1M\",\"2M\",\"3M\"]"
    assert(parse(BODY(CARD("") "," ONE(TOTALS,DAYS175 "4")),&u) && u.cards==2 && !u.card[0].days && u.card[1].days==176 && u.card[1].level[175]==4 && u.card[1].yesterday && !strcmp(u.card[1].total[2],"3M"));
    assert(parse(BODY(ONE(TOTALS,DAYS175 "0123401")),&u) && u.card[0].days==182);
    static const char *const bad[]={BODY(ONE(TOTALS,DAYS175)),BODY(ONE(TOTALS,DAYS175 "01234012")),BODY(ONE(TOTALS,DAYS175 "5")),
        BODY(ONE("[\"1M\"]",DAYS175 "1")),BODY(ONE("[\"1M\",\"2M\",\"1234567\"]",DAYS175 "1")),
        "{\"at\":\"16:52\",\"cards\":[" CARD("") "],\"activity\":null}",BODY("{\"name\":\"A\",\"ok\":true,\"windows\":[],\"activity\":null}"),"[]","{}","null",BODY(""),BODY(CARD("") "," CARD("") "," CARD("") "," CARD("")),BODY("{\"name\":\"Claude\"}"),
        BODY("{\"name\":\"1234567890123\",\"ok\":true,\"windows\":[]}"),BODY("{\"name\":\"\\u4e2d\",\"ok\":true,\"windows\":[]}"),
        BODY("{\"name\":\"A\",\"ok\":1,\"windows\":[]}"),BODY(CARD(WINDOW("2","5","1"))),BODY(CARD(WINDOW("0","101","1"))),
        BODY(CARD(WINDOW("0","5.5","1"))),BODY(CARD(WINDOW("0","5","-1"))),BODY(CARD(WINDOW("0","5","\"1\""))),
        BODY(CARD(WINDOW("0","5","1") "," WINDOW("0","5","1"))),"{\"at\":\"123456\",\"cards\":[" CARD("") "]}"};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;++i) if (parse(bad[i],&u)) { printf("accepted: %s\n",bad[i]); return 1; }
    printf("PASS: usage page, partial updates (%d commands for three accounts, %d for one) and strict data checks\n",all,single);
    return 0;
}
