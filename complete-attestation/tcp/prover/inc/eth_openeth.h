#ifndef ETH_OPENETH_H
#define ETH_OPENETH_H

#include "esp_event.h"
#include "esp_log.h"
#include "freertos/event_groups.h"
#include "freertos/FreeRTOS.h"

#define ETH_CONNECTED_BIT BIT0 // bit indicating that the Ethernet connection is established
#define ETH_TAG "ETH-OPENETH"

EventGroupHandle_t get_eth_event_group();
void initialize_ethernet_openeth();

#endif
