// Runs the real recorder worker against a simulated card, clock and queues.
#include "../firmware/keyboard/main/recorder.c"
#include <assert.h>
#include <setjmp.h>
static jmp_buf finished;
static int64_t now;
static int64_t steps_left;
static int queued_command=-1, unmounts, checks;
static unsigned attempts, fail_mounts, miss_checks;
static bool mounted, present=true, sound_busy;
static int queue_marker, command_marker, mutex_marker, held;
void *xSemaphoreCreateMutex(void) { return &mutex_marker; }
int xSemaphoreTake(void *m, unsigned wait) { (void)wait; assert(m && !held); held=1; return pdTRUE; }
int xSemaphoreGive(void *m) { assert(m && held); held=0; return pdTRUE; }
void *xQueueCreate(unsigned count, unsigned size) { (void)count; return size==1?(void*)&command_marker:(void*)&queue_marker; }
int xQueueSend(void *q, const void *item, unsigned wait) { (void)wait; if (q==&command_marker) queued_command=*(const uint8_t*)item; return pdTRUE; }
int xQueueReceive(void *q, void *item, unsigned wait) {
    if (q==&command_marker) {
        if (queued_command<0) return pdFALSE;
        *(uint8_t*)item=(uint8_t)queued_command; queued_command=-1; return pdTRUE;
    }
    now+=(int64_t)wait*1000;
    if (steps_left--<=0) longjmp(finished,1);
    return pdFALSE;
}
unsigned uxQueueMessagesWaiting(void *q) { (void)q; return 0; }
int xQueueReset(void *q) { (void)q; return pdTRUE; }
int xTaskCreatePinnedToCore(void (*f)(void*), const char *n, unsigned s, void *a, int p, void *h, int c) { (void)f;(void)n;(void)s;(void)a;(void)p;(void)h;(void)c; return pdPASS; }
void vTaskDelay(unsigned ticks) { assert(!held); now+=(int64_t)ticks*1000; }
int64_t esp_timer_get_time(void) { return now; }
void *heap_caps_malloc(size_t n, unsigned caps) { (void)caps; return malloc(n); }
esp_err_t pcb2_sd_mount(void) {
    assert(!mounted && !held); ++attempts;
    if (!present || fail_mounts) { if (fail_mounts) --fail_mounts; return ESP_FAIL; }
    mounted=true; return ESP_OK;
}
esp_err_t pcb2_sd_unmount(void) { if (mounted) ++unmounts; mounted=false; return ESP_OK; }
bool pcb2_sd_is_mounted(void) { return mounted; }
bool pcb2_sd_responding(void) { ++checks; if (miss_checks) { --miss_checks; return false; } return mounted && present; }
bool key_sound_busy(void) { return sound_busy; }
esp_err_t flash_store_init(void) { return ESP_OK; }
esp_err_t flash_store_save(const int16_t *s, uint32_t n) { (void)s;(void)n; return ESP_OK; }
esp_err_t flash_store_read(size_t o, void *b, size_t c, size_t *n) { (void)o;(void)b;(void)c; *n=0; return ESP_OK; }
size_t flash_store_length(void) { return 0; }
void logic_wav_header(uint8_t *h, uint32_t n) { (void)n; memset(h,0,44); }
DIR *kn_opendir(const char *path) { (void)path; assert(mounted); return NULL; }
struct dirent *kn_readdir(DIR *d) { (void)d; return NULL; }
int kn_closedir(DIR *d) { (void)d; return 0; }

// The worker never returns, so the packet queue ends it once the simulated time is over.
static void run_from_boot(unsigned seconds) { steps_left=seconds*100; if (!setjmp(finished)) worker(NULL); }
static recorder_status_t look(void) { recorder_status_t s; recorder_snapshot(&s); return s; }
static void idle_checks(unsigned count) { while (count--) { now+=CARD_CHECK_US; check_card(); } }
int main(void) {
    assert(recorder_start_worker()==ESP_OK);
    // Present at startup: found without any request, even when the first two tries fail.
    fail_mounts=2; run_from_boot(20);
    recorder_status_t s=look();
    assert(s.sd_ready && !s.mounting && s.flash_ready && attempts==3 && unmounts==0 && checks>=5);
    // A single missed reply does not disturb the card.
    attempts=0; miss_checks=1; idle_checks(4); s=look();
    assert(s.sd_ready && !attempts && !unmounts);
    // Removed while ready: reported missing, then usable again on request without a reboot.
    attempts=0; unmounts=0; present=false; idle_checks(4); s=look();
    assert(!s.sd_ready && !s.mounting && unmounts==1 && attempts==MOUNT_TRIES);
    idle_checks(3); assert(attempts==MOUNT_TRIES); // No endless retry loop.
    present=true; assert(recorder_retry_mount()==ESP_OK && look().mounting);
    assert(recorder_retry_mount()==ESP_ERR_INVALID_STATE);
    uint8_t command; assert(xQueueReceive(commands,&command,0) && command==CMD_MOUNT); mount_card();
    assert(look().sd_ready && !look().mounting);
    // Swapped quickly: the new card needs initialization and is mounted automatically.
    attempts=0; miss_checks=2; idle_checks(2); assert(look().sd_ready && attempts==1);
    // Never interfere with a recording, a download or a sound upload.
    checks=0; attempts=0; present=false;
    writer_open=true; idle_checks(4); writer_open=false;
    status.downloading=true; idle_checks(4); status.downloading=false;
    sound_busy=true; idle_checks(4); assert(!checks && !attempts && look().sd_ready);
    assert(!claim_lost_card() && look().sd_ready && !look().mounting); sound_busy=false;
    status.state=REC_ACTIVE; assert(!claim_lost_card()); status.state=REC_IDLE;
    // No card at startup: other recording targets still work and the socket stays optional.
    memset(&status,0,sizeof status); mounted=false; attempts=0; present=false; run_from_boot(20); s=look();
    assert(!s.sd_ready && !s.mounting && s.flash_ready && attempts==MOUNT_TRIES && s.state==REC_IDLE);
    assert(recorder_begin(REC_SD,NULL)==ESP_ERR_INVALID_STATE);
    assert(recorder_begin(REC_BROWSER,"0123456789abcdef")==ESP_OK);
    puts("PASS: SD found at startup, retries, removal, reinsertion, swap, no card, and no interference while busy");
    return 0;
}
