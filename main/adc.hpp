#include <esp_adc/adc_oneshot.h>

class ADCDriver {
  public:
    ADCDriver();
    ~ADCDriver();

  private:
    adc_oneshot_unit_handle_t adc1_handle;

    void create_unit();
    void configure_unit();
};