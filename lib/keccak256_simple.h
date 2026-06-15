/**
 * @file keccak256_simple.h
 * @brief Minimal Keccak-256 implementation for Ethereum compatibility
 *
 * This is a simplified single-header implementation of Keccak-256
 * (NOT SHA3-256, which is different due to padding differences)
 *
 * Based on the Keccak reference implementation.
 * Public domain / CC0.
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <string.h>

/**
 * @brief Compute Keccak-256 hash (Ethereum-compatible)
 * @param output Output buffer (must be 32 bytes)
 * @param input Input data to hash
 * @param input_len Length of input data in bytes
 */
void keccak256(uint8_t output[32], const uint8_t* input, size_t input_len);

#ifdef __cplusplus
}
#endif
