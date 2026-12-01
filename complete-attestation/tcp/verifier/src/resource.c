#include "resource.h"

// frees the responses and the final hash
void release_attestation_resources(puf_response_type *local_responses, puf_response_type *remote_responses, uint8_t *local_final_hash, uint8_t *remote_final_hash) {
    if (local_responses != NULL) {
        free(local_responses);
    }

    if (remote_responses != NULL) {
        free(remote_responses);
    }

    if (local_final_hash != NULL) {
        free(local_final_hash);
    }

    if (remote_final_hash != NULL) {
        free(remote_final_hash);
    }
}

// frees the PUF and the memory
void release_puf_and_memory_resources(puf_type *puf, memory_type *memory) {
    if (memory != NULL && memory->fd >= 0) {
        close(memory->fd);
    }
}
