#include "ch32v00x_conf.h"
#include "ssd1306.h"

static void raw_delay(uint32_t cycles)
{
    volatile uint32_t i;

    for (i = 0; i < cycles; ++i) {
        __asm volatile("nop");
    }
}

int main(void)
{
    SystemCoreClockUpdate();

    ssd1306_init();
    ssd1306_clear();
    ssd1306_write_string_at(0u, 0u, "FILM PROCESSOR");
    ssd1306_write_string_at(0u, 2u, "SSD1306 ASCII OK");
    ssd1306_write_string_at(0u, 4u, "I2C1 PC2/PC1");
    ssd1306_write_string_at(0u, 6u, "CH32V003 READY");
    ssd1306_update();

    while (1) {
        raw_delay(800000u);
    }
}
