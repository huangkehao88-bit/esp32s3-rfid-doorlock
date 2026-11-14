#include "encoder.h"
#include "driver/gpio.h"

#define ENC_A_PIN       GPIO_NUM_21
#define ENC_B_PIN       GPIO_NUM_19
#define ENC_KEY_PIN     GPIO_NUM_20

static int32_t  s_delta = 0;
static int      s_last_a = 1;
static uint8_t  s_key_last = 1;     /* 上拉，默认高电平 */
static uint8_t  s_key_event = 0;

void encoder_init(void)
{
    gpio_config_t gpio_structure = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ull << ENC_A_PIN) | (1ull << ENC_B_PIN) | (1ull << ENC_KEY_PIN),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&gpio_structure);

    s_last_a = gpio_get_level(ENC_A_PIN);
    s_key_last = gpio_get_level(ENC_KEY_PIN);
}

void encoder_scan(void)
{
    int a = gpio_get_level(ENC_A_PIN);
    int b = gpio_get_level(ENC_B_PIN);

    if (a != s_last_a)
    {
        if (a == 1) {
            s_delta += (b == 0) ? 1 : -1;
        } else {
            s_delta += (b == 1) ? 1 : -1;
        }
        s_last_a = a;
    }

    uint8_t key_level = gpio_get_level(ENC_KEY_PIN);
    if (s_key_last == 1 && key_level == 0) {
        s_key_event = 1;
    }
    s_key_last = key_level;
}

int8_t encoder_read_delta(void)
{
    int8_t val = (s_delta > 127) ? 127 : (s_delta < -127) ? -127 : (int8_t)s_delta;
    s_delta = 0;
    return val;
}

uint8_t encoder_key_pressed(void)
{
    if (s_key_event) {
        s_key_event = 0;
        return 1;
    }
    return 0;
}
