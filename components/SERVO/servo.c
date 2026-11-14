#include "servo.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SERVO_PIN       GPIO_NUM_38
#define LEDC_TIMER     LEDC_TIMER_1
#define LEDC_CHANNEL   LEDC_CHANNEL_1

void servo_init(void)
{
    ledc_timer_config_t timer_structure = {
        .clk_cfg = LEDC_AUTO_CLK,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = 50,                 /* 舵机标准 50Hz，周期 20ms */
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER,
    };
    ledc_timer_config(&timer_structure);

    ledc_channel_config_t channel_structure = {
        .channel = LEDC_CHANNEL,
        .duty = 25,
        .flags.output_invert = 0,
        .gpio_num = SERVO_PIN,
        .hpoint = 0,
        .intr_type = LEDC_INTR_DISABLE,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_sel = LEDC_TIMER,
    };
    ledc_channel_config(&channel_structure);

    /* 开机自检摆动（调试用）：0°→90°→0°，绕过刷卡流程验证舵机、PWM 与接线；
       确认舵机正常动作后，可删除下面两次中间角度切换，只保留回上锁角度。 */
    servo_set_angle(SERVO_LOCK_ANGLE);
    vTaskDelay(pdMS_TO_TICKS(300));
    servo_set_angle(SERVO_UNLOCK_ANGLE);
    vTaskDelay(pdMS_TO_TICKS(600));
    servo_set_angle(SERVO_LOCK_ANGLE);
}

void servo_set_angle(uint8_t angle)
{
    if (angle > 180) {
        angle = 180;
    }
    /* 0.5ms~2.5ms 脉宽映射到 10bit 占空比 */
    uint16_t duty = ((float)angle / 1800 + 0.025) * 1024;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL);
}
