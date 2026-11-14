#include "light.h"
#include "esp_adc/adc_oneshot.h"

#define LIGHT_ADC_UNIT      ADC_UNIT_1
#define LIGHT_ADC_CH       ADC_CHANNEL_0   /* GPIO1 */

static adc_oneshot_unit_handle_t s_adc_handle = NULL;

void light_init(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
        .unit_id = LIGHT_ADC_UNIT,
    };
    adc_oneshot_new_unit(&unit_cfg, &s_adc_handle);

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_11,
        .bitwidth = ADC_BITWIDTH_12,
    };
    adc_oneshot_config_channel(s_adc_handle, LIGHT_ADC_CH, &chan_cfg);
}

uint32_t light_read_raw(void)
{
    int raw = 0;
    adc_oneshot_read(s_adc_handle, LIGHT_ADC_CH, &raw);
    if (raw < 0) raw = 0;
    if (raw > 4095) raw = 4095;
    return (uint32_t)raw;
}

uint8_t light_read_percent(void)
{
    return (uint8_t)(light_read_raw() * 100 / 4095);
}
