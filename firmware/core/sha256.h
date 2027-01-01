/* sha256.h — SHA-256 (FIPS 180-4), streaming. Written from the
 * standard for this project; validated against the FIPS example
 * vectors and Python hashlib in the host tests. Used to hash the
 * firmware image body for the Ed25519 signature manifest — the body
 * is streamed from flash in chunks, so no full-image buffer exists. */
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t h[8];
    uint64_t total_len;
    uint8_t block[64];
    uint32_t block_len;
} sha256_ctx_t;

void sha256_init(sha256_ctx_t *ctx);
void sha256_update(sha256_ctx_t *ctx, const uint8_t *data, size_t len);
void sha256_final(sha256_ctx_t *ctx, uint8_t out[32]);
void sha256_once(const uint8_t *data, size_t len, uint8_t out[32]);
