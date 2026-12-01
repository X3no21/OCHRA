#include "puf.h"
#include <string.h>
#include "esp_attr.h"
#include "esp_system.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "psa/crypto.h"

#define PUF_NVS_NAMESPACE "puf_char"
#define PUF_NVS_KEY_RAND "rand"
#define PUF_NVS_KEY_ROR "ror"
#define PUF_NVS_KEY_COUNT "count"
#define PUF_NVS_KEY_RMASK "rmask"
#define PUF_NVS_KEY_DONE "done"

// raw SRAM start-up values, never written (RTC memory is skipped by .bss zero-init)
RTC_NOINIT_ATTR static uint32_t sram_puf_response_raw[PUF_RESPONSE_REGION_WORDS];

// kept static: too big for the attestation task's stack
static uint32_t response_region_mask[PUF_RESPONSE_REGION_WORDS];
static uint16_t response_stable_prefix[PUF_RESPONSE_REGION_WORDS + 1];

// raw reading of the response region at this boot
const uint32_t *puf_response_region(void) {
    return sram_puf_response_raw;
}

// stability mask of the response region
const uint32_t *puf_response_mask(void) {
    return response_region_mask;
}

// keeps the cells that agreed on every readout and stores the mask once
static bool finish_provisioning(const uint32_t *response_and, const uint32_t *response_or) {
    uint32_t *response_mask = (uint32_t *) malloc(PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t));

    if (response_mask == NULL) {
        ESP_LOGE(PUF_TAG, "Allocating memory to finish the PUF provisioning failed");
        return false;
    }

    int total_stable = 0;

    for (int i = 0; i < PUF_RESPONSE_REGION_WORDS; i++) {
        response_mask[i] = ~(response_and[i] ^ response_or[i]);

        for (int bit = 0; bit < 32; bit++) {
            total_stable += (int) ((response_mask[i] >> bit) & 1u);
        }
    }

    if (total_stable / PUF_CHALLENGE_PARTS < PUF_MIN_STABLE_PER_AREA) {
        ESP_LOGE(PUF_TAG, "The response region retained only %d stable cells, too few for %d addressable areas", total_stable, PUF_CHALLENGE_PARTS);
        free(response_mask);
        return false;
    }

    if (nvs_flash_erase() != ESP_OK || nvs_flash_init() != ESP_OK) {
        ESP_LOGE(PUF_TAG, "Physically erasing the NVS partition after the characterization failed");
        free(response_mask);
        return false;
    }

    nvs_handle_t nvs_handle;

    if (nvs_open(PUF_NVS_NAMESPACE, NVS_READWRITE, &nvs_handle) != ESP_OK) {
        ESP_LOGE(PUF_TAG, "Reopening the PUF NVS namespace after the erase failed");
        free(response_mask);
        return false;
    }

    bool ok = nvs_set_blob(nvs_handle, PUF_NVS_KEY_RMASK, response_mask, PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t)) == ESP_OK
              && nvs_set_u8(nvs_handle, PUF_NVS_KEY_DONE, 1) == ESP_OK
              && nvs_commit(nvs_handle) == ESP_OK;

    nvs_close(nvs_handle);
    free(response_mask);

    if (ok == false) {
        ESP_LOGE(PUF_TAG, "Persisting the stability mask failed");
        return false;
    }

    ESP_LOGI(PUF_TAG, "SRAM PUF provisioning complete after %d power-on resets: %d stable response cells (%d per area)",
             PUF_CHARACTERIZATION_READOUTS, total_stable, total_stable / PUF_CHALLENGE_PARTS);

    return true;
}

// one-time provisioning of the physical SRAM PUF across several resets
bool provision_puf(void) {
    nvs_handle_t nvs_handle;

    if (nvs_open(PUF_NVS_NAMESPACE, NVS_READWRITE, &nvs_handle) != ESP_OK) {
        ESP_LOGE(PUF_TAG, "Opening the PUF NVS namespace failed");
        return false;
    }

    uint8_t provisioned = 0;
    nvs_get_u8(nvs_handle, PUF_NVS_KEY_DONE, &provisioned);

    if (provisioned != 0) {
        nvs_close(nvs_handle);
        return true;
    }

    if (esp_reset_reason() != ESP_RST_POWERON) {
        ESP_LOGW(PUF_TAG, "SRAM PUF provisioning needs a real power-on reset (EN pin or power cycle), not a software reset; reset the device and try again");
        nvs_close(nvs_handle);
        return false;
    }

    uint32_t *response_and = (uint32_t *) malloc(PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t));
    uint32_t *response_or = (uint32_t *) malloc(PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t));

    if (response_and == NULL || response_or == NULL) {
        ESP_LOGE(PUF_TAG, "Allocating memory for the PUF characterization accumulators failed");
        free(response_and);
        free(response_or);
        nvs_close(nvs_handle);
        return false;
    }

    size_t rand_size = PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t);
    size_t ror_size = rand_size;
    uint8_t count = 0;

    esp_err_t rand_result = nvs_get_blob(nvs_handle, PUF_NVS_KEY_RAND, response_and, &rand_size);
    esp_err_t ror_result = nvs_get_blob(nvs_handle, PUF_NVS_KEY_ROR, response_or, &ror_size);
    nvs_get_u8(nvs_handle, PUF_NVS_KEY_COUNT, &count);

    if (rand_result != ESP_OK || ror_result != ESP_OK) {
        memcpy(response_and, sram_puf_response_raw, PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t));
        memcpy(response_or, sram_puf_response_raw, PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t));
    } else {
        for (int i = 0; i < PUF_RESPONSE_REGION_WORDS; i++) {
            response_and[i] &= sram_puf_response_raw[i];
            response_or[i] |= sram_puf_response_raw[i];
        }
    }

    count++;

    if (count >= PUF_CHARACTERIZATION_READOUTS) {
        nvs_close(nvs_handle);

        bool finished = finish_provisioning(response_and, response_or);

        free(response_and);
        free(response_or);

        return finished;
    }

    bool ok = nvs_set_blob(nvs_handle, PUF_NVS_KEY_RAND, response_and, PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t)) == ESP_OK
              && nvs_set_blob(nvs_handle, PUF_NVS_KEY_ROR, response_or, PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t)) == ESP_OK
              && nvs_set_u8(nvs_handle, PUF_NVS_KEY_COUNT, count) == ESP_OK
              && nvs_commit(nvs_handle) == ESP_OK;

    nvs_close(nvs_handle);
    free(response_and);
    free(response_or);

    if (ok == false) {
        ESP_LOGE(PUF_TAG, "Persisting the PUF characterization progress failed");
        return false;
    }

    ESP_LOGW(PUF_TAG, "SRAM PUF provisioning: %d/%d power-on resets done, reset again to continue", count, PUF_CHARACTERIZATION_READOUTS);

    return false;
}

// table of how many stable cells come before each word, to find the k-th one quickly
static void build_stable_prefix(puf_type *puf) {
    int running = 0;

    for (int i = 0; i < PUF_RESPONSE_REGION_WORDS; i++) {
        response_stable_prefix[i] = (uint16_t) running;

        for (int bit = 0; bit < 32; bit++) {
            running += (int) ((response_region_mask[i] >> bit) & 1u);
        }
    }

    response_stable_prefix[PUF_RESPONSE_REGION_WORDS] = (uint16_t) running;
    puf->total_stable_cells = running;
    puf->area_size = running / PUF_CHALLENGE_PARTS;
}

// bit position of the k-th stable cell
static int stable_cell_position(int k) {
    int low = 0;
    int high = PUF_RESPONSE_REGION_WORDS - 1;

    while (low < high) {
        int middle = (low + high + 1) / 2;

        if ((int) response_stable_prefix[middle] <= k) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }

    int remaining = k - (int) response_stable_prefix[low];

    for (int bit = 0; bit < 32; bit++) {
        if ((response_region_mask[low] >> bit) & 1u) {
            if (remaining == 0) {
                return low * 32 + bit;
            }

            remaining--;
        }
    }

    return -1;
}

// hashes one challenge part with its area index into a start offset inside that area
static bool challenge_part_to_offset(uint32_t part, int area, int area_size, int *offset) {
    uint8_t input[5] = {
        (uint8_t) (part >> 24), (uint8_t) (part >> 16),
        (uint8_t) (part >> 8), (uint8_t) part,
        (uint8_t) area
    };

    uint8_t digest[32];
    size_t digest_length;

    if (psa_hash_compute(PSA_ALG_SHA_256, input, sizeof(input), digest, sizeof(digest), &digest_length) != PSA_SUCCESS) {
        return false;
    }

    uint32_t value = ((uint32_t) digest[0] << 24) | ((uint32_t) digest[1] << 16)
                     | ((uint32_t) digest[2] << 8) | (uint32_t) digest[3];

    *offset = (int) (value % (uint32_t) area_size);

    return true;
}

// response = the raw stable cells each challenge part points to, 32 per area
static bool compute_puf_response(const puf_type *puf, const puf_challenge_type *challenge, puf_response_type *response) {
    if (puf->area_size <= 0) {
        ESP_LOGE(PUF_TAG, "The PUF has no addressable area, has initialize_puf been run?");
        return false;
    }

    memset(response, 0, sizeof(*response));

    for (int area = 0; area < PUF_CHALLENGE_PARTS; area++) {
        int offset;

        if (challenge_part_to_offset(challenge->part[area], area, puf->area_size, &offset) == false) {
            ESP_LOGE(PUF_TAG, "Hashing part %d of the challenge failed", area);
            return false;
        }

        int area_base = area * puf->area_size;

        for (int bit = 0; bit < PUF_RESPONSE_BITS_PER_AREA; bit++) {
            int position = stable_cell_position(area_base + ((offset + bit) % puf->area_size));

            if (position < 0) {
                ESP_LOGE(PUF_TAG, "Locating a stable cell of the response region failed");
                return false;
            }

            uint32_t cell = (sram_puf_response_raw[position / 32] >> (position % 32)) & 1u;
            response->word[area] |= cell << bit;
        }
    }

    return true;
}

// loads the stability mask stored at provisioning
bool initialize_puf(puf_type *puf) {
    if (puf == NULL) {
        ESP_LOGE(PUF_TAG, "The pointer to the PUF is null");
        return false;
    }

    nvs_handle_t nvs_handle;

    if (nvs_open(PUF_NVS_NAMESPACE, NVS_READONLY, &nvs_handle) != ESP_OK) {
        ESP_LOGE(PUF_TAG, "Opening the PUF NVS namespace failed (has provision_puf been run?)");
        return false;
    }

    size_t response_mask_size = sizeof(response_region_mask);
    esp_err_t mask_result = nvs_get_blob(nvs_handle, PUF_NVS_KEY_RMASK, response_region_mask, &response_mask_size);

    nvs_close(nvs_handle);

    if (mask_result != ESP_OK) {
        ESP_LOGE(PUF_TAG, "Reading the stability mask failed");
        return false;
    }

    puf->total_response_bits = PUF_RESPONSE_BITS;
    build_stable_prefix(puf);

    if (puf->area_size < PUF_MIN_STABLE_PER_AREA) {
        ESP_LOGE(PUF_TAG, "The response region offers only %d stable cells per area", puf->area_size);
        return false;
    }

    return true;
}

void print_puf(const puf_type *puf) {
    if (puf == NULL) {
        ESP_LOGE(PUF_TAG, "The pointer to the PUF is null");
        return;
    }

    printf("PUF (Physical Unclonable Function):\n");
    printf(" - Number of bits in a response: %d\n", puf->total_response_bits);
    printf(" - Stable cells in the response region: %d (%d per area)\n", puf->total_stable_cells, puf->area_size);
}

// returns the PUF response to challenge
bool query_puf(puf_type *puf, const puf_challenge_type *challenge, puf_response_type *response) {
    if (puf == NULL || challenge == NULL || response == NULL) {
        ESP_LOGE(PUF_TAG, "A pointer passed to the PUF query is null");
        return false;
    }

    return compute_puf_response(puf, challenge, response);
}

// builds a challenge from raw words
void puf_challenge_from_words(puf_challenge_type *challenge, const uint32_t words[PUF_CHALLENGE_PARTS]) {
    for (int i = 0; i < PUF_CHALLENGE_PARTS; i++) {
        challenge->part[i] = words[i];
    }
}

// expands a 32-bit seed into a full challenge
void puf_challenge_from_seed(puf_challenge_type *challenge, uint32_t seed) {
    for (int i = 0; i < PUF_CHALLENGE_PARTS; i++) {
        challenge->part[i] = seed + (uint32_t) (0x9E3779B9u * (uint32_t) (i + 1));
    }
}

// mixes the nonce into every part of the challenge
void puf_challenge_add_nonce(puf_challenge_type *out, const puf_challenge_type *in, int nonce) {
    for (int i = 0; i < PUF_CHALLENGE_PARTS; i++) {
        out->part[i] = in->part[i] + (uint32_t) nonce;
    }
}

// next challenge of the random walk, from the last response
void puf_next_challenge(puf_challenge_type *challenge, const puf_response_type *response, int nonce) {
    for (int i = 0; i < PUF_CHALLENGE_PARTS; i++) {
        challenge->part[i] = response->word[i] + (uint32_t) nonce;
    }
}

// folds a response into the 32-bit seed of the walk
uint32_t puf_response_scalar(const puf_response_type *response) {
    uint32_t folded = 0;

    for (int i = 0; i < PUF_RESPONSE_WORDS; i++) {
        folded ^= response->word[i];
    }

    return folded;
}


// true for the all-zero placeholder of an unfilled slot
bool puf_response_is_zero(const puf_response_type *response) {
    for (int i = 0; i < PUF_RESPONSE_WORDS; i++) {
        if (response->word[i] != 0) {
            return false;
        }
    }

    return true;
}

// Hamming distance between two responses
int puf_response_distance(const puf_response_type *a, const puf_response_type *b) {
    int distance = 0;

    for (int i = 0; i < PUF_RESPONSE_WORDS; i++) {
        uint32_t difference = a->word[i] ^ b->word[i];

        while (difference != 0) {
            distance += (int) (difference & 1u);
            difference >>= 1;
        }
    }

    return distance;
}
