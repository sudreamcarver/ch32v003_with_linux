"""Export enlarged individual screens from the immutable V1.1 Git tag."""
from pathlib import Path
import html,json,re,subprocess,tempfile,zipfile
from PIL import Image
root=Path(__file__).resolve().parents[1]
out=root/'preview/V1.1-screens';out.mkdir(parents=True,exist_ok=True)
cases=[]
def add(name,title,page,**values):
    state=dict(page=page,target_time_sec=210,remaining_time_sec=127,speed_percent=72,
               jog_speed_percent=35,auto_reverse_interval_sec=30)
    state.update(values);cases.append((name,title,state))
add('01-boot','启动','PAGE_BOOT')
for d in range(2):
    for auto in range(2):
        add(f'02-home-{d}-{auto}',f'首页 · {"反转" if d else "正转"} · 自动换向{"开" if auto else "关"}','PAGE_HOME',motor_direction=d,auto_reverse_enabled=auto)
for i,item in enumerate(['TIME','SPEED','AUTO_REVERSE','DONE']):
    add(f'03-settings-{i}',f'设置 · 选中{["时间","转速","自动换向","返回"][i]}','PAGE_SETTINGS',settings_cursor='SETTING_ITEM_'+item)
add('04-edit-time','编辑时间','PAGE_EDIT_TIME')
add('04-edit-time-min','编辑时间 · 最小值','PAGE_EDIT_TIME',target_time_sec=10)
add('04-edit-time-max','编辑时间 · 最大值','PAGE_EDIT_TIME',target_time_sec=3599)
for d in range(2):
    add(f'05-edit-speed-{d}',f'编辑转速 · {"反转" if d else "正转"}','PAGE_EDIT_SPEED',motor_direction=d)
for speed in [0,100]:
    add(f'05-edit-speed-{speed}-percent',f'编辑转速 · {speed}%','PAGE_EDIT_SPEED',speed_percent=speed)
for page,num,title in [('PAGE_RUNNING','06','运行'),('PAGE_PAUSED','07','暂停')]:
    for d in range(2):
        for auto in range(2):
            add(f'{num}-{page.lower()}-{d}-{auto}',f'{title} · {"反转" if d else "正转"} · 自动换向{"开" if auto else "关"}',page,motor_direction=d,auto_reverse_enabled=auto)
for d in range(2):
    add(f'06-coast-{d}',f'自动换向停顿 · 当前{"反转" if d else "正转"}','PAGE_RUNNING',motor_direction=d,auto_reverse_enabled=1,reverse_coast_ms=300)
add('08-complete','运行完成','PAGE_COMPLETE',remaining_time_sec=0)
for d in range(2):
    for on in range(2):
        add(f'09-manual-{d}-{on}',f'手动 · {"反转" if d else "正转"} · {"运行" if on else "停止"}','PAGE_MANUAL_JOG',motor_direction=d,jog_motor_running=on)
add('10-error','错误页（显示示例）','PAGE_ERROR')
for i in range(3):
    for on in range(2):
        add(f'11-auto-settings-{i}-{on}',f'自动换向 · 选中{["启用开关","间隔","返回"][i]} · {"开" if on else "关"}','PAGE_AUTO_REVERSE',auto_reverse_cursor=i,auto_reverse_enabled=on)
for interval in [5,30,300]:
    add(f'12-edit-interval-{interval}',f'编辑换向间隔 · {interval}秒','PAGE_EDIT_REVERSE_INTERVAL',auto_reverse_interval_sec=interval)
commit=subprocess.check_output(['git','rev-parse','V1.1^{commit}'],cwd=root,text=True).strip()
with tempfile.TemporaryDirectory(prefix='v11-screens-') as tmp:
    tmp=Path(tmp)
    for name in ['ssd1306.c','ssd1306.h','ui_render.c','ui_render.h','app.h','timebase.h']:
        data=subprocess.check_output(['git','show',f'V1.1:filmprocesser/src/{name}'],cwd=root)
        (tmp/name).write_bytes(data)
    s=(tmp/'ssd1306.c').read_text().replace('#include "ch32v00x_conf.h"','')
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
'''
    for _,_,state in cases:
        s+=' { AppState a={'+','.join(f'.{k}={v}' for k,v in state.items())+'}; ui_render(&a); }\n'
    s+='return 0;\n}\n';(tmp/'host.c').write_text(s)
    subprocess.run(['gcc','-g','-fsanitize=address,undefined','-I'+str(tmp),str(tmp/'host.c'),str(tmp/'ui_render.c'),'-o',str(tmp/'render')],check=True)
    subprocess.run([str(tmp/'render')],cwd=tmp,check=True)
    for i,(name,_,_) in enumerate(cases):
        with Image.open(tmp/f'frame-{i:02}.pbm') as im:
            im.convert('RGB').resize((1024,512),Image.Resampling.NEAREST).save(out/(name+'.png'))
sections='\n'.join(f'<section><h2>{html.escape(title)}</h2><a href="{name}.png"><img src="{name}.png" width="1024" height="512" loading="lazy" alt="{html.escape(title)}"></a><p><a href="{name}.png" download>下载 PNG</a></p></section>' for name,title,_ in cases)
(out/'index.html').write_text('<!doctype html><html lang="zh-CN"><meta charset="utf-8"><title>V1.1 单页预览</title><style>body{background:#202124;color:#eee;font:16px sans-serif;max-width:1080px;margin:32px auto;padding:0 16px}section{margin:40px 0}h2{font-size:18px}img{max-width:100%;height:auto;image-rendering:pixelated}a{color:#8ab4f8}</style><h1>V1.1 单页预览</h1><p>12 个页面，'+str(len(cases))+' 种代表状态；128×64 放大 8 倍至 1024×512。PNG 仅含屏幕画面。</p><p>版本提交：'+commit+'</p>'+sections+'</html>')
(out/'states.json').write_text(json.dumps(dict(version='V1.1',commit=commit,scale=8,cases=[dict(file=n+'.png',title=t,app_state=s) for n,t,s in cases]),ensure_ascii=False,indent=2)+'\n')
with zipfile.ZipFile(root/'preview/V1.1-screens.zip','w',zipfile.ZIP_DEFLATED) as z:
    for p in sorted(out.iterdir()):z.write(p,arcname='V1.1-screens/'+p.name)
print(f'Exported {len(cases)} individual PNGs (1024x512), HTML index, state manifest and ZIP from {commit[:7]}.')
