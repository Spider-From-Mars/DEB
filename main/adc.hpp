#include <utility>

#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>

class ADCDriver {
  public:
    static ADCDriver &get_instance();

    ADCDriver(const ADCDriver &) = delete;
    ADCDriver &operator=(const ADCDriver &) = delete;

    float read_adc(adc_channel_t channel);
    std::pair<int, int> get_adc_range() const { return std::pair{adc_min, adc_max}; };

  private:
    ADCDriver();
    ~ADCDriver();

    void create_unit();
    void configure_unit();
    bool adc_calibration_init();

    int get_calibrated_value(int adc_raw, bool &is_calibrated);
    static float filter(float input_value);

    struct {
        adc_channel_t ADC_MOD_CHAN = ADC_CHANNEL_5;
        adc_channel_t ADC_PITCH_CHAN = ADC_CHANNEL_6;
    };

    adc_oneshot_unit_handle_t adc1_handle;
    adc_cali_handle_t adc1_cali_handle;

    bool do_calibration{false};
    int adc_min{CONFIG_ADC_MV_MIN}, adc_max{CONFIG_ADC_RAW_MAX};
};