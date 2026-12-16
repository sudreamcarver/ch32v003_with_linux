"""Host state-machine regression tests; motor outputs and wall clock are mocked."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=r'''
#include <assert.h>
#include <stdio.h>
#include "app.h"
#include "motor.h"
#include "settings_store.h"
static uint32_t now;
static MotorCommand command;
static PersistedSettings saved;
static unsigned saves;
uint32_t timebase_ticks(void) {return now;}
void buzzer_on(void) {}
void buzzer_off(void) {}
void motor_apply_command(MotorCommand cmd,uint8_t speed) {(void)speed;command=cmd;}
void settings_store_load(PersistedSettings *s) {*s=(PersistedSettings){210,70,0,30};}
uint8_t settings_store_save(const PersistedSettings *s) {saved=*s;saves++;return 1;}
static void ticks(AppState *a,unsigned n) {while(n--){now+=10;app_tick_10ms(a);}}
static void start(AppState *a) {
 app_init(a);a->page=PAGE_HOME;a->auto_reverse_enabled=1;a->auto_reverse_interval_sec=5;
 app_handle_event(a,KEY_EVENT_CLICK);assert(command==MOTOR_CMD_RUN_FWD);
}
int main(void) {
 AppState a;
 start(&a);ticks(&a,499);assert(command==MOTOR_CMD_RUN_FWD);
 ticks(&a,1);assert(command==MOTOR_CMD_STOP && a.reverse_coast_ms==300);
 ticks(&a,29);assert(command==MOTOR_CMD_STOP);ticks(&a,1);
 assert(command==MOTOR_CMD_RUN_REV && a.motor_direction==1);
 ticks(&a,500);assert(command==MOTOR_CMD_STOP);ticks(&a,30);
 assert(command==MOTOR_CMD_RUN_FWD);
 start(&a);ticks(&a,200);app_handle_event(&a,KEY_EVENT_CLICK);
 uint16_t left=a.remaining_time_sec;ticks(&a,900);
 assert(a.reverse_elapsed_ticks==200 && a.remaining_time_sec==left);
 app_handle_event(&a,KEY_EVENT_CLICK);ticks(&a,299);assert(command==MOTOR_CMD_RUN_FWD);
 ticks(&a,1);assert(command==MOTOR_CMD_STOP);
 ticks(&a,10);app_handle_event(&a,KEY_EVENT_CLICK);ticks(&a,900);
 assert(a.reverse_coast_ms==200 && command==MOTOR_CMD_STOP);
 app_handle_event(&a,KEY_EVENT_CLICK);ticks(&a,19);assert(command==MOTOR_CMD_STOP);
 ticks(&a,1);assert(command==MOTOR_CMD_RUN_REV);
 start(&a);ticks(&a,500);
 for(unsigned i=0;i<100;i++) app_tick_10ms(&a); /* historical ticks, no wall time */
 assert(command==MOTOR_CMD_STOP && a.reverse_coast_ms==300);
 ticks(&a,30);assert(command==MOTOR_CMD_RUN_REV);
 start(&a);a.remaining_time_sec=5;ticks(&a,500);
 assert(a.process==PROCESS_COMPLETE && command==MOTOR_CMD_STOP && a.motor_direction==0);
 start(&a);ticks(&a,500);a.remaining_time_sec=1;a.process_subticks=99;
 ticks(&a,1);assert(a.process==PROCESS_COMPLETE && command==MOTOR_CMD_STOP);
 start(&a);ticks(&a,500);app_handle_event(&a,KEY_EVENT_LONG_PRESS);
 assert(a.reverse_coast_ms==0 && a.reverse_elapsed_ticks==0);
 app_handle_event(&a,KEY_EVENT_CLICK);ticks(&a,499);assert(command==MOTOR_CMD_RUN_FWD);
 start(&a);a.auto_reverse_enabled=0;ticks(&a,1500);assert(command==MOTOR_CMD_RUN_FWD);
 app_handle_event(&a,KEY_EVENT_LONG_PRESS);app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);
 a.auto_reverse_enabled=1;app_handle_event(&a,KEY_EVENT_CLICK);ticks(&a,1500);
 assert(a.page==PAGE_MANUAL_JOG && command==MOTOR_CMD_RUN_FWD);
 app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);assert(command==MOTOR_CMD_RUN_REV);
 start(&a);now=0xfffffff0u;ticks(&a,500);ticks(&a,30);assert(command==MOTOR_CMD_RUN_REV);
 app_init(&a);a.page=PAGE_HOME;app_handle_event(&a,KEY_EVENT_LONG_PRESS);
 for(unsigned i=0;i<8;i++)app_handle_event(&a,KEY_EVENT_ROTATE_CW);
 assert(a.settings_cursor==SETTING_ITEM_DONE);
 app_handle_event(&a,KEY_EVENT_ROTATE_CCW);app_handle_event(&a,KEY_EVENT_CLICK);
 assert(a.page==PAGE_AUTO_REVERSE);
 app_handle_event(&a,KEY_EVENT_CLICK);assert(a.auto_reverse_enabled && saved.auto_reverse_enabled);
 app_handle_event(&a,KEY_EVENT_ROTATE_CW);app_handle_event(&a,KEY_EVENT_CLICK);
 assert(a.page==PAGE_EDIT_REVERSE_INTERVAL);
 for(unsigned i=0;i<70;i++)app_handle_event(&a,KEY_EVENT_ROTATE_CCW);
 assert(a.auto_reverse_interval_sec==5);
 app_handle_event(&a,KEY_EVENT_LONG_PRESS);assert(a.auto_reverse_interval_sec==30);
 app_handle_event(&a,KEY_EVENT_CLICK);
 for(unsigned i=0;i<70;i++)app_handle_event(&a,KEY_EVENT_ROTATE_CW);
 assert(a.auto_reverse_interval_sec==300);
 app_handle_event(&a,KEY_EVENT_CLICK);assert(saved.auto_reverse_interval_sec==300);
 app_handle_event(&a,KEY_EVENT_LONG_PRESS);a.settings_cursor=SETTING_ITEM_TIME;
 app_handle_event(&a,KEY_EVENT_CLICK);app_handle_event(&a,KEY_EVENT_CLICK);
 assert(saved.auto_reverse_enabled==1 && saved.auto_reverse_interval_sec==300);
 puts("PASS: cycles, coast timing/catch-up, pause/resume, completion priority, restart, manual isolation, wrap, menu bounds/save/cancel");
}
'''
with tempfile.TemporaryDirectory(prefix='auto-reverse-test-') as tmp:
 p=Path(tmp);(p/'test.c').write_text(source)
 subprocess.run(['gcc','-g','-fsanitize=address,undefined','-I'+str(root/'src'),str(p/'test.c'),str(root/'src/app.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
