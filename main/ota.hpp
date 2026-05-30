#pragma once

#include <esp_err.h>
#include <esp_http_client.h>
#include <esp_https_ota.h>

class Ota {
  public:
    static Ota &get_instance();
    Ota(const Ota &) = delete;
    Ota &operator=(const Ota &) = delete;

    void init();
    void deinit();

    esp_err_t update();
    static void mark_current_version_valid();

  private:
    Ota() {};

    void config_https();
    static esp_err_t validate_image_header(const esp_app_desc_t *new_app_info);

    esp_http_client_config_t cfgHTTPS;
    esp_https_ota_config_t cfgOTA;

    bool is_initialized{false};
};

esp_err_t sync_time();