#ifndef PUF_H
#define PUF_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_log.h"
#include "psa/crypto.h"
#include "utility.h"

#define PUF_TAG "PUF"
#define PUF_CHARACTERIZATION_READOUTS 16 // power-on resets used for the stability test

// a challenge has PUF_CHALLENGE_PARTS parts, each reading stable cells from its own area
#define PUF_RESPONSE_REGION_WORDS 1024 // RTC memory the responses are read from
#define PUF_RESPONSE_REGION_BITS (PUF_RESPONSE_REGION_WORDS * 32) // 32768 candidate cells
#define PUF_CHALLENGE_PARTS 4 // the challenge splits into exactly this many parts, one per area
#define PUF_RESPONSE_BITS_PER_AREA 32 // consecutive stable cells read from each area
#define PUF_RESPONSE_BITS (PUF_CHALLENGE_PARTS * PUF_RESPONSE_BITS_PER_AREA)
#define PUF_RESPONSE_WORDS (PUF_RESPONSE_BITS / 32)
#define PUF_MIN_STABLE_PER_AREA 1024 // below this the device is rejected

typedef struct {
    uint32_t part[PUF_CHALLENGE_PARTS];
} puf_challenge_type;

typedef struct {
    uint32_t word[PUF_RESPONSE_WORDS];
} puf_response_type;

// structure for a Physical Unclonable Function (PUF)
typedef struct {
    int total_response_bits; // number of bits in a response, always PUF_RESPONSE_BITS
    int total_stable_cells; // stable cells the mask retained in the response region
    int area_size; // stable cells per area
} puf_type;

bool provision_puf(void);
bool initialize_puf(puf_type *puf);
void print_puf(const puf_type *puf);
bool query_puf(puf_type *puf, const puf_challenge_type *challenge, puf_response_type *response);
const uint32_t *puf_response_region(void);
const uint32_t *puf_response_mask(void);

void puf_challenge_from_words(puf_challenge_type *challenge, const uint32_t words[PUF_CHALLENGE_PARTS]);
void puf_challenge_from_seed(puf_challenge_type *challenge, uint32_t seed);
void puf_challenge_add_nonce(puf_challenge_type *out, const puf_challenge_type *in, int nonce);
void puf_next_challenge(puf_challenge_type *challenge, const puf_response_type *response, int nonce);
uint32_t puf_response_scalar(const puf_response_type *response);
int puf_response_distance(const puf_response_type *a, const puf_response_type *b);
bool puf_response_is_zero(const puf_response_type *response);

#endif
