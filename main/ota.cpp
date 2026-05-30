#include <esp_crt_bundle.h>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif_sntp.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>
#include <string.h>

#include "ota.hpp"
#include "wifi.hpp"

static const char *TAG = "OTA";

Ota &Ota::get_instance() {
    static Ota instance{};

    return instance;
}

void Ota::init() {
    if (WifiDriver::get_instance().init()) {
        ESP_LOGE(TAG, "Failed to init WiFi driver");
    } else {
        auto wifi_event_group = WifiDriver::get_instance().get_event_group_handle();
        EventBits_t bits = xEventGroupWaitBits(
            wifi_event_group, Event::WIFI_CONNECTED_BIT, pdFALSE, pdFALSE, portMAX_DELAY
        );

        if (bits & Event::WIFI_CONNECTED_BIT) {
            ESP_LOGI(TAG, "Successfully connected to WiFi AP");

            config_https();
            cfgOTA.http_config = &cfgHTTPS;

            is_initialized = true;
        } else {
            ESP_LOGE(TAG, "Unexpected event bits: 0x%" PRIx32, bits);
        }
    }
}

void Ota::deinit() {
    ESP_LOGI(TAG, "Deinit Ota and WiFi driver");

    WifiDriver::get_instance().deinit();
}

void Ota::config_https() {
    sync_time();

    cfgHTTPS.url = CONFIG_NEW_FIRMWARE_URL;
    cfgHTTPS.crt_bundle_attach = esp_crt_bundle_attach;
    cfgHTTPS.buffer_size = 4096;
    cfgHTTPS.timeout_ms = CONFIG_OTA_RECV_TIMEOUT;
    cfgHTTPS.keep_alive_enable = true;
    cfgHTTPS.buffer_size = CONFIG_OTA_BUF_SIZE;
}

esp_err_t Ota::validate_image_header(const esp_app_desc_t *new_app_info) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_app_desc_t running_app_info;

    if (esp_ota_get_partition_description(running, &running_app_info) == ESP_OK) {
        ESP_LOGI(TAG, "Running firmware version: %s", running_app_info.version);
    }

    if (memcmp(new_app_info->version, running_app_info.version, sizeof(new_app_info->version)) ==
        0) {
        ESP_LOGW(
            TAG, "Current running version is the same as a new. We will not continue the update."
        );
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t Ota::update() {
    // TODO: Добавить восстановление (продолжение) обновления в случае прерывания
    if (!is_initialized) {
        ESP_LOGE(TAG, "The update cannot be started due to an uninitialized state.");

        return ESP_FAIL;
    }

    esp_https_ota_handle_t https_ota_handle = nullptr;
    auto ret = esp_https_ota_begin(&cfgOTA, &https_ota_handle);
    if (ret) {
        ESP_LOGE(TAG, "ESP HTTPS OTA Begin failed");

        return ESP_FAIL;
    }

    esp_app_desc_t app_desc = {};
    ret = esp_https_ota_get_img_desc(https_ota_handle, &app_desc);
    if (ret) {
        ESP_LOGE(TAG, "esp_https_ota_get_img_desc failed");
        esp_https_ota_abort(https_ota_handle);

        return ret;
    }

    ret = validate_image_header(&app_desc);
    if (ret) {
        ESP_LOGE(TAG, "Image header verification failed");
        esp_https_ota_abort(https_ota_handle);

        return ret;
    }

    while (true) {
        ret = esp_https_ota_perform(https_ota_handle);
        if (ret != ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
            break;
        }
    }

    if (esp_https_ota_is_complete_data_received(https_ota_handle) != true) {
        ESP_LOGE(TAG, "Complete data was not received.");

        return ESP_FAIL;
    }

    auto ota_finish_err = esp_https_ota_finish(https_ota_handle);
    if (ret == ESP_OK && ota_finish_err == ESP_OK) {
        ESP_LOGI(TAG, "ESP_HTTPS_OTA upgrade successful. Rebooting ...");
        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_restart();
    }

    if (ota_finish_err == ESP_ERR_OTA_VALIDATE_FAILED) {
        ESP_LOGE(TAG, "Image validation failed, image is corrupted");
    }
    ESP_LOGE(TAG, "ESP_HTTPS_OTA upgrade failed 0x%x", ota_finish_err);

    return ota_finish_err;
}

void Ota::mark_current_version_valid() {
    const esp_partition_t *running = esp_ota_get_running_partition();

    if (strcmp(running->label, "factory") == 0) {
        ESP_LOGI(TAG, "Running from factory partition, skipping");
        return;
    }

    ESP_LOGI(TAG, "Running partition: %s", running->label);
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(running, &state) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get state of partition");
        return;
    }

    if (state == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "Marking firmware as valid");
        esp_ota_mark_app_valid_cancel_rollback();
    }
}

esp_err_t sync_time() {
    setenv("TZ", "UTC-5", 1);
    tzset();

    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        3, ESP_SNTP_SERVER_LIST("time.google.com", "time.cloudflare.com", "time.apple.com")
    );

    auto ret = esp_netif_sntp_init(&config);
    if (ret) {
        ESP_LOGE(TAG, "Failed to init SNTP: %s", esp_err_to_name(ret));

        return ret;
    }

    ret = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(10000));
    if (ret) {
        ESP_LOGE(TAG, "Failed to update system time within 10s timeout");

        return ret;
    }

    return ESP_OK;
}
