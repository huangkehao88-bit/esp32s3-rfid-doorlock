#ifndef __LED_H_
#define __LED_H_

#include "driver/gpio.h"

#define LED_GREEN_PIN   GPIO_NUM_39
#define LED_RED_PIN     GPIO_NUM_40
#define LED_BLUE_PIN    GPIO_NUM_42

typedef enum {
    LED_NONE = 0,
    LED_GREEN,
    LED_RED,
    LED_BLUE
} led_color_t;

void led_init(void);
void led_off_all(void);
void led_color(led_color_t color);

#endif
