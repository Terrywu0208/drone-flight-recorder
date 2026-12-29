# core/ring_buffer — SPSC byte ring

Responsibility: move framed records from producer to consumer without
allocation. Power-of-two capacity, head/tail indices, SPSC-safe.
Invariant: **a full buffer refuses bytes and counts them in `dropped`** —
data loss is always a number, never silent. Host-tested
(`tests/host/test_ring_buffer.c`).
