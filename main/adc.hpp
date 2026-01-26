#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>

class ADCDriver {
  public:
    static ADCDriver& get_instance();

    ADCDriver(const ADCDriver&) = delete;
    ADCDriver& operator=(const ADCDriver&) = delete;

  private:
    ADCDriver();
    ~ADCDriver();

    adc_oneshot_unit_handle_t adc1_handle;
    adc_cali_handle_t adc1_cali_handle;
    bool do_calibration {false};

    void create_unit();
    void configure_unit();
    bool adc_calibration_init();
};