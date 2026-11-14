#ifndef __OLED_H_
#define __OLED_H_

#include <stdint.h>

/* 四针 SSD1306 128x64，I2C：SDA=5，SCL=4，地址 0x3C/0x3D 自动识别 */
void oled_init(void);
void oled_clear(void);
void oled_fill(uint8_t pat);

/*
 * UTF-8 混排显示：
 *   ASCII 字符按 5x7 渲染，每个宽 6 列；
 *   中文按 16x16 渲染，每个宽 16 列、占 page 和 page+1 两页。
 * page：起始页（0~7）；col：起始列（0~127）；str：UTF-8 字符串。
 */
void oled_show_string(uint8_t page, uint8_t col, const char *str);
void oled_flush(void);

#endif
