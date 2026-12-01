#include "resource.h"

// frees the responses and the final hash
void release_attestation_resources(puf_response_type *responses, uint8_t *final_hash) {
    if (responses != NULL) {
        free(responses);
    }

    if (final_hash != NULL) {
        free(final_hash);
    }
}
