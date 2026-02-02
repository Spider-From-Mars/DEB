#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>

class ADCDriver {
  public:
    static ADCDriver &get_instance();

    ADCDriver(const ADCDriver &) = delete;
    ADCDriver &operator=(const ADCDriver &) = delete;

    int get_modulation_midi_value();

  private:
    ADCDriver();
    ~ADCDriver();

    void create_unit();
    void configure_unit();
    bool adc_calibration_init();

    int get_calibrated_value(int adc_raw, bool &is_calibrated);
    static float filter(float input_value);
    static int map_modulation(float input_value, int in_min, int in_max);

    struct {
        adc_channel_t ADC_MOD_CHAN = ADC_CHANNEL_5;
        adc_channel_t ADC_PITCH_CHAN = ADC_CHANNEL_6;
    };

    adc_oneshot_unit_handle_t adc1_handle;
    adc_cali_handle_t adc1_cali_handle;

    bool do_calibration{false};
    int last_modulation_value{0};
};