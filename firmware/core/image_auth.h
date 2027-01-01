/* image_auth — Ed25519 authentication for firmware images (B3).
 *
 * Layout (flash_layout.h): the image body starts with the 64-byte
 * signature; the authenticated region is body[64..image_length).
 * The signature covers a 44-byte manifest:
 *   version u32le | image_length u32le | crc32_auth u32le | sha256[32]
 * where crc32_auth and sha256 are computed over the authenticated
 * region. CRC32 alone is an integrity check (it catches corruption,
 * including every power-cut case in the fault matrix); the signature
 * is the authenticity check (it catches forgery: a CRC can be
 * recomputed by anyone, a signature cannot). Both run — a body that
 * fails either is not an image this device will boot.
 *
 * The verifier is the vendored verify-only Ed25519 (third_party/
 * ed25519, zlib licence); the trusted public key is sig_pubkey.h.
 * Signing happens on the host (tools/pack_image.py); the device
 * never sees a private key.
 */
#pragma once
#include <stdint.h>
#include "flash_layout.h"

#define IMAGE_AUTH_OK 0
#define IMAGE_AUTH_ERR_SIG (-1)     /* signature did not verify */
#define IMAGE_AUTH_ERR_PARAM (-2)

/* Build the 44-byte manifest from its fields. */
void image_auth_manifest(uint32_t version, uint32_t image_length,
                         uint32_t crc32_auth, const uint8_t sha256[32],
                         uint8_t out[IMAGE_MANIFEST_SIZE]);

/* Verify an image whose body is contiguous in memory (an internal
 * flash slot). Computes both authenticated hashes over
 * body[IMAGE_AUTH_OFFSET..image_length) and verifies the signature
 * in body[0..63] against pubkey. */
int image_auth_verify(const uint8_t *body, uint32_t image_length,
                      uint32_t version, const uint8_t pubkey[32]);

/* Verify when the caller already computed the authenticated hashes
 * (e.g. the OTA installer, which streams the staged body out of the
 * SPI flash in chunks instead of holding it in memory). */
int image_auth_verify_parts(uint32_t version, uint32_t image_length,
                            uint32_t crc32_auth, const uint8_t sha256[32],
                            const uint8_t sig[IMAGE_SIG_SIZE],
                            const uint8_t pubkey[32]);
