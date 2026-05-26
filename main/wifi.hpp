#pragma once

#include <esp_err.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <freertos/event_groups.h>
#include <freertos/timers.h>

namespace Event {
    constexpr auto WIFI_CONNECTED_BIT{BIT0};
    constexpr auto WIFI_FAIL_BIT{BIT1};
} // namespace Event

class WifiDriver {
  public:
    static WifiDriver &get_instance();
    WifiDriver(const WifiDriver &) = delete;
    WifiDriver &operator=(const WifiDriver &) = delete;

    esp_err_t init();
    esp_err_t deinit();
    EventGroupHandle_t get_event_group_handle() { return s_event_group; }

    static void
    event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
        get_instance().handle_sta_event(arg, event_base, event_id, event_data);
    }
    static void dhcp_timeout_cb(TimerHandle_t xTimer) {
        get_instance().handle_dhcp_timeout(xTimer);
    };

  private:
    WifiDriver() {};

    void config();
    void handle_sta_event(void *arg, esp_event_base_t base, int32_t event_id, void *data);
    void handle_dhcp_timeout(TimerHandle_t xTimer);

    esp_netif_t *sta_netif{nullptr};
    esp_event_handler_instance_t wifi_instance;
    esp_event_handler_instance_t ip_instance;

    int s_retry_num{0};
    static constexpr int MAX_RETRY_NUM{15};
    bool is_planned_disconnect{false};

    EventGroupHandle_t s_event_group;

    TimerHandle_t s_dhcp_timer;
    static constexpr int DHCP_TIMEOUT_MS{10000};
};