#include "eth_openeth.h"
#include "sdkconfig.h"

#if CONFIG_EXAMPLE_USE_QEMU_ETHERNET

#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#include "esp_netif.h"
#include "nvs_flash.h"

static EventGroupHandle_t eth_event_group; // event group used to synchronize the Ethernet connection

EventGroupHandle_t get_eth_event_group() {
    return eth_event_group;
}

// sets the connected bit once the Ethernet interface has an IP
static void handle_eth_events(void *argument, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    if (event_base == IP_EVENT && event_id == IP_EVENT_ETH_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *) event_data;
        ESP_LOGI(ETH_TAG, "Ethernet connection established - IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(eth_event_group, ETH_CONNECTED_BIT);
    }
}

// Ethernet over the OpenCores MAC emulated by QEMU, used instead of Wi-Fi under QEMU
void initialize_ethernet_openeth() {
    eth_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_inherent_config_t netif_inherent_config = ESP_NETIF_INHERENT_DEFAULT_ETH();
    esp_netif_config_t netif_config = {
        .base = &netif_inherent_config,
        .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH,
    };
    esp_netif_t *eth_netif = esp_netif_new(&netif_config);

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();

    esp_eth_mac_t *mac = esp_eth_mac_new_openeth(&mac_config);
    esp_eth_phy_t *phy = esp_eth_phy_new_generic(&phy_config);

    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth_handle = NULL;
    ESP_ERROR_CHECK(esp_eth_driver_install(&eth_config, &eth_handle));

    esp_eth_netif_glue_handle_t eth_glue = esp_eth_new_netif_glue(eth_handle);
    ESP_ERROR_CHECK(esp_netif_attach(eth_netif, eth_glue));

    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, &handle_eth_events, NULL));

    ESP_ERROR_CHECK(esp_eth_start(eth_handle));

    ESP_LOGI(ETH_TAG, "Ethernet connection (OpenCores/QEMU) started");
}

#endif
