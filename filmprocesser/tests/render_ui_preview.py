"""Render production UI/framebuffer code on host, replacing only hardware I/O."""
from pathlib import Path
import re
import subprocess
import tempfile
from PIL import Image, ImageDraw
root=Path(__file__).resolve().parents[1]
s=(root/'src/ssd1306.c').read_text().replace('#include "ch32v00x_conf.h"','')
for name in ['i2c_init','wait_flag_reset','wait_event','write_bytes','write_command','set_address_window','init','display_on','display_off','update','recover','configure']:
    m=re.search(r'^(?:static )?(?:void|int|uint8_t) ssd1306_'+name+r'\([^)]*\)\s*\{',s,re.M)
    assert m,name
    end=m.end();depth=1
    while depth:
        depth+=(s[end]=='{')-(s[end]=='}');end+=1
    s=s[:m.start()]+s[end:]
s+=r'''
#include <stdio.h>
#include <assert.h>
#include "ui_render.h"
static unsigned frame;
uint8_t ssd1306_update(void) {
 char path[64];snprintf(path,sizeof(path),"frame-%02u.pbm",frame++);
 FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P1\n128 64\n");
 for(unsigned y=0;y<64;y++) {
  for(unsigned x=0;x<128;x++) fprintf(f,"%u ",!(ssd1306_buffer[(y/8)*128+x]&(1u<<(y%8))));
  fputc('\n',f);
 }
 fclose(f);return 1;
}
int main(void) {
 AppState a={0};a.target_time_sec=210;a.remaining_time_sec=127;
 a.speed_percent=100;a.jog_speed_percent=35;a.settings_cursor=SETTING_ITEM_AUTO_REVERSE;
 a.auto_reverse_enabled=1;a.auto_reverse_interval_sec=30;
 const SystemPage pages[]={PAGE_HOME,PAGE_SETTINGS,PAGE_AUTO_REVERSE,PAGE_EDIT_REVERSE_INTERVAL,PAGE_RUNNING,PAGE_PAUSED,PAGE_MANUAL_JOG,PAGE_RUNNING};
 for(unsigned p=0;p<8;p++) for(unsigned d=0;d<2;d++) {
  a.page=pages[p];a.motor_direction=d;
  a.reverse_coast_ms=p==7 ? 300 : 0;
  a.auto_reverse_cursor=d;
  a.auto_reverse_interval_sec=p==3 ? (d ? 300 : 5) : 30;
  ui_render(&a);
 }
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='ui-preview-') as tmp:
    tmp=Path(tmp);c=tmp/'preview.c';c.write_text(s);exe=tmp/'preview'
    subprocess.run(['gcc','-fsanitize=address,undefined','-g','-I'+str(root/'src'),str(c),str(root/'src/ui_render.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],cwd=tmp,check=True)
    out=Image.new('RGB',(832,1888),(28,29,30));draw=ImageDraw.Draw(out)
    names=['HOME','SETTINGS','AUTO REVERSE','INTERVAL (MIN/MAX)','RUNNING','PAUSED','MANUAL','COAST']
    for i in range(16):
        x=(i%2)*416+16;y=(i//2)*236+12
        draw.text((x,y),names[i//2]+(' / CW' if i%2==0 else ' / CCW'),fill='white')
        frame=Image.open(tmp/f'frame-{i:02}.pbm').convert('RGB').resize((384,192),Image.Resampling.NEAREST)
        out.paste(frame,(x,y+22))
    out.save(root/'preview/v1.1-ui.png')
print('PASS: rendered eight states in both directions with ASan/UBSan')
