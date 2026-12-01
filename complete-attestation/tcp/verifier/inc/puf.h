#ifndef PUF_H
#define PUF_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "utility.h"

// must match the Prover's puf.h
#define PUF_RESPONSE_REGION_WORDS 1024 // 4 KB of the Prover's RTC slow memory, imaged once at enrollment
#define PUF_RESPONSE_REGION_BITS (PUF_RESPONSE_REGION_WORDS * 32)
#define PUF_CHALLENGE_PARTS 4
#define PUF_RESPONSE_BITS_PER_AREA 32
#define PUF_RESPONSE_BITS (PUF_CHALLENGE_PARTS * PUF_RESPONSE_BITS_PER_AREA)
#define PUF_RESPONSE_WORDS (PUF_RESPONSE_BITS / 32)

// max bit errors per response: 24/128 tolerates BER up to 6.6%, false accept 2.3e-10 per round
#define PUF_RESPONSE_MAX_ERRORS 24

typedef struct {
    uint32_t part[PUF_CHALLENGE_PARTS];
} puf_challenge_type;

typedef struct {
    uint32_t word[PUF_RESPONSE_WORDS];
} puf_response_type;

// structure for a Physical Unclonable Function (PUF)
typedef struct {
    int total_response_bits; // number of bits in a response, always PUF_RESPONSE_BITS
    uint32_t response_region[PUF_RESPONSE_REGION_WORDS]; // reference reading taken at enrollment
    uint32_t response_mask[PUF_RESPONSE_REGION_WORDS]; // which cells of that region the stability test retained
    uint16_t stable_prefix[PUF_RESPONSE_REGION_WORDS + 1];
    int total_stable_cells; // stable cells the mask retained in the response region
    int area_size; // stable cells per area
} puf_type;

bool import_puf_model(puf_type *puf, const uint32_t response_region[PUF_RESPONSE_REGION_WORDS], const uint32_t response_mask[PUF_RESPONSE_REGION_WORDS]);
void print_puf(const puf_type *puf);
bool query_puf(puf_type *puf, const puf_challenge_type *challenge, puf_response_type *response);

void puf_challenge_from_words(puf_challenge_type *challenge, const uint32_t words[PUF_CHALLENGE_PARTS]);
void puf_challenge_from_seed(puf_challenge_type *challenge, uint32_t seed);
void puf_challenge_add_nonce(puf_challenge_type *out, const puf_challenge_type *in, int nonce);
void puf_next_challenge(puf_challenge_type *challenge, const puf_response_type *response, int nonce);
uint32_t puf_response_scalar(const puf_response_type *response);
int puf_response_distance(const puf_response_type *a, const puf_response_type *b);
bool puf_response_is_zero(const puf_response_type *response);

#endif
