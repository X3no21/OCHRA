#ifndef RESOURCE_H
#define RESOURCE_H

#include <stdint.h>
#include <stdlib.h>

#include "memory.h"
#include "puf.h"
#include <unistd.h>

void release_attestation_resources(puf_response_type *local_responses, puf_response_type *remote_responses, uint8_t *local_final_hash, uint8_t *remote_final_hash);
void release_puf_and_memory_resources(puf_type *puf, memory_type *memory);

#endif
