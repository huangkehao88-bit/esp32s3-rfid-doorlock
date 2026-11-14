#include "key.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* 录卡键 GPIO17，删卡键 GPIO15；内部上拉，按下读到低电平。
   注意：GPIO33~37 被板载 Octal PSRAM 占用，不能再做普通 GPIO。 */
#define KEY_ADD_PIN     GPIO_NUM_17
#define KEY_DEL_PIN     GPIO_NUM_15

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
    if (gpio_get_level(KEY_ADD_PIN) == 0)
    {
        vTaskDelay(20);
        while (gpio_get_level(KEY_ADD_PIN) == 0);
        vTaskDelay(20);
        return KEY_ADD;
    }
    if (gpio_get_level(KEY_DEL_PIN) == 0)
    {
        vTaskDelay(20);
        while (gpio_get_level(KEY_DEL_PIN) == 0);
        vTaskDelay(20);
        return KEY_DEL;
    }
    return KEY_NONE;
}
