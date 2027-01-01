/* image_auth.c — see image_auth.h. */
#include "image_auth.h"
#include "crc.h"
#include "sha256.h"
#include "ed25519.h"
#include <string.h>

void image_auth_manifest(uint32_t version, uint32_t image_length,
                         uint32_t crc32_auth, const uint8_t sha256[32],
                         uint8_t out[IMAGE_MANIFEST_SIZE])
{
    memcpy(out + 0, &version, 4);
    memcpy(out + 4, &image_length, 4);
    memcpy(out + 8, &crc32_auth, 4);
    memcpy(out + 12, sha256, 32);
}

int image_auth_verify_parts(uint32_t version, uint32_t image_length,
                            uint32_t crc32_auth, const uint8_t sha256[32],
                            const uint8_t sig[IMAGE_SIG_SIZE],
                            const uint8_t pubkey[32])
{
    uint8_t manifest[IMAGE_MANIFEST_SIZE];
    image_auth_manifest(version, image_length, crc32_auth, sha256, manifest);
    return ed25519_verify(sig, manifest, IMAGE_MANIFEST_SIZE, pubkey)
               ? IMAGE_AUTH_OK
               : IMAGE_AUTH_ERR_SIG;
}

int image_auth_verify(const uint8_t *body, uint32_t image_length,
                      uint32_t version, const uint8_t pubkey[32])
{
    if (body == 0 || image_length <= IMAGE_AUTH_OFFSET ||
        image_length > IMAGE_MAX_SIZE)
        return IMAGE_AUTH_ERR_PARAM;
    const uint8_t *auth = body + IMAGE_AUTH_OFFSET;
    uint32_t auth_len = image_length - IMAGE_AUTH_OFFSET;
    uint32_t crc_auth = crc32_ieee(auth, auth_len);
    uint8_t sha[32];
    sha256_once(auth, auth_len, sha);
    return image_auth_verify_parts(version, image_length, crc_auth, sha,
                                   body, pubkey);
}
