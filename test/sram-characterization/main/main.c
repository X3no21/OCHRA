// dumps the unfiltered RTC SRAM at every power-on reset, for test/sram-characterization/analyse.py
#include <stdio.h>

#include "esp_attr.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SRAM_WORDS 1024                  // 4 KB of the 8 KB RTC slow region
#define WORDS_PER_LINE 8                 // keeps each printed line short enough for the UART FIFO
#define LINES_PER_YIELD 16               // blocks for one tick so the idle task watchdog does not starve

RTC_NOINIT_ATTR static uint32_t sram_raw[SRAM_WORDS];

// dumps the raw SRAM start-up values over UART, for the characterization scripts
void app_main(void) {
    static uint32_t snapshot[SRAM_WORDS];

    for (int i = 0; i < SRAM_WORDS; i++) {
        snapshot[i] = sram_raw[i];
    }

    vTaskDelay(pdMS_TO_TICKS(500));

    printf("\n===SRAM_BEGIN===\n");
    printf("reset_reason=%d words=%d\n", (int) esp_reset_reason(), SRAM_WORDS);

    for (int i = 0; i < SRAM_WORDS; i++) {
        printf("%08x", (unsigned) snapshot[i]);

        if ((i % WORDS_PER_LINE) == WORDS_PER_LINE - 1) {
            printf("\n");
            if (((i / WORDS_PER_LINE) % LINES_PER_YIELD) == LINES_PER_YIELD - 1) {
                vTaskDelay(1);
            }
        }
    }

    printf("===SRAM_END===\n");
}
