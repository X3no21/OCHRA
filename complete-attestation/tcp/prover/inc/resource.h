#ifndef RESOURCE_H
#define RESOURCE_H

#include <stdint.h>
#include <stdlib.h>

#include "puf.h"

void release_attestation_resources(puf_response_type *responses, uint8_t *final_hash);

#endif
