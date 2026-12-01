#include "puf.h"
#include <string.h>
#include <openssl/evp.h>
#include <openssl/sha.h>

// table of how many stable cells come before each word, to find the k-th one quickly
static void build_stable_prefix(puf_type *puf) {
    int running = 0;

    for (int i = 0; i < PUF_RESPONSE_REGION_WORDS; i++) {
        puf->stable_prefix[i] = (uint16_t) running;

        for (int bit = 0; bit < 32; bit++) {
            running += (int) ((puf->response_mask[i] >> bit) & 1u);
        }
    }

    puf->stable_prefix[PUF_RESPONSE_REGION_WORDS] = (uint16_t) running;
    puf->total_stable_cells = running;
    puf->area_size = running / PUF_CHALLENGE_PARTS;
}

// bit position of the k-th stable cell
static int stable_cell_position(const puf_type *puf, int k) {
    int low = 0;
    int high = PUF_RESPONSE_REGION_WORDS - 1;

    while (low < high) {
        int middle = (low + high + 1) / 2;

        if ((int) puf->stable_prefix[middle] <= k) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }

    int remaining = k - (int) puf->stable_prefix[low];

    for (int bit = 0; bit < 32; bit++) {
        if ((puf->response_mask[low] >> bit) & 1u) {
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

    uint8_t digest[SHA256_DIGEST_LENGTH];

    if (SHA256(input, sizeof(input), digest) == NULL) {
        return false;
    }

    uint32_t value = ((uint32_t) digest[0] << 24) | ((uint32_t) digest[1] << 16)
                     | ((uint32_t) digest[2] << 8) | (uint32_t) digest[3];

    *offset = (int) (value % (uint32_t) area_size);

    return true;
}

// predicts the Prover's response from the image captured at enrollment
bool query_puf(puf_type *puf, const puf_challenge_type *challenge, puf_response_type *response) {
    if (puf == NULL || challenge == NULL || response == NULL) {
        fprintf(stderr, "A pointer passed to the PUF query is null\n");
        return false;
    }

    int area_size = puf->area_size;

    if (area_size <= 0) {
        fprintf(stderr, "The PUF model has no addressable area, has import_puf_model been run?\n");
        return false;
    }

    memset(response, 0, sizeof(*response));

    for (int area = 0; area < PUF_CHALLENGE_PARTS; area++) {
        int offset;

        if (challenge_part_to_offset(challenge->part[area], area, area_size, &offset) == false) {
            fprintf(stderr, "Hashing part %d of the challenge failed\n", area);
            return false;
        }

        int area_base = area * area_size;

        for (int bit = 0; bit < PUF_RESPONSE_BITS_PER_AREA; bit++) {
            int position = stable_cell_position(puf, area_base + ((offset + bit) % area_size));

            if (position < 0) {
                fprintf(stderr, "Locating a stable cell of the response region failed\n");
                return false;
            }

            uint32_t cell = (puf->response_region[position / 32] >> (position % 32)) & 1u;
            response->word[area] |= cell << bit;
        }
    }

    return true;
}

// loads the PUF model captured during enrollment
bool import_puf_model(puf_type *puf, const uint32_t response_region[PUF_RESPONSE_REGION_WORDS], const uint32_t response_mask[PUF_RESPONSE_REGION_WORDS]) {
    if (puf == NULL || response_region == NULL || response_mask == NULL) {
        fprintf(stderr, "One of the provided pointers is null\n");
        return false;
    }

    puf->total_response_bits = PUF_RESPONSE_BITS;
    memcpy(puf->response_region, response_region, sizeof(puf->response_region));
    memcpy(puf->response_mask, response_mask, sizeof(puf->response_mask));

    build_stable_prefix(puf);

    if (puf->area_size <= 0) {
        fprintf(stderr, "The imported response region retained no stable cells\n");
        return false;
    }

    return true;
}

void print_puf(const puf_type *puf) {
    if (puf == NULL) {
        fprintf(stderr, "The pointer to the PUF is null\n");
        return;
    }

    printf("PUF (Physical Unclonable Function):\n");
    printf(" - Number of bits in a response: %d\n", puf->total_response_bits);
    printf(" - Stable cells in the response region: %d (%d per area)\n", puf->total_stable_cells, puf->area_size);
    printf(" - Errors tolerated per response: %d of %d\n", PUF_RESPONSE_MAX_ERRORS, PUF_RESPONSE_BITS);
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

// true for the all-zero placeholder of an unfilled slot
bool puf_response_is_zero(const puf_response_type *response) {
    for (int i = 0; i < PUF_RESPONSE_WORDS; i++) {
        if (response->word[i] != 0) {
            return false;
        }
    }

    return true;
}
