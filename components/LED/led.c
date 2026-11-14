#include "led.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* LED 点亮电平：本套件 LED 为低电平点亮（阳极经电阻接 3.3V，阴极接 GPIO），
 * 与 2_FlowingLED 参考工程一致；若换成阳极接 GPIO、阴极接 GND 的接法，改成 1。 */
#define LED_ON_LEVEL    0

/* 下标与 led_color_t 对齐：1=绿 2=红 3=蓝 */
static const int s_led_pins[] = { -1, LED_GREEN_PIN, LED_RED_PIN, LED_BLUE_PIN };

static void led_set_pin(int pin, int on)
{
    gpio_set_level(pin, on ? LED_ON_LEVEL : !LED_ON_LEVEL);
}

void led_init(void)
{
    gpio_config_t gpio_structure = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pin_bit_mask = (1ull << LED_GREEN_PIN) |
                         (1ull << LED_RED_PIN) |
                         (1ull << LED_BLUE_PIN),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&gpio_structure);
    led_off_all();                 /* 先把三个脚压到熄灭电平 */

    /* 开机自检：绿→红→蓝各亮 200ms，用来判断接线方向和对应引脚 */
    led_color(LED_GREEN); vTaskDelay(pdMS_TO_TICKS(200));
    led_color(LED_RED);   vTaskDelay(pdMS_TO_TICKS(200));
    led_color(LED_BLUE);  vTaskDelay(pdMS_TO_TICKS(200));
    led_off_all();
}

void led_off_all(void)
{
    for (int i = 1; i <= 3; i++) {
        led_set_pin(s_led_pins[i], 0);
    }
}

void led_color(led_color_t color)
{
    led_off_all();
    if (color != LED_NONE) {
        led_set_pin(s_led_pins[color], 1);
    }
}
