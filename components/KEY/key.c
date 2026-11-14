#include "key.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* 录卡键 GPIO17，删卡键 GPIO15；内部上拉，按下读到低电平。
   注意：GPIO33~37 被板载 Octal PSRAM 占用，不能再做普通 GPIO。 */
#define KEY_ADD_PIN     GPIO_NUM_17
#define KEY_DEL_PIN     GPIO_NUM_15

static uint8_t s_add_last = 1;   /* 上拉，默认高电平 */
static uint8_t s_del_last = 1;

void key_init(void)
{
    gpio_config_t gpio_structure = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ull << KEY_ADD_PIN) | (1ull << KEY_DEL_PIN),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&gpio_structure);
}

uint8_t key_scan(void)
{
    uint8_t add = gpio_get_level(KEY_ADD_PIN);
    uint8_t del = gpio_get_level(KEY_DEL_PIN);

    /* 录卡键：高→低按下边沿，消抖 20ms 后返回一次；按住不重复，松开后才认下一次。
       不使用 while 死等松手，避免引脚被串线/虚接拉低时把输入任务永久挂住。 */
    if (add == 0 && s_add_last == 1) {
        vTaskDelay(pdMS_TO_TICKS(20));
        if (gpio_get_level(KEY_ADD_PIN) == 0) {
            s_add_last = 0;
            return KEY_ADD;
        }
    }
    if (add == 1) s_add_last = 1;

    if (del == 0 && s_del_last == 1) {
        vTaskDelay(pdMS_TO_TICKS(20));
        if (gpio_get_level(KEY_DEL_PIN) == 0) {
            s_del_last = 0;
            return KEY_DEL;
        }
    }
    if (del == 1) s_del_last = 1;

    return KEY_NONE;
}
