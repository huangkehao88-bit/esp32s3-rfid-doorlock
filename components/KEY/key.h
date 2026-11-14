#ifndef __KEY_H_
#define __KEY_H_

#include <stdint.h>

#define KEY_NONE    0
#define KEY_ADD     1   /* 录卡键 */
#define KEY_DEL     2   /* 删卡键 */

void key_init(void);
uint8_t key_scan(void);

#endif
