#ifndef SSD1306_H
#define SSD1306_H

#include <stdint.h>

#define SSD1306_WIDTH 128u
#define SSD1306_HEIGHT 64u
#define SSD1306_I2C_ADDRESS 0x3Cu

#define SSD1306_FONT_WIDTH 6u
#define SSD1306_FONT_HEIGHT 8u
#define SSD1306_BIG_FONT_WIDTH 8u
#define SSD1306_BIG_FONT_HEIGHT 16u
#define SSD1306_TEXT_COLUMNS (SSD1306_WIDTH / SSD1306_FONT_WIDTH)
#define SSD1306_TEXT_ROWS (SSD1306_HEIGHT / SSD1306_FONT_HEIGHT)

void ssd1306_init(void);
void ssd1306_display_on(void);
void ssd1306_display_off(void);
void ssd1306_clear(void);
void ssd1306_fill(uint8_t pattern);
/* Returns zero on failure, allowing the caller to retry later. */
uint8_t ssd1306_update(void);
void ssd1306_set_cursor(uint8_t column, uint8_t row);
void ssd1306_write_char(char ch);
void ssd1306_write_string(const char *str);
void ssd1306_write_string_at(uint8_t column, uint8_t row, const char *str);
void ssd1306_write_big_char_at(uint8_t x, uint8_t page, char ch);
void ssd1306_write_big_string_at(uint8_t x, uint8_t page, const char *str);
/* Clipped framebuffer primitives. No additional framebuffer is allocated. */
void ssd1306_fill_rect(uint8_t x, uint8_t y, uint8_t width, uint8_t height);
void ssd1306_invert_rect(uint8_t x, uint8_t y, uint8_t width, uint8_t height);

#endif
