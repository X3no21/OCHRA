#ifndef TASK_H
#define TASK_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "attestation.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "memory.h"
#include "puf.h"
#include "resource.h"
#include "tcp.h"
#include <unistd.h>
#include "utility.h"

#define TASK_TAG "TASK"

// set while run_attestation is computing (used by workload.c)
extern volatile bool attestation_running;
// set during any protocol work, cleared only while waiting between rounds (used by workload.c)
extern volatile bool protocol_busy;

void attestation_task(void *pvParameters);

#endif
