/**
 * @file keccak256_simple.c
 * @brief Minimal Keccak-256 implementation
 *
 * Based on the Keccak reference implementation
 * Adapted for Ethereum compatibility (Keccak-256, not SHA3-256)
 */

#include "keccak256_simple.h"
#include <string.h>

#define KECCAK256_RATE 136  // 200 - (256/4) = 136 bytes
#define KECCAK256_DELIM 0x01  // Keccak delimiter (NOT 0x06 which is SHA3)

// Keccak round constants
static const uint64_t keccak_round_constants[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL,
    0x800000000000808aULL, 0x8000000080008000ULL,
    0x000000000000808bULL, 0x0000000080000001ULL,
    0x8000000080008081ULL, 0x8000000000008009ULL,
    0x000000000000008aULL, 0x0000000000000088ULL,
    0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL,
    0x8000000000008089ULL, 0x8000000000008003ULL,
    0x8000000000008002ULL, 0x8000000000000080ULL,
    0x000000000000800aULL, 0x800000008000000aULL,
    0x8000000080008081ULL, 0x8000000000008080ULL,
    0x0000000080000001ULL, 0x8000000080008008ULL
};

// Rotation offsets
static const unsigned keccak_rotations[24] = {
    1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14,
    27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44
};

// Pi lane indices
static const unsigned keccak_pi_lanes[24] = {
    10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4,
    15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1
};

// Rotate left
static inline uint64_t rotl64(uint64_t x, unsigned n) {
    return (x << n) | (x >> (64 - n));
}

// Keccak-f[1600] permutation
static void keccak_f1600(uint64_t state[25]) {
    uint64_t C[5], D[5], temp;

    for (unsigned round = 0; round < 24; round++) {
        // Theta step
        for (unsigned i = 0; i < 5; i++) {
            C[i] = state[i] ^ state[i + 5] ^ state[i + 10] ^ state[i + 15] ^ state[i + 20];
        }
        for (unsigned i = 0; i < 5; i++) {
            D[i] = C[(i + 4) % 5] ^ rotl64(C[(i + 1) % 5], 1);
        }
        for (unsigned i = 0; i < 25; i++) {
            state[i] ^= D[i % 5];
        }

        // Rho and Pi steps
        temp = state[1];
        for (unsigned i = 0; i < 24; i++) {
            unsigned j = keccak_pi_lanes[i];
            C[0] = state[j];
            state[j] = rotl64(temp, keccak_rotations[i]);
            temp = C[0];
        }

        // Chi step
        for (unsigned j = 0; j < 25; j += 5) {
            for (unsigned i = 0; i < 5; i++) {
                C[i] = state[j + i];
            }
            for (unsigned i = 0; i < 5; i++) {
                state[j + i] ^= (~C[(i + 1) % 5]) & C[(i + 2) % 5];
            }
        }

        // Iota step
        state[0] ^= keccak_round_constants[round];
    }
}

void keccak256(uint8_t output[32], const uint8_t* input, size_t input_len) {
    uint64_t state[25] = {0};  // 1600 bits = 25 * 64-bit words

    // Absorb phase
    size_t block_size = KECCAK256_RATE;
    const uint8_t* ptr = input;
    size_t remaining = input_len;

    while (remaining >= block_size) {
        // XOR input block into state
        for (size_t i = 0; i < block_size / 8; i++) {
            uint64_t word = 0;
            for (int j = 0; j < 8; j++) {
                word |= ((uint64_t)ptr[i * 8 + j]) << (j * 8);
            }
            state[i] ^= word;
        }
        keccak_f1600(state);
        ptr += block_size;
        remaining -= block_size;
    }

    // Final block with padding
    uint8_t last_block[KECCAK256_RATE] = {0};
    memcpy(last_block, ptr, remaining);
    last_block[remaining] = KECCAK256_DELIM;  // Keccak delimiter
    last_block[block_size - 1] |= 0x80;       // Padding bit

    // XOR final block into state
    for (size_t i = 0; i < block_size / 8; i++) {
        uint64_t word = 0;
        for (int j = 0; j < 8; j++) {
            word |= ((uint64_t)last_block[i * 8 + j]) << (j * 8);
        }
        state[i] ^= word;
    }
    keccak_f1600(state);

    // Squeeze phase - extract 32 bytes (256 bits)
    for (int i = 0; i < 4; i++) {  // 4 words * 8 bytes = 32 bytes
        uint64_t word = state[i];
        for (int j = 0; j < 8; j++) {
            output[i * 8 + j] = (uint8_t)(word >> (j * 8));
        }
    }
}
