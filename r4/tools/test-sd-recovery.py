"""Compile the real recorder.c against host stubs and a simulated SD card."""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

R4=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',default=shutil.which('cc') or shutil.which('gcc') or str(R4.parent/'.tools/tcc/tcc/tcc.exe'))
args=parser.parse_args()
STUBS={
'esp_err.h':'typedef int esp_err_t;\nenum { ESP_OK, ESP_FAIL=-1, ESP_ERR_NO_MEM=0x101, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_SIZE, ESP_ERR_NOT_FOUND, ESP_ERR_NOT_SUPPORTED, ESP_ERR_TIMEOUT };\n',
'esp_timer.h':'#include <stdint.h>\nint64_t esp_timer_get_time(void);\n',
'esp_heap_caps.h':'#include <stddef.h>\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\nvoid *heap_caps_malloc(size_t,unsigned);\n',
'sdkconfig.h':'#define CONFIG_PCB2_RECORD_SECONDS 600\n',
'pcb2_board.h':'#include <stdbool.h>\n#include "esp_err.h"\nesp_err_t pcb2_sd_mount(void);\nesp_err_t pcb2_sd_unmount(void);\nbool pcb2_sd_is_mounted(void);\nbool pcb2_sd_responding(void);\n',
'dirent.h':'struct dirent { char d_name[64]; };\ntypedef struct kn_dir DIR;\nDIR *kn_opendir(const char *);\nstruct dirent *kn_readdir(DIR *);\nint kn_closedir(DIR *);\n#define opendir kn_opendir\n#define readdir kn_readdir\n#define closedir kn_closedir\n',
'freertos/FreeRTOS.h':'#define pdTRUE 1\n#define pdFALSE 0\n#define pdPASS 1\n#define portMAX_DELAY 0xffffffffu\n#define pdMS_TO_TICKS(n) (n)\n',
'freertos/task.h':'void vTaskDelay(unsigned);\nint xTaskCreatePinnedToCore(void (*)(void*),const char*,unsigned,void*,int,void*,int);\n',
'freertos/queue.h':'typedef void *QueueHandle_t;\nvoid *xQueueCreate(unsigned,unsigned);\nint xQueueSend(void*,const void*,unsigned);\nint xQueueReceive(void*,void*,unsigned);\nunsigned uxQueueMessagesWaiting(void*);\nint xQueueReset(void*);\n',
'freertos/semphr.h':'typedef void *SemaphoreHandle_t;\nvoid *xSemaphoreCreateMutex(void);\nint xSemaphoreTake(void*,unsigned);\nint xSemaphoreGive(void*);\n'}
windows=Path(args.compiler).name.lower().startswith('tcc')
if windows:
    STUBS['unistd.h']='#include <io.h>\n#define fsync _commit\n'
with tempfile.TemporaryDirectory(prefix='kn-sd-') as folder:
    folder=Path(folder);(folder/'freertos').mkdir()
    for name,text in STUBS.items():
        guard='KN_STUB_'+''.join(c if c.isalnum() else '_' for c in name)
        (folder/name).write_text(f'#ifndef {guard}\n#define {guard}\n{text}#endif\n')
    binary=folder/'test.exe'
    subprocess.run([args.compiler,'-I'+str(folder),'-I'+str(R4/'firmware/keyboard/main'),str(R4/'tools/test-sd-recovery.c'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
