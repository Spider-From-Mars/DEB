#include <esp_event.h>
#include <esp_log.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>

#include "wifi.hpp"

const char *TAG = "WIFI";

WifiDriver &WifiDriver::get_instance() {
    static WifiDriver instance{};

    return instance;
}

esp_err_t WifiDriver::init() {
    ESP_LOGI(TAG, "Init wifi");
    s_event_group = xEventGroupCreate();
    esp_err_t ret;

    ret = esp_netif_init();
    if (ret) {
        ESP_LOGE(TAG, "Failed to init esp_netif: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_event_loop_create_default();
    if (ret && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Failed to create default event loop: %s", esp_err_to_name(ret));
    }

    sta_netif = esp_netif_create_default_wifi_sta();
    if (sta_netif == nullptr) {
        ESP_LOGE(TAG, "Failed to create default WiFi STA interface");
        return ESP_FAIL;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ret = esp_wifi_init(&cfg);
    if (ret) {
        ESP_LOGE(TAG, "Failed to init WiFi driver: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, nullptr, &wifi_instance
    ));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, ESP_EVENT_ANY_ID, &event_handler, nullptr, &ip_instance
    ));

    s_dhcp_timer = xTimerCreate(
        "dhcp_timer", pdMS_TO_TICKS(DHCP_TIMEOUT_MS), pdFALSE, nullptr, dhcp_timeout_cb
    );

    config();

    return ESP_OK;
}

void WifiDriver::config() {
    wifi_config_t current_cfg;
    auto ret = esp_wifi_get_config(WIFI_IF_STA, &current_cfg);

    ESP_LOGI(TAG, "WiFi config found in NVS, SSID: %s", current_cfg.sta.ssid);

    ESP_ERROR_CHECK(esp_wifi_start());
}

esp_err_t WifiDriver::deinit() {
    is_planned_disconnect = true;
    esp_err_t ret;
    ret = esp_wifi_disconnect();
    if (ret && ret != ESP_ERR_WIFI_NOT_CONNECT) {
        ESP_LOGW(TAG, "esp_wifi_disconnect() returned %s", esp_err_to_name(ret));
    }

    ret = esp_wifi_stop();
    if (ret == ESP_ERR_WIFI_NOT_INIT) {
        ESP_LOGE(TAG, "Wi-Fi stack not initialized");
        return ret;
    }

    esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_instance);
    esp_event_handler_instance_unregister(IP_EVENT, ESP_EVENT_ANY_ID, ip_instance);

    ESP_ERROR_CHECK(esp_wifi_deinit());

    if (sta_netif != nullptr) {
        ESP_ERROR_CHECK(esp_wifi_clear_default_wifi_driver_and_handlers(sta_netif));
        esp_netif_destroy(sta_netif);
        sta_netif = nullptr;
    }

    return ESP_OK;
}

void WifiDriver::handle_sta_event(void *arg, esp_event_base_t base, int32_t event_id, void *data) {
    if (base == WIFI_EVENT) {
        switch (event_id) {
        case WIFI_EVENT_STA_START: {
            ESP_LOGI(TAG, "Sta start event");
            xEventGroupClearBits(s_event_group, (Event::WIFI_FAIL_BIT | Event::WIFI_CONNECTED_BIT));
            esp_wifi_connect();
            break;
        }

        case WIFI_EVENT_STA_CONNECTED: {
            ESP_LOGI(TAG, "Wi-Fi connected, starting DHCP watchdog timer");
            if (s_dhcp_timer) {
                xTimerStop(s_dhcp_timer, 0);
                xTimerChangePeriod(s_dhcp_timer, pdMS_TO_TICKS(DHCP_TIMEOUT_MS), 0);
                xTimerStart(s_dhcp_timer, 0);
            }
            break;
        }

        case WIFI_EVENT_STA_DISCONNECTED: {
            xEventGroupClearBits(s_event_group, Event::WIFI_CONNECTED_BIT);
            if (s_dhcp_timer) {
                xTimerStop(s_dhcp_timer, 0);
            }

            if (!is_planned_disconnect) {
                if (s_retry_num < MAX_RETRY_NUM) {
                    esp_wifi_connect();
                    s_retry_num++;
                    ESP_LOGW(TAG, "Retry to connect to WiFi (%d)", s_retry_num);
                } else {
                    xEventGroupSetBits(s_event_group, Event::WIFI_FAIL_BIT);
                    ESP_LOGE(TAG, "Failed to connect to WiFi");
                }
            }
            break;
        }
        }
    } else if (base == IP_EVENT) {
        switch (event_id) {
        case IP_EVENT_STA_GOT_IP: {
            xEventGroupSetBits(s_event_group, Event::WIFI_CONNECTED_BIT);
            s_retry_num = 0;
            if (s_dhcp_timer) {
                xTimerStop(s_dhcp_timer, 0);
            }

            ip_event_got_ip_t *event = static_cast<ip_event_got_ip_t *>(data);
            ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
            break;
        }
        }
    }
}

void WifiDriver::handle_dhcp_timeout(TimerHandle_t xTimer) {
    ESP_LOGW(TAG, "DHCP timeout, restarting Wi-Fi connection");
    esp_wifi_disconnect();
    esp_wifi_connect();
}