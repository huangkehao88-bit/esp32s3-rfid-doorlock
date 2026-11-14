#ifndef __ENCODER_H_
#define __ENCODER_H_

#include <stdint.h>

void encoder_init(void);
void encoder_scan(void);              /* 周期调用，建议 10ms 一次 */
int8_t encoder_read_delta(void);      /* 取走累计步进并清零 */
uint8_t encoder_key_pressed(void);   /* 旋钮按下事件，1=按下 */

#endif
