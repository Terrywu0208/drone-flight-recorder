/* Tiny latency-sample store with percentile readout, for scheduling
 * jitter instrumentation (sensor task wake latency vs its period).
 * Fixed storage supplied by the caller; overwrites oldest samples. */
#ifndef CORE_JITTER_H
#define CORE_JITTER_H

#include <stdint.h>

typedef struct {
    uint32_t *samples;
    uint32_t capacity;
    uint32_t count;      /* total samples ever added */
    uint32_t head;       /* next write position */
    uint32_t max;
} jitter_t;

void jitter_init(jitter_t *j, uint32_t *storage, uint32_t capacity);
void jitter_add(jitter_t *j, uint32_t value_us);
/* Nearest-rank percentile over the samples currently stored.
 * scratch must hold at least min(count, capacity) uint32_t. */
uint32_t jitter_percentile(jitter_t *j, uint32_t *scratch, unsigned pct);

#endif
