# Module: core/image_auth — Ed25519 image authentication

Verifies that an image body was produced by the holder of the
project signing key — the property CRC32 cannot provide (anyone can
recompute a CRC over a tampered image; the host fault matrix proves
the signature catches exactly that case).

Format (flash_layout.h): the body starts with the 64-byte signature;
the authenticated region is body[64..image_length). The signature
covers a 44-byte manifest: `version | image_length | crc32_auth |
sha256`, both hashes computed over the authenticated region.
`image_auth_verify()` takes a memory-resident body (a flash slot);
`image_auth_verify_parts()` takes precomputed hashes for callers
that stream the body (the OTA installer reading the SPI staging
area in chunks).

Implementation: the vendored verify-only Ed25519
(firmware/third_party/ed25519, orlp/ed25519, zlib licence — see its
VENDORED.md) plus the project's own SHA-256 (core/sha256, FIPS
180-4). Validated three ways: RFC 8032 test vectors against the
vendored verifier, RFC 8032 vectors against the host signer
(tools/ed25519_sign.py reproduces the RFC signatures byte-for-byte),
and the in-simulation boot/OTA runs. The trusted public key is
firmware/include/sig_pubkey.h — currently the project's public TEST
key; a production build substitutes a real key at manufacturing
time. The private key never exists on the device.

Boot-time cost (simulated): the bootloader verifies on every boot —
SHA-256 over the body plus one Ed25519 verification. Measured in
docs/measurements/b3-signed-ota.md.
