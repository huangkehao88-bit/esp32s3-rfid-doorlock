#ifndef __LIGHT_H_
#define __LIGHT_H_

#include <stdint.h>

void light_init(void);
uint32_t light_read_raw(void);    /* 0~4095 */
uint8_t  light_read_percent(void);/* 0~100，越亮数值越大 */

#endif
