/* ring_buffer — single-producer / single-consumer byte ring.
 * No dynamic allocation, no OS headers: usable from firmware and host tests.
 * A full buffer rejects the write and increments the drop counter — drops are
 * always counted, never silent (project rule: flight data loss must be visible).
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint8_t *storage;
    uint32_t capacity;      /* must be a power of two */
    volatile uint32_t head; /* write index (producer) */
    volatile uint32_t tail; /* read index (consumer) */
    uint32_t dropped;       /* bytes refused because the buffer was full */
} ring_buffer_t;

/* storage must outlive the buffer; capacity must be a power of two. */
void     ring_buffer_init(ring_buffer_t *rb, uint8_t *storage, uint32_t capacity);
uint32_t ring_buffer_write(ring_buffer_t *rb, const uint8_t *data, uint32_t len);
uint32_t ring_buffer_read(ring_buffer_t *rb, uint8_t *data, uint32_t len);
uint32_t ring_buffer_count(const ring_buffer_t *rb);
uint32_t ring_buffer_free(const ring_buffer_t *rb);
uint32_t ring_buffer_dropped(const ring_buffer_t *rb);
