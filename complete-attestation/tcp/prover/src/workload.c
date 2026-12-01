#include "workload.h"
#include <stdbool.h>
#include <string.h>
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "task.h"

#define WORKLOAD_BODY_BYTES 2048 // one weather report, truncated if longer
#define WORKLOAD_PAUSE_MS 200 // short, so samples fall inside a round

typedef struct {
    char body[WORKLOAD_BODY_BYTES];
    int length;
} workload_response_type;

// appends each chunk of the response body to the buffer
static esp_err_t workload_http_event_handler(esp_http_client_event_t *event) {
    workload_response_type *response = (workload_response_type *) event->user_data;

    if (event->event_id == HTTP_EVENT_ON_DATA && response != NULL) {
        int room = WORKLOAD_BODY_BYTES - 1 - response->length;
        int copied = event->data_len < room ? event->data_len : room;

        if (copied > 0) {
            memcpy(response->body + response->length, event->data, copied);
            response->length += copied;
            response->body[response->length] = '\0';
        }
    }

    return ESP_OK;
}

// overhead experiment: times each request, tagged by whether an attestation round was running
void workload_task(void *pvParameters) {
    static workload_response_type response;

    while (true) {
        response.length = 0;
        response.body[0] = '\0';

        bool attesting_at_start = attestation_running;
        bool idle_at_start = !protocol_busy;
        int64_t start_time = esp_timer_get_time();

        esp_http_client_config_t config = {
            .url = CONFIG_EXAMPLE_OVERHEAD_WORKLOAD_URL,
            .method = HTTP_METHOD_GET,
            .event_handler = workload_http_event_handler,
            .user_data = &response,
        };

        esp_http_client_handle_t client = esp_http_client_init(&config);
        esp_err_t result = ESP_FAIL;

        if (client != NULL) {
            result = esp_http_client_perform(client);
            esp_http_client_cleanup(client);
        }

        const char *temperature = strstr(response.body, "\"temp\":");

        double duration_ms = (double) (esp_timer_get_time() - start_time) / 1000.0;
        bool attesting_at_end = attestation_running;
        bool idle_at_end = !protocol_busy;

        if (result != ESP_OK || temperature == NULL) {
            ESP_LOGW(WORKLOAD_TAG, "Request failed or returned no temperature (%s)", esp_err_to_name(result));
        } else if (attesting_at_start && attesting_at_end) {
            printf("CSV_WORKLOAD,1,%.3f\n", duration_ms);
        } else if (idle_at_start && idle_at_end) {
            printf("CSV_WORKLOAD,0,%.3f\n", duration_ms);
        } else {
            printf("CSV_WORKLOAD_SKIPPED,%.3f\n", duration_ms);
        }

        vTaskDelay(pdMS_TO_TICKS(WORKLOAD_PAUSE_MS));
    }
}
