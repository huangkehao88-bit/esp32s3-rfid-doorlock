#ifndef __BEEP_H_
#define __BEEP_H_

#include "driver/gpio.h"

#define BEEP_PIN        GPIO_NUM_16

void beep_init(void);
void beep_on(void);
void beep_off(void);
void beep_set(int on);
void beep_short(void);   /* 成功提示：短鸣一声 */
void beep_long(void);    /* 拒绝提示：长鸣一声 */

#endif
