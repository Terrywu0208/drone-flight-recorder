#!/usr/bin/env python3
"""ed25519_sign.py — pure-Python Ed25519 signing for the host tools.

A direct implementation of RFC 8032 sections 5.1 and 6.1 using only
hashlib. It exists so image signing needs no third-party packages;
it is validated byte-for-byte against the RFC 8032 test vectors
(see tools/test_ed25519_sign.py) and cross-checked against the
vendored C verifier used by the firmware.

This is a HOST tool. The private key it consumes must never reach
the device; the firmware contains only the public key and a
verify-only implementation.
"""
import hashlib

_B = 256
_Q = 2 ** 255 - 19
_L = 2 ** 252 + 27742317777372353535851937790883648493


def _H(m):
    return hashlib.sha512(m).digest()


def _expmod(b, e, m):
    return pow(b, e, m)


def _inv(x):
    return pow(x, _Q - 2, _Q)


_D = (-121665 * _inv(121666)) % _Q
_I = _expmod(2, (_Q - 1) // 4, _Q)


def _xrecover(y):
    xx = (y * y - 1) * _inv(_D * y * y + 1)
    x = _expmod(xx, (_Q + 3) // 8, _Q)
    if (x * x - xx) % _Q != 0:
        x = (x * _I) % _Q
    if x % 2 != 0:
        x = _Q - x
    return x


_BY = (4 * _inv(5)) % _Q
_BX = _xrecover(_BY)
_BP = [_BX % _Q, _BY % _Q]


def _edwards(P, Q):
    x1, y1 = P
    x2, y2 = Q
    denom = _inv(1 + _D * x1 * x2 * y1 * y2)
    x3 = (x1 * y2 + x2 * y1) * denom
    denom2 = _inv(1 - _D * x1 * x2 * y1 * y2)
    y3 = (y1 * y2 + x1 * x2) * denom2
    return [x3 % _Q, y3 % _Q]


def _scalarmult(P, e):
    if e == 0:
        return [0, 1]
    Q = _scalarmult(P, e // 2)
    Q = _edwards(Q, Q)
    if e & 1:
        Q = _edwards(Q, P)
    return Q


def _encodeint(y):
    bits = [(y >> i) & 1 for i in range(_B)]
    return bytes(sum(bits[i * 8 + j] << j for j in range(8)) for i in range(_B // 8))


def _encodepoint(P):
    x, y = P
    bits = [(y >> i) & 1 for i in range(_B - 1)] + [x & 1]
    return bytes(sum(bits[i * 8 + j] << j for j in range(8)) for i in range(_B // 8))


def _bit(h, i):
    return (h[i // 8] >> (i % 8)) & 1


def _hint(m):
    h = _H(m)
    return sum(2 ** i * _bit(h, i) for i in range(2 * _B))


def publickey(seed32):
    """Derive the 32-byte public key from a 32-byte seed (RFC 8032 5.1.5)."""
    h = _H(seed32)
    a = 2 ** (_B - 2) + sum(2 ** i * _bit(h, i) for i in range(3, _B - 2))
    A = _scalarmult(_BP, a)
    return _encodepoint(A)


def sign(seed32, msg):
    """Produce the 64-byte Ed25519 signature of msg (RFC 8032 5.1.6)."""
    h = _H(seed32)
    a = 2 ** (_B - 2) + sum(2 ** i * _bit(h, i) for i in range(3, _B - 2))
    pk = publickey(seed32)
    r = _hint(h[_B // 8:_B // 4] + msg)
    R = _scalarmult(_BP, r)
    S = (r + _hint(_encodepoint(R) + pk + msg) * a) % _L
    return _encodepoint(R) + _encodeint(S)
