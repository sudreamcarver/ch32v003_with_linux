"""Exercise direction changes through real app events with mocked outputs."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
source = r'''
#include <assert.h>
#include <stdio.h>
#include "app.h"
#include "motor.h"
#include "settings_store.h"
static MotorCommand command;
static unsigned writes;
uint32_t timebase_ticks(void) {return 0;}
void buzzer_on(void) {}
void buzzer_off(void) {}
void motor_apply_command(MotorCommand cmd, uint8_t speed) {(void)speed;command=cmd;writes++;}
void settings_store_load(PersistedSettings *s) {s->target_time_sec=210;s->speed_percent=70;s->auto_reverse_enabled=0;s->auto_reverse_interval_sec=30;}
uint8_t settings_store_save(const PersistedSettings *s) {(void)s;return 1;}
static void edit(AppState *a) {
 app_handle_event(a,KEY_EVENT_LONG_PRESS);
 app_handle_event(a,KEY_EVENT_ROTATE_CW);
 app_handle_event(a,KEY_EVENT_CLICK);
 assert(a->page==PAGE_EDIT_SPEED);
}
int main(void) {
 AppState a;app_init(&a);a.page=PAGE_HOME;
 app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);
 app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);
 assert(a.motor_direction==1 && command==MOTOR_CMD_STOP);
 app_handle_event(&a,KEY_EVENT_CLICK);assert(command==MOTOR_CMD_RUN_REV);
 app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);assert(command==MOTOR_CMD_RUN_FWD);
 app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);assert(command==MOTOR_CMD_RUN_REV);
 app_handle_event(&a,KEY_EVENT_LONG_PRESS);assert(a.page==PAGE_HOME);
 app_handle_event(&a,KEY_EVENT_CLICK);assert(command==MOTOR_CMD_RUN_REV);
 app_handle_event(&a,KEY_EVENT_CLICK);assert(command==MOTOR_CMD_STOP);
 app_handle_event(&a,KEY_EVENT_CLICK);assert(command==MOTOR_CMD_RUN_REV);
 app_handle_event(&a,KEY_EVENT_LONG_PRESS);
 edit(&a);unsigned before=writes;
 app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);
 assert(a.page==PAGE_EDIT_SPEED && a.motor_direction==0 && writes==before);
 app_handle_event(&a,KEY_EVENT_ROTATE_CW);
 app_handle_event(&a,KEY_EVENT_LONG_PRESS);
 assert(a.motor_direction==1 && a.speed_percent==70);
 app_handle_event(&a,KEY_EVENT_CLICK);
 app_handle_event(&a,KEY_EVENT_DOUBLE_CLICK);
 app_handle_event(&a,KEY_EVENT_CLICK);
 assert(a.page==PAGE_SETTINGS && a.motor_direction==0);
 app_handle_event(&a,KEY_EVENT_LONG_PRESS);
 app_handle_event(&a,KEY_EVENT_CLICK);assert(command==MOTOR_CMD_RUN_FWD);
 puts("PASS: manual direction, timed start/resume, edit toggle/save/cancel, no motor start during edit");
}
'''
with tempfile.TemporaryDirectory(prefix='direction-test-') as tmp:
    c=Path(tmp)/'test.c';c.write_text(source)
    exe=Path(tmp)/'test'
    subprocess.run(['gcc','-fsanitize=address,undefined','-g','-I'+str(root/'src'),str(c),str(root/'src/app.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
