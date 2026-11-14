#ifndef __SERVO_H_
#define __SERVO_H_

#include <stdint.h>

#define SERVO_LOCK_ANGLE    0       /* 上锁角度 */
#define SERVO_UNLOCK_ANGLE 90       /* 开锁角度 */

void servo_init(void);
void servo_set_angle(uint8_t angle);

#endif
