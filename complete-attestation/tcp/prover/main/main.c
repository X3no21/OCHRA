#include "esp_log.h"
#include "nvs_flash.h"
#include "psa/crypto.h"
#include "puf.h"
#include "task.h"
#if CONFIG_EXAMPLE_USE_QEMU_ETHERNET
#include "eth_openeth.h"
#else
#include "wifi.h"
#if CONFIG_EXAMPLE_ENABLE_OVERHEAD_WORKLOAD
#include "workload.h"
#endif
#endif

// connects to the network and starts the attestation task
void app_main() {
    if (psa_crypto_init() != PSA_SUCCESS) {
        ESP_LOGE("MAIN", "PSA Crypto library initialization failed");
        return;
    }

    esp_err_t nvs_status = nvs_flash_init();

    if (nvs_status == ESP_ERR_NVS_NO_FREE_PAGES || nvs_status == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_status = nvs_flash_init();
    }

    ESP_ERROR_CHECK(nvs_status);

    if (provision_puf() == false) {
        return;
    }

#if CONFIG_EXAMPLE_USE_QEMU_ETHERNET
    initialize_ethernet_openeth();

    EventBits_t network_connected_bits = xEventGroupWaitBits(get_eth_event_group(), ETH_CONNECTED_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

    if (network_connected_bits & ETH_CONNECTED_BIT) {
        xTaskCreate(attestation_task, "Attestation task", 16384, NULL, 1, NULL);
    }
#else
    initialize_wifi();

    EventBits_t network_connected_bits = xEventGroupWaitBits(get_wifi_event_group(), WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

    if (network_connected_bits & WIFI_CONNECTED_BIT) {
        xTaskCreate(attestation_task, "Attestation task", 16384, NULL, 1, NULL);
#if CONFIG_EXAMPLE_ENABLE_OVERHEAD_WORKLOAD
        xTaskCreate(workload_task, "Workload task", 8192, NULL, 1, NULL);
#endif
    }
#endif
}
