#include <esp_err.h>
#include <esp_log.h>
#include <sdkconfig.h>

#include "adc.hpp"

static const char *TAG = "ADC";

ADCDriver &ADCDriver::get_instance() {
    static ADCDriver instance{};

    return instance;
}

ADCDriver::ADCDriver() {
    create_unit();
    configure_unit();
    do_calibration = adc_calibration_init();
}

ADCDriver::~ADCDriver() {
    ESP_LOGI(TAG, "Delete ADC oneshot unit");
    ESP_ERROR_CHECK(adc_oneshot_del_unit(adc1_handle));

    ESP_LOGI(TAG, "Delete Curve Fitting calibration scheme");
    ESP_ERROR_CHECK(adc_cali_delete_scheme_curve_fitting(adc1_cali_handle));
}

void ADCDriver::create_unit() {
    const adc_oneshot_unit_init_cfg_t init_config1 = {
        .unit_id = ADC_UNIT_1,
        .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config1, &adc1_handle));

    ESP_LOGI(TAG, "Created oneshot unit");
}

void ADCDriver::configure_unit() {
    const adc_oneshot_chan_cfg_t config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };

    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, ADC_CHANNEL_5, &config));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, ADC_CHANNEL_6, &config));

    ESP_LOGI(TAG, "Configurated unit channels");
}

bool ADCDriver::adc_calibration_init() {
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT_1,
        .chan = ADC_CHANNEL_5,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };

    esp_err_t ret = adc_cali_create_scheme_curve_fitting(&cali_config, &adc1_cali_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize calibration: %s", esp_err_to_name(ret));

        return false;
    }

    ESP_LOGI(TAG, "Successfully calibration initialization");
    return true;
}

int ADCDriver::get_calibrated_value(int adc_raw, bool &is_calibrated) {
    int voltage{0};

    if (adc_cali_raw_to_voltage(adc1_cali_handle, adc_raw, &voltage) == ESP_OK) {
        is_calibrated = true;

        return voltage;
    }

    return adc_raw;
}

float ADCDriver::filter(float input_value) {
    static float filtered_value{0};
    constexpr float alpha{0.1};

    filtered_value = (alpha * input_value) + (1.f - alpha) * filtered_value;

    return filtered_value;
}

int ADCDriver::map_modulation(float input_value, int in_min, int in_max) {
    static constexpr int OUT_MAX{127};

    if (input_value <= in_min)
        return 0;
    else if (input_value >= in_max)
        return OUT_MAX;

    return static_cast<int>((input_value - in_min) * OUT_MAX / (in_max - in_min));
}

int ADCDriver::get_modulation_midi_value() {
    int adc_raw{0};

    if (adc_oneshot_read(adc1_handle, ADC_CHANNEL_5, &adc_raw) != ESP_OK) {
        return last_modulation_value;
    }

    auto value_to_process = static_cast<float>(adc_raw);
    bool is_value_calibrated{false};

    if (do_calibration) {
        value_to_process = static_cast<float>(get_calibrated_value(adc_raw, is_value_calibrated));
    }

    auto filtered_value = filter(value_to_process);

    const int in_min = is_value_calibrated ? CONFIG_ADC_MV_MIN : CONFIG_ADC_RAW_MIN;
    const int in_max = is_value_calibrated ? CONFIG_ADC_MV_MAX : CONFIG_ADC_RAW_MAX;

    int midi_value = map_modulation(filtered_value, in_min, in_max);

    last_modulation_value = midi_value;

    return midi_value;
}