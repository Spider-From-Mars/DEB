#include <esp_err.h>
#include <esp_log.h>
#include <sdkconfig.h>

#include "adc.hpp"

static const char *TAG = "ADC";

ADCDriver::ADCDriver() {
    create_unit();
    configure_unit();
}

ADCDriver::~ADCDriver() { ESP_ERROR_CHECK(adc_oneshot_del_unit(adc1_handle)); }

void ADCDriver::create_unit() {
    adc_oneshot_unit_init_cfg_t init_config1 = {
        .unit_id = ADC_UNIT_1,
        .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config1, &adc1_handle));

    ESP_LOGI(TAG, "Created oneshot unit");
}

void ADCDriver::configure_unit() {
    adc_oneshot_chan_cfg_t config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };

    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, ADC_CHANNEL_5, &config));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, ADC_CHANNEL_6, &config));

    ESP_LOGI(TAG, "Configurated unit channels");
}