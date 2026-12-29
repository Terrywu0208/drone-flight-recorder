#include "ring_buffer.h"

void ring_buffer_init(ring_buffer_t *rb, uint8_t *storage, uint32_t capacity)
{
    rb->storage = storage;
    rb->capacity = capacity;
    rb->head = 0;
    rb->tail = 0;
    rb->dropped = 0;
}

uint32_t ring_buffer_count(const ring_buffer_t *rb)
{
    return rb->head - rb->tail;
}

uint32_t ring_buffer_free(const ring_buffer_t *rb)
{
    return rb->capacity - ring_buffer_count(rb);
}

uint32_t ring_buffer_write(ring_buffer_t *rb, const uint8_t *data, uint32_t len)
{
    uint32_t mask = rb->capacity - 1;
    uint32_t written = 0;
    while (written < len) {
        if (ring_buffer_count(rb) >= rb->capacity) {
            rb->dropped += (len - written);
            break;
        }
        rb->storage[rb->head & mask] = data[written];
        rb->head++;
        written++;
    }
    return written;
}

uint32_t ring_buffer_read(ring_buffer_t *rb, uint8_t *data, uint32_t len)
{
    uint32_t mask = rb->capacity - 1;
    uint32_t n = 0;
    while (n < len && ring_buffer_count(rb) > 0) {
        data[n] = rb->storage[rb->tail & mask];
        rb->tail++;
        n++;
    }
    return n;
}

uint32_t ring_buffer_dropped(const ring_buffer_t *rb)
{
    return rb->dropped;
}
