"""Exercise the production Flash record code against an in-memory Flash page."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/settings_store.c').read_text().replace('#include "ch32v00x_conf.h"','').replace('0x08003FC0u','((uintptr_t)flash_page)')
stub=r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
static uint16_t flash_page[32];
typedef int FLASH_Status;
#define FLASH_COMPLETE 0
#define FLASH_FLAG_BSY 1
#define FLASH_FLAG_EOP 2
#define FLASH_FLAG_WRPRTERR 4
#define FLASH_Unlock() ((void)0)
#define FLASH_Lock() ((void)0)
#define FLASH_ClearFlag(x) ((void)0)
static int fail_write;
static FLASH_Status FLASH_ErasePage(uint32_t address) {
 assert(address==(uintptr_t)flash_page);memset(flash_page,0xff,sizeof(flash_page));return 0;
}
static FLASH_Status FLASH_ProgramHalfWord(uint32_t address,uint16_t value) {
 if(fail_write)return 1;
 assert(address>=(uintptr_t)flash_page && address<(uintptr_t)flash_page+64);
 *(uint16_t *)(uintptr_t)address=value;return 0;
}
static FLASH_Status FLASH_WaitForLastOperation(uint32_t timeout) {(void)timeout;return 0;}
'''
tests=r'''
int main(void) {
 PersistedSettings s;memset(flash_page,0xff,sizeof(flash_page));settings_store_load(&s);
 assert(s.target_time_sec==210 && s.auto_reverse_enabled==0 && s.auto_reverse_interval_sec==30);
 SettingsFlashRecord *r=(SettingsFlashRecord *)flash_page;
 r->magic=SETTINGS_MAGIC;r->version=1;r->target_time_sec=125;r->speed_percent=80;
 r->checksum=settings_record_checksum(r);settings_store_load(&s);
 assert(s.target_time_sec==125 && s.speed_percent==80 && !s.auto_reverse_enabled && s.auto_reverse_interval_sec==30);
 s.auto_reverse_enabled=1;s.auto_reverse_interval_sec=300;assert(settings_store_save(&s));
 memset(&s,0,sizeof(s));settings_store_load(&s);
 assert(s.target_time_sec==125 && s.speed_percent==80 && s.auto_reverse_enabled && s.auto_reverse_interval_sec==300);
 s.auto_reverse_interval_sec=5;assert(settings_store_save(&s));settings_store_load(&s);assert(s.auto_reverse_interval_sec==5);
 s.auto_reverse_interval_sec=6;assert(!settings_store_save(&s));
 s.auto_reverse_interval_sec=0;assert(!settings_store_save(&s));
 s.auto_reverse_interval_sec=305;assert(!settings_store_save(&s));
 s.auto_reverse_interval_sec=30;s.auto_reverse_enabled=2;assert(!settings_store_save(&s));
 r->checksum^=1;settings_store_load(&s);assert(!s.auto_reverse_enabled && s.target_time_sec==210);
 fail_write=1;assert(!settings_store_save(&s));settings_store_load(&s);assert(!s.auto_reverse_enabled);
 puts("PASS: erased defaults, V1 migration, V2 round-trip, bounds, corruption, write failure");
}
'''
with tempfile.TemporaryDirectory(prefix='settings-test-') as tmp:
 p=Path(tmp);(p/'test.c').write_text(stub+s+tests)
 subprocess.run(['gcc','-no-pie','-g','-fsanitize=address,undefined','-I'+str(root/'src'),str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
