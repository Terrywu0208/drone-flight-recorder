# Vendored: orlp/ed25519

Source: https://github.com/orlp/ed25519 (master, fetched 2027-01-01),
a portable Ed25519 implementation derived from SUPERCOP ref10,
released under the zlib licence (see license.txt in this directory).

Files vendored verbatim: ed25519.h, verify.c, sign.c, keypair.c,
seed.c, ge.c/h, fe.c/h, sc.c/h, sha512.c/h, fixedint.h,
precomp_data.h. (add_scalar.c and key_exchange.c were not taken —
nothing in this project uses them.)

How it is used:
- Firmware (bootloader + app) links ONLY the verify subset:
  verify.c, ge.c, fe.c, sc.c, sha512.c. The device verifies
  signatures; it never signs, and no private key material is ever
  present in a firmware image.
- The signing half (sign.c, keypair.c, seed.c) is linked only by
  the host unit tests, which sign fixture images with the project's
  public test key.

Validation: the vendored verifier was checked against the RFC 8032
section 7.1 test vectors (TEST 1/2/3 verify; tampered signatures
and wrong keys rejected) before integration — see
docs/measurements/b3-signed-ota.md.
