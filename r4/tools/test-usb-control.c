// The USB command worker on a simulated full-speed link: whole commands, damaged input and waiting time.
#include "../firmware/keyboard/main/usb_control.c"
#define BLOCKS 64
#define CHECK(x) do { if (!(x)) { printf("line %d: %s (step %d)\n",__LINE__,#x,step); exit(1); } } while (0)
static int step=-1, expected, answered, blocks, ended;
static int64_t now, sent_at, arrives, block_time, slowest, file_at;
static bool connected=true, silent; // silent: the wake-up call is lost.
static unsigned notified;
static tusb_cdcacm_callback_t wake;
static uint8_t wire[8192], fifo[2048];
static size_t wire_at, wire_end, held, gap_every;
static int64_t gap;
static char answer[4096], block[1400];
static size_t answer_used;
static void next(void);

// Up to 64 bytes arrive every 60 us while the 2 KB buffer has room, as on the real bus.
static void run(int64_t until) {
    while (wire_at<wire_end && arrives<=until) {
        size_t n=wire_end-wire_at; if (n>64) n=64;
        if (gap_every && n>gap_every) n=gap_every;
        if (held+n>sizeof(fifo)) break;
        if (arrives>now) now=arrives;
        memcpy(fifo+held,wire+wire_at,n); held+=n; wire_at+=n; arrives=now+60+gap;
        if (wake && !silent) { cdcacm_event_t event={.type=CDC_EVENT_RX}; wake(0,&event); }
    }
    if (now<until) now=until;
}
static void put(const void *data,size_t n) {
    if (wire_at==wire_end) { wire_at=wire_end=0; arrives=now+60; }
    CHECK(wire_end+n<=sizeof(wire)); memcpy(wire+wire_end,data,n); wire_end+=n; sent_at=now;
}
static void say(const char *text) { put(text,strlen(text)); }
int64_t esp_timer_get_time(void) { return now; }
void vTaskDelay(unsigned ms) { run(now+ms*1000); if (!held && wire_at==wire_end) next(); }
void xTaskNotifyGive(TaskHandle_t task) { CHECK(task); ++notified; }
unsigned ulTaskNotifyTake(int clear,unsigned ms) {
    CHECK(clear);
    if (!held && wire_at==wire_end && !notified) next();
    const int64_t end=now+ms*1000;
    while (!notified && now<end) run(wire_at<wire_end && arrives>now && arrives<end?arrives:end);
    unsigned count=notified; notified=0; return count;
}
int xTaskCreatePinnedToCore(void (*entry)(void*),const char *name,unsigned stack,void *arg,int level,TaskHandle_t *task,int core) {
    (void)entry; (void)name; (void)stack; (void)arg; (void)level; (void)core; if (task) *task=(void*)1; return pdPASS;
}
bool tud_cdc_n_connected(int itf) { (void)itf; return connected; }
esp_err_t tinyusb_cdcacm_register_callback(int itf,int type,tusb_cdcacm_callback_t callback) { (void)itf; CHECK(type==CDC_EVENT_RX); wake=callback; return ESP_OK; }
esp_err_t tinyusb_cdcacm_read(int itf,uint8_t *out,size_t capacity,size_t *count) {
    (void)itf; run(now+5);
    *count=held<capacity?held:capacity;
    memcpy(out,fifo,*count); held-=*count; memmove(fifo,fifo+*count,held);
    return ESP_OK;
}
unsigned tud_cdc_n_write_available(int itf) { (void)itf; return 8192; }
esp_err_t tinyusb_cdcacm_write_flush(int itf,uint32_t ticks) { (void)itf; (void)ticks; return ESP_OK; }
size_t tinyusb_cdcacm_write_queue(int itf,const uint8_t *data,size_t n) {
    (void)itf;
    for (size_t i=0;i<n;++i) {
        CHECK(answer_used<sizeof(answer)-1); answer[answer_used++]=(char)data[i];
        if (data[i]!='\n') continue;
        answer[answer_used]=0; answer_used=0;
        if (strncmp(answer,"PCB2_RPC ",9)) continue;
        cJSON *json=cJSON_Parse(answer+9);
        CHECK(json && cJSON_GetObjectItem(json,"id")->valueint==expected && cJSON_GetObjectItem(json,"status")->valueint==200);
        cJSON_Delete(json); ++expected; ++answered;
    }
    return n;
}
// What the commands would do on the keyboard.
static cJSON *ok(void) { return cJSON_CreateObject(); }
cJSON *app_state_json(void) { return ok(); }
cJSON *app_screen_json(void) { return ok(); }
cJSON *app_show_json(void) { return ok(); }
cJSON *clock_sync_json(void) { return ok(); }
cJSON *app_sd_files_json(void) { return ok(); }
cJSON *macro_store_get(unsigned key) { (void)key; return ok(); }
cJSON *macro_store_event(void) { return ok(); }
bool macro_json_safe(const char *raw,size_t n) { return !memchr(raw,0,n); }
esp_err_t app_command_execute(const char *path,cJSON *body) {
    CHECK(!strcmp(path,"/api/show/upload/chunk") && cJSON_GetObjectItem(body,"offset")->valueint==blocks*1024);
    CHECK(!strcmp(cJSON_GetObjectItem(body,"data")->valuestring,block)); ++blocks; return ESP_OK;
}
void mic_monitor_read(int16_t *pcm,size_t capacity,mic_monitor_snapshot_t *out) { (void)pcm; (void)capacity; memset(out,0,sizeof(*out)); }
void recorder_snapshot(recorder_status_t *out) { memset(out,0,sizeof(*out)); }
esp_err_t recorder_stream_read(const char *owner,int16_t *out,size_t capacity,size_t *count) { (void)owner; (void)out; (void)capacity; *count=0; return ESP_OK; }
esp_err_t recorder_download_sd_begin(const char *name) { (void)name; return ESP_OK; }
esp_err_t recorder_download_begin(char name[16]) { strcpy(name,"INTERNAL.WAV"); file_at=now; return ESP_OK; }
esp_err_t recorder_download_read(size_t at,void *out,size_t capacity,size_t *count) { (void)at; (void)out; (void)capacity; *count=0; return ESP_OK; }
void recorder_download_end(void) { ++ended; }
uint32_t logic_crc32(uint32_t crc,const void *data,size_t n) { (void)crc; (void)data; return (uint32_t)n; }
const char *esp_err_to_name(esp_err_t err) { (void)err; return "ERROR"; }
int mbedtls_base64_encode(unsigned char *out,size_t capacity,size_t *used,const unsigned char *in,size_t n) { (void)out; (void)capacity; (void)in; (void)n; *used=0; return 0; }

static void ask(void) { char text[80]; sprintf(text,"PCB2? {\"id\":%d,\"path\":\"/api/state\"}\n",expected); say(text); }
static void upload(void) {
    char text[1700]; memset(block,'A'+blocks%26,1368); block[1368]=0;
    sprintf(text,"PCB2? {\"id\":%d,\"path\":\"/api/show/upload/chunk\",\"body\":{\"owner\":\"0123456789abcdef\",\"offset\":%d,\"data\":\"%s\",\"crc32\":4294967295}}\n",expected,blocks*1024,block);
    say(text);
}
// Called whenever the worker is idle and nothing is on its way.
static void next(void) {
    static int before;
    static char junk[1900];
    if (step>=2 && step<2+BLOCKS) { block_time+=now-sent_at; if (now-sent_at>slowest) slowest=now-sent_at; }
    ++step;
    if (step<=1) { CHECK(answered==step); ask(); return; }
    if (step<2+BLOCKS) { CHECK(blocks==step-2); if (step>2) CHECK(answered==step); upload(); return; }
    switch (step-2-BLOCKS) {
    case 0: CHECK(blocks==BLOCKS);
        printf("%d blocks: %.2f ms each on the bus and in the worker, slowest %.2f ms\n",BLOCKS,block_time/1000.0/BLOCKS,slowest/1000.0);
        CHECK(block_time/BLOCKS<3000 && slowest<4000);
        gap_every=7; gap=300; upload(); break; // Small pieces with pauses.
    case 1: CHECK(blocks==BLOCKS+1); gap=9000; gap_every=20; ask(); break; // Longer pauses than one wait.
    case 2: CHECK(answered==expected && blocks==BLOCKS+1); gap=0; gap_every=0;
        before=answered; { int first=expected; ask(); ++expected; ask(); expected=first; } break; // Two commands at once.
    case 3: CHECK(answered==before+2); before=answered; memset(junk,'x',sizeof(junk)); junk[0]='\n'; put(junk,sizeof(junk)); say("\n"); break;
    case 4: CHECK(answered==before); ask(); break; // A command after an overlong line still works.
    case 5: CHECK(answered==++before); put("PCB2? {\"id\":1,\0\"path\":\"/api/state\"}\n",37); break;
    case 6: CHECK(answered==before); say("PCB2? {\"id\":9,"); break; // The cable is pulled in the middle of a command.
    case 7: CHECK(answered==before); connected=false; break;
    case 8: connected=true; ask(); break;
    case 9: CHECK(answered==++before); silent=true; ask(); break; // A lost wake-up costs one short wait only.
    case 10: CHECK(answered==++before && now-sent_at<13000); silent=false;
        { char text[80]; sprintf(text,"PCB2? {\"id\":%d,\"path\":\"/api/file/begin\"}\n",expected); say(text); } break;
    default: // An abandoned download is closed after two seconds, also while other commands keep coming.
        if (!ended) { CHECK(now-file_at<2100000); if (step%3==0) ask(); break; }
        CHECK(ended==1 && now-file_at>2000000 && answered==expected);
        puts("PASS USB commands: speed, pieces, damaged input, unplugging, lost wake-up and abandoned download"); exit(0);
    }
}
int main(void) {
    CHECK(usb_control_start()==ESP_OK);
    worker(NULL);
    return 1;
}
