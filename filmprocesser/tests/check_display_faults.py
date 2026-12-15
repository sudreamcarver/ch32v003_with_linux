"""Host fault injection for the production OLED driver; no hardware writes."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/ssd1306.c').read_text().replace('#include "ch32v00x_conf.h"', '')
stub = r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef struct { uint32_t STAR1; } I2C_TypeDef;
static I2C_TypeDef peripheral;
#define I2C1 (&peripheral)
#define GPIOC 0
#define ENABLE 1
#define DISABLE 0
#define RESET 0
#define Bit_RESET 0
#define GPIO_Pin_1 2
#define GPIO_Pin_2 4
#define GPIO_Mode_AF_OD 1
#define GPIO_Mode_Out_OD 2
#define GPIO_Speed_50MHz 1
#define RCC_APB2Periph_GPIOC 1
#define RCC_APB2Periph_AFIO 2
#define RCC_APB1Periph_I2C1 1
#define I2C_Mode_I2C 1
#define I2C_DutyCycle_2 1
#define I2C_Ack_Disable 0
#define I2C_AcknowledgedAddress_7bit 1
#define I2C_FLAG_BUSY 1
#define I2C_EVENT_MASTER_MODE_SELECT 2
#define I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED 3
#define I2C_EVENT_MASTER_BYTE_TRANSMITTING 4
#define I2C_EVENT_MASTER_BYTE_TRANSMITTED 5
#define I2C_Direction_Transmitter 0
typedef struct { unsigned GPIO_Pin, GPIO_Mode, GPIO_Speed; } GPIO_InitTypeDef;
typedef struct { unsigned I2C_ClockSpeed, I2C_Mode, I2C_DutyCycle,
 I2C_OwnAddress1, I2C_Ack, I2C_AcknowledgedAddress; } I2C_InitTypeDef;
static unsigned ticks, busy, stuck, nack, held_low, stops, writes, events, recoveries;
static unsigned fail_after, frozen_clock;
uint32_t timebase_ticks(void) { return frozen_clock ? ticks : ticks++; }
#define RCC_APB2PeriphClockCmd(a,b) ((void)0)
#define RCC_APB1PeriphClockCmd(a,b) ((void)0)
#define GPIO_Init(a,b) ((void)0)
#define GPIO_SetBits(a,b) ((void)0)
#define GPIO_ResetBits(a,b) ((void)0)
#define Delay_Us(a) ((void)0)
#define I2C_StructInit(a) ((void)0)
#define I2C_Init(a,b) ((void)0)
#define I2C_Cmd(a,b) ((void)0)
#define I2C_GenerateSTART(a,b) ((void)0)
#define I2C_GenerateSTOP(a,b) (++stops)
#define GPIO_ReadInputDataBit(a,b) (!held_low)
static void I2C_DeInit(I2C_TypeDef *p) { p->STAR1=0; busy=0; recoveries++; }
static int I2C_GetFlagStatus(I2C_TypeDef *p, unsigned f) { (void)p;(void)f;return busy; }
static int I2C_CheckEvent(I2C_TypeDef *p, unsigned e) {
 (void)e;events++;
 if (nack || (fail_after && writes>=fail_after)) {p->STAR1=0x400; return 0;}
 return !stuck;
}
static void I2C_Send7bitAddress(I2C_TypeDef *p,unsigned a,unsigned d) {(void)p;(void)a;(void)d;}
static void I2C_SendData(I2C_TypeDef *p,unsigned b) {(void)p;(void)b;writes++;}
'''
tests = r'''
static void reset_test(void) {
 ticks=busy=stuck=nack=held_low=stops=writes=events=recoveries=fail_after=frozen_clock=0;
 peripheral.STAR1=0; ssd1306_ready=1;
}
int main(void) {
 reset_test(); assert(ssd1306_update()==1); assert(writes==1080); /* 8*(6+129) */
 reset_test(); busy=1; assert(ssd1306_update()==0); assert(ticks<=5);
 assert(writes==0 && stops==1 && !ssd1306_ready);
 assert(ssd1306_update()==1); assert(recoveries==1 && ssd1306_ready);
 reset_test(); nack=1; assert(ssd1306_update()==0); assert(stops==1 && writes==0);
 assert(ssd1306_last_error==0x400);
 nack=0; assert(ssd1306_update()==1);
 reset_test(); stuck=1; assert(ssd1306_update()==0); assert(ticks<=5 && stops==1);
 reset_test(); stuck=1; frozen_clock=1; assert(ssd1306_update()==0);
 assert(events==100000); /* fallback also terminates with interrupts stopped */
 reset_test(); fail_after=10; assert(ssd1306_update()==0);
 assert(writes==10 && !ssd1306_ready); fail_after=0; assert(ssd1306_update()==1);
 reset_test(); ssd1306_ready=0; held_low=1; assert(ssd1306_update()==0);
 assert(writes==0); held_low=0; assert(ssd1306_update()==1);
 reset_test(); ssd1306_init(); assert(!ssd1306_ready); assert(ssd1306_update()==1);
 assert(ssd1306_ready);
 puts("PASS: normal frame, BUSY, NACK, event timeout, frozen clock, mid-frame fault, held-low pins, init/retry");
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='display-fault-test-') as tmp:
    c = Path(tmp) / 'test.c'
    c.write_text(stub + source + tests)
    exe = Path(tmp) / 'test'
    subprocess.run(['gcc', '-g', '-fsanitize=address,undefined', '-I'+str(root/'src'), str(c), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
