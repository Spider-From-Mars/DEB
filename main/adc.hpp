#include <utility>

#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>

/**
 * Класс для работы с АЦП.
 * Позволяет читать предварительно обработанное значение АЦП.
 * - Класс является синглтоном.
 * - Работает с двумя каналами АЦП: ADC_CHANNEL_5, ADC_CHANNEL_6.
 * - Читает значение АЦП в режиме oneshot.
 */
class ADCDriver {
  public:
    /**
     * Создает объект класса.
     * @return Ссылка на единственный экземпляр класса.
     */
    static ADCDriver &get_instance();

    ADCDriver(const ADCDriver &) = delete;
    ADCDriver &operator=(const ADCDriver &) = delete;

    /**
     * Производит чтение значения АЦП, устанавливает пределы значений АЦП.
     * @param channel Канал АЦП, с которого следует прочитать значение.
     * @return При успешном чтении – обработанное значение АЦП в мВ или в единицах АЦП, иначе -1.
     */
    float read_adc(adc_channel_t channel);
    /**
     * @return Текущие пределы значений АЦП.
     */
    std::pair<int, int> get_adc_range() const { return std::pair{adc_min, adc_max}; };

    /**
     * Каналы, с которыми работает класс.
     */
    struct {
        adc_channel_t ADC_MOD_CHAN = ADC_CHANNEL_5;
        adc_channel_t ADC_PITCH_CHAN = ADC_CHANNEL_6;
    };

  private:
    ADCDriver();
    ~ADCDriver();

    /**
     * Создает обработчик блока АЦП в режиме oneshot.
     */
    void create_unit();
    /**
     * Конфигурирует каналы АЦП.
     */
    void configure_unit();
    /**
     * Создает и инициализурует обработчик калибровки.
     * @return true, если инициализация успешна, иначе false.
     */
    bool adc_calibration_init();

    /**
     * Калибрует входное значение АЦП.
     * @param adc_raw Необрботанное значение АЦП.
     * @param is_calibrated Флаг успешной/неуспешной калибровки.
     * @return При отсутствии ошибок – откалиброванное значение в мВ, иначе входное значение.
     */
    int get_calibrated_value(int adc_raw, bool &is_calibrated);
    /**
     * Применяет экспоненциальное скользящее среднее (EMA) для фильтрации шума АЦП.
     * @param input_value Значение для фильтрации.
     * @return Отфильтрованное значение.
     */
    static float filter(float input_value);

    adc_oneshot_unit_handle_t adc1_handle;
    adc_cali_handle_t adc1_cali_handle;

    bool do_calibration{false};
    int adc_min{CONFIG_ADC_MV_MIN}, adc_max{CONFIG_ADC_RAW_MAX};
};