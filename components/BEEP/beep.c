#include "beep.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* 套件有源蜂鸣器：低电平响，高电平静；若换成高电平响的模块，把 BEEP_ON_LEVEL 改成 1 */
#define BEEP_ON_LEVEL   0

void beep_init(void)
{
    gpio_config_t gpio_structure = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pin_bit_mask = 1ull << BEEP_PIN,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&gpio_structure);
    beep_off();
}

void beep_set(int on)
{
    gpio_set_level(BEEP_PIN, on ? BEEP_ON_LEVEL : !BEEP_ON_LEVEL);
}

void beep_on(void)
{
    beep_set(1);
}

void beep_off(void)
{
    beep_set(0);
}

void beep_short(void)
{
    beep_on();
    vTaskDelay(pdMS_TO_TICKS(120));
    beep_off();
}

void beep_long(void)
{
    beep_on();
    vTaskDelay(pdMS_TO_TICKS(600));
    beep_off();
}
