/* ota_core (B3 staged + signed): happy path, CRC/signature/downgrade
 * rejection, truncation, overflow — and the N=50 power-cut matrix.
 *
 * Bodies are signed in-test with the vendored Ed25519 signing half
 * (host tests only — the firmware links verify-only) using the
 * project's public TEST key, the same key sig_pubkey.h trusts.
 *
 * The matrix arms the torn-write budget to kill one internal-flash
 * program operation during finish()'s copy/commit phase (staging
 * writes go to the fake stage and cannot brick anything by
 * construction), then re-derives the boot decision exactly as the
 * bootloader would — header + CRC + signature + version floor, with
 * fallback — and asserts the device boots the OLD image. */
#include "unity.h"
#include "flash_if.h"
#include "boot_config.h"
#include "ota_core.h"
#include "flash_layout.h"
#include "image_auth.h"
#include "sig_pubkey.h"
#include "crc.h"
#include "sha256.h"
#include "ed25519.h"
#include <string.h>

/* The project test seed (tools/test_keys/test_key.json — a public
 * fixture, derivable from a constant string by design). */
static const uint8_t TEST_SEED[32] = {
    0x8d, 0xd4, 0xfb, 0xa1, 0x45, 0xf2, 0x59, 0xee, 0x34, 0xd1, 0x82, 0x9a,
    0xb8, 0x50, 0xe4, 0xcf, 0xf8, 0x69, 0x1f, 0x6c, 0x8b, 0x55, 0xee, 0x3f,
    0x71, 0x8f, 0x2d, 0xba, 0x7d, 0xad, 0xc2, 0x56
};
static uint8_t s_sk[64], s_pk[32];

static uint8_t s_flash[0x100000];
static uint8_t s_stage_mem[0x100000];
static uint8_t s_body[4096];

#define BODY_LEN 2048u

/* ---- fake SPI NOR stage: AND-program, 4 KiB erase ---- */
static int stage_erase(void *ctx, uint32_t addr, uint32_t len)
{
    (void)ctx;
    uint32_t start = addr & ~0xFFFu, end = addr + len;
    for (uint32_t a = start; a < end; a += 0x1000)
        memset(s_stage_mem + a, 0xFF, 0x1000);
    return 0;
}
static int stage_program(void *ctx, uint32_t addr, const uint8_t *data, uint32_t len)
{
    (void)ctx;
    for (uint32_t i = 0; i < len; i++) s_stage_mem[addr + i] &= data[i];
    return 0;
}
static int stage_read(void *ctx, uint32_t addr, uint8_t *buf, uint32_t len)
{
    (void)ctx;
    memcpy(buf, s_stage_mem + addr, len);
    return 0;
}
static void bind_stage(void)
{
    ota_stage_t stage = { 0, stage_erase, stage_program, stage_read };
    ota_core_bind_stage(&stage);
    memset(s_stage_mem, 0xFF, sizeof s_stage_mem);
}

/* Build a signed body in s_body: pattern bytes, signature over the
 * manifest in body[0..63]. Returns the full-body CRC32. */
static uint32_t make_signed_body(uint32_t version, const uint8_t *seed)
{
    for (uint32_t i = 0; i < BODY_LEN; i++) s_body[i] = (uint8_t)(0xA5u ^ (i * 3u));
    memset(s_body, 0, 96);   /* signature slot + pad start zeroed */
    const uint8_t *auth = s_body + IMAGE_AUTH_OFFSET;
    uint32_t auth_len = BODY_LEN - IMAGE_AUTH_OFFSET;
    uint8_t sha[32];
    sha256_once(auth, auth_len, sha);
    uint8_t manifest[IMAGE_MANIFEST_SIZE];
    image_auth_manifest(version, BODY_LEN, crc32_ieee(auth, auth_len), sha, manifest);
    uint8_t pk[32], sk[64];
    ed25519_create_keypair(pk, sk, seed);
    ed25519_sign(s_body, manifest, IMAGE_MANIFEST_SIZE, pk, sk);
    return crc32_ieee(s_body, BODY_LEN);
}

static void seed_active_a_v(uint32_t version)
{
    flash_if_host_bind(s_flash);
    bind_stage();
    ed25519_create_keypair(s_pk, s_sk, TEST_SEED);
    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t c;
    memset(&c, 0, sizeof c);
    c.pending_slot = CONFIG_PENDING_NONE;
    boot_config_save(&st, &c);
    /* slot A: valid signed image, version 0x000100, 512-byte body */
    static uint8_t abody[512];
    for (uint32_t i = 0; i < sizeof abody; i++) abody[i] = (uint8_t)(i * 7u + 1u);
    memset(abody, 0, 96);
    const uint8_t *auth = abody + IMAGE_AUTH_OFFSET;
    uint8_t sha[32];
    sha256_once(auth, sizeof abody - IMAGE_AUTH_OFFSET, sha);
    uint8_t manifest[IMAGE_MANIFEST_SIZE];
    image_auth_manifest(version, sizeof abody, crc32_ieee(auth, sizeof abody - IMAGE_AUTH_OFFSET), sha, manifest);
    ed25519_sign(abody, manifest, IMAGE_MANIFEST_SIZE, s_pk, s_sk);
    image_header_t h;
    memset(&h, 0, sizeof h);
    h.magic = IMAGE_MAGIC; h.version = version; h.image_length = sizeof abody;
    h.image_crc32 = crc32_ieee(abody, sizeof abody);
    memcpy(s_flash + (SLOT_A_ADDR - FLASH_BASE) + IMAGE_HEADER_SIZE, abody, sizeof abody);
    memcpy(s_flash + (SLOT_A_ADDR - FLASH_BASE), &h, sizeof h);
}

static void seed_active_a(void) { seed_active_a_v(0x000100); }

/* The bootloader's validation, mirrored (header + CRC + signature +
 * version floor). */
static int image_valid(int slot)
{
    boot_config_state_t st;
    boot_config_load(&st);
    uint32_t base = (slot == 0 ? SLOT_A_ADDR : SLOT_B_ADDR) - FLASH_BASE;
    const image_header_t *h = (const image_header_t *)(s_flash + base);
    if (h->magic != IMAGE_MAGIC) return 0;
    if (h->image_length == 0 || h->image_length > IMAGE_MAX_SIZE - IMAGE_HEADER_SIZE) return 0;
    const uint8_t *body = s_flash + base + IMAGE_HEADER_SIZE;
    if (crc32_ieee(body, h->image_length) != h->image_crc32) return 0;
    if (h->version < st.page.min_version) return 0;
    return image_auth_verify(body, h->image_length, h->version, SIG_PUBKEY) == IMAGE_AUTH_OK;
}

static int boot_decision(void)
{
    boot_config_state_t st;
    boot_config_load(&st);
    int target = st.page.pending_slot != CONFIG_PENDING_NONE
                 ? st.page.pending_slot : st.page.active_slot;
    if (image_valid(target)) return target;
    if (image_valid(1 - target)) return 1 - target;
    return -1;   /* brick */
}

static void test_happy_path(void)
{
    seed_active_a();
    uint32_t crc = make_signed_body(0x000200, TEST_SEED);
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc, 0x000200, 0));
    TEST_ASSERT_EQUAL(1, o.target_slot);
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, 1000));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body + 1000, BODY_LEN - 1000));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_finish(&o));
    TEST_ASSERT_TRUE(image_valid(1));
    TEST_ASSERT_EQUAL(1, boot_decision());   /* pending B boots */
    boot_config_state_t st;
    boot_config_load(&st);
    TEST_ASSERT_EQUAL(1, st.page.pending_slot);
}

static void test_bad_crc_never_boots(void)
{
    seed_active_a();
    make_signed_body(0x000200, TEST_SEED);
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, 0xDEADBEEF, 0x000200, 0));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, BODY_LEN));
    TEST_ASSERT_EQUAL(OTA_ERR_CRC, ota_core_finish(&o));
    TEST_ASSERT_FALSE(image_valid(1));
    TEST_ASSERT_EQUAL(0, boot_decision());
}

/* Attacker model: flip a byte in the authenticated region and fix
 * the (public) CRC32 to match. CRC passes; the signature must not. */
static void test_tampered_body_signature_rejected(void)
{
    seed_active_a();
    make_signed_body(0x000200, TEST_SEED);
    s_body[500] ^= 0x01;
    uint32_t crc = crc32_ieee(s_body, BODY_LEN);   /* recomputed, as an attacker would */
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc, 0x000200, 0));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, BODY_LEN));
    TEST_ASSERT_EQUAL(OTA_ERR_SIG, ota_core_finish(&o));
    TEST_ASSERT_FALSE(image_valid(1));
    TEST_ASSERT_EQUAL(0, boot_decision());
}

static void test_wrong_key_rejected(void)
{
    seed_active_a();
    static const uint8_t other_seed[32] = { 1, 2, 3, 4 };
    uint32_t crc = make_signed_body(0x000200, other_seed);
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc, 0x000200, 0));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, BODY_LEN));
    TEST_ASSERT_EQUAL(OTA_ERR_SIG, ota_core_finish(&o));
    TEST_ASSERT_EQUAL(0, boot_decision());
}

static void test_unsigned_rejected(void)
{
    seed_active_a();
    uint32_t crc = make_signed_body(0x000200, TEST_SEED);
    memset(s_body, 0, IMAGE_SIG_SIZE);              /* signature stripped */
    crc = crc32_ieee(s_body, BODY_LEN);
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc, 0x000200, 0));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, BODY_LEN));
    TEST_ASSERT_EQUAL(OTA_ERR_SIG, ota_core_finish(&o));
    TEST_ASSERT_EQUAL(0, boot_decision());
}

static void test_downgrade_rejected(void)
{
    /* The real flow: the device runs a confirmed 0.2.0 (floor is
     * 0x000200), and a validly signed 0.1.0 image is offered. */
    seed_active_a_v(0x000200);
    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t c = st.page;
    c.min_version = 0x000200;
    TEST_ASSERT_EQUAL(0, boot_config_save(&st, &c));
    uint32_t crc = make_signed_body(0x000100, TEST_SEED);   /* validly signed, but old */
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_ERR_DOWNGRADE, ota_core_begin(&o, BODY_LEN, crc, 0x000100, 0));
    TEST_ASSERT_EQUAL(0, boot_decision());
}

static void test_truncated_and_overflow(void)
{
    seed_active_a();
    uint32_t crc = make_signed_body(0x000200, TEST_SEED);
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc, 0x000200, 0));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, 100));
    TEST_ASSERT_EQUAL(OTA_ERR_SIZE, ota_core_finish(&o));
    TEST_ASSERT_EQUAL(OTA_ERR_OVERFLOW, ota_core_write(&o, s_body, BODY_LEN));
    ota_core_abort(&o);
    TEST_ASSERT_EQUAL(0, boot_decision());
}

/* One matrix case: arm the torn budget to kill byte `at_byte`
 * (0-based) of the finish-phase internal-flash program stream:
 * copy (BODY_LEN) -> header (32) -> config (20). The budget counts
 * program bytes from the moment finish() starts touching internal
 * flash; staging traffic never reaches flash_if. */
static void run_cut_case(uint32_t at_byte, uint32_t chunk)
{
    seed_active_a();
    uint32_t crc = make_signed_body(0x000200, TEST_SEED);
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc, 0x000200, 0));
    uint32_t off = 0;
    while (off < BODY_LEN) {
        uint32_t n = BODY_LEN - off;
        if (n > chunk) n = chunk;
        TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body + off, n));
        off += n;
    }
    flash_if_fault_torn_after((int32_t)at_byte);
    (void)ota_core_finish(&o);
    flash_if_fault_torn_after(-1);
    TEST_ASSERT_EQUAL(0, boot_decision());   /* old image, always */
}

static void test_cut_matrix(void)
{
    static const uint32_t chunks[5] = { 1, 7, 64, 256, 2048 };
    int cases = 0;
    for (int ci = 0; ci < 5; ci++) {
        run_cut_case(0, chunks[ci]); cases++;                          /* first copy byte */
        run_cut_case(BODY_LEN / 4, chunks[ci]); cases++;               /* copy 25% */
        run_cut_case(BODY_LEN / 2, chunks[ci]); cases++;               /* copy 50% */
        run_cut_case(BODY_LEN * 3 / 4, chunks[ci]); cases++;           /* copy 75% */
        run_cut_case(BODY_LEN - 1, chunks[ci]); cases++;               /* last copy byte */
        run_cut_case(BODY_LEN, chunks[ci]); cases++;                   /* first header byte */
        run_cut_case(BODY_LEN + 31, chunks[ci]); cases++;              /* last header byte */
        run_cut_case(BODY_LEN + 32, chunks[ci]); cases++;              /* first config byte */
        run_cut_case(BODY_LEN + 32 + 10, chunks[ci]); cases++;         /* config body mid */
        run_cut_case(BODY_LEN + 32 + 19, chunks[ci]); cases++;        /* config CRC last byte */
    }
    TEST_ASSERT_EQUAL(50, cases);
}

void suite_ota(void)
{
    RUN_TEST(test_happy_path);
    RUN_TEST(test_bad_crc_never_boots);
    RUN_TEST(test_tampered_body_signature_rejected);
    RUN_TEST(test_wrong_key_rejected);
    RUN_TEST(test_unsigned_rejected);
    RUN_TEST(test_downgrade_rejected);
    RUN_TEST(test_truncated_and_overflow);
    RUN_TEST(test_cut_matrix);
}
