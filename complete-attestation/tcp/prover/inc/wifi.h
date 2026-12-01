#ifndef WIFI_H
#define WIFI_H

#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/event_groups.h"
#include "freertos/FreeRTOS.h"
#include "nvs_flash.h"

#define WIFI_CONNECTED_BIT BIT0            // bit indicating that Wi-Fi is connected
#define WIFI_PASSWORD CONFIG_EXAMPLE_WIFI_PASSWORD // see Kconfig.projbuild
#define WIFI_SSID CONFIG_EXAMPLE_WIFI_SSID  // SSID for the Wi-Fi connection (see Kconfig.projbuild)
#define WIFI_TAG "WI-FI"

EventGroupHandle_t get_wifi_event_group();
void handle_wifi_events(void *argument, esp_event_base_t event_base, int32_t event_id, void *event_data);
void initialize_wifi();

#endif
