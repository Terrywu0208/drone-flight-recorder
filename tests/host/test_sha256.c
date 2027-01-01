/* Host tests for the SHA-256 implementation: FIPS 180-4 example
 * vectors plus a chunked-streaming equivalence check (the OTA
 * verifier feeds the image in flash-read chunks, so update() must
 * be chunk-boundary invariant). */
#include "unity.h"
#include "sha256.h"
#include <string.h>

static void hex32(const uint8_t in[32], char out[65])
{
    static const char *h = "0123456789abcdef";
    for (int i = 0; i < 32; i++) { out[2*i] = h[in[i] >> 4]; out[2*i+1] = h[in[i] & 15]; }
    out[64] = 0;
}

static void check(const char *msg, const char *want)
{
    uint8_t digest[32]; char got[65];
    sha256_once((const uint8_t *)msg, strlen(msg), digest);
    hex32(digest, got);
    TEST_ASSERT_EQUAL_STRING(want, got);
}

void test_sha256_fips_vectors(void)
{
    check("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    check("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    check("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

void test_sha256_streaming_chunk_invariance(void)
{
    static uint8_t data[10000];
    uint32_t x = 0x12345678u;
    for (uint32_t i = 0; i < sizeof data; i++) { x = x * 1664525u + 1013904223u; data[i] = (uint8_t)(x >> 24); }
    uint8_t want[32], got[32];
    sha256_once(data, sizeof data, want);
    const uint32_t chunks[] = { 1, 63, 64, 65, 1000 };
    for (unsigned c = 0; c < sizeof chunks / sizeof chunks[0]; c++) {
        sha256_ctx_t ctx;
        sha256_init(&ctx);
        uint32_t off = 0;
        while (off < sizeof data) {
            uint32_t n = chunks[c];
            if (n > sizeof data - off) n = sizeof data - off;
            sha256_update(&ctx, data + off, n);
            off += n;
        }
        sha256_final(&ctx, got);
        TEST_ASSERT_EQUAL_MEMORY(want, got, 32);
    }
}

void suite_sha256(void)
{
    RUN_TEST(test_sha256_fips_vectors);
    RUN_TEST(test_sha256_streaming_chunk_invariance);
}
