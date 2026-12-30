#include "jitter.h"
#include <stddef.h>

void jitter_init(jitter_t *j, uint32_t *storage, uint32_t capacity)
{
    j->samples = storage; j->capacity = capacity;
    j->count = 0; j->head = 0; j->max = 0;
}

void jitter_add(jitter_t *j, uint32_t value_us)
{
    j->samples[j->head] = value_us;
    j->head = (j->head + 1) % j->capacity;
    j->count++;
    if (value_us > j->max) j->max = value_us;
}

static int cmp_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

uint32_t jitter_percentile(jitter_t *j, uint32_t *scratch, unsigned pct)
{
    uint32_t n = j->count < j->capacity ? j->count : j->capacity;
    if (n == 0) return 0;
    for (uint32_t i = 0; i < n; i++) scratch[i] = j->samples[i];
    /* insertion sort: n is small (<=1024) and this runs at 1 Hz */
    for (uint32_t i = 1; i < n; i++) {
        uint32_t v = scratch[i], k = i;
        while (k > 0 && scratch[k - 1] > v) { scratch[k] = scratch[k - 1]; k--; }
        scratch[k] = v;
    }
    (void)cmp_u32;
    uint32_t rank = (uint32_t)(((uint64_t)pct * n + 99) / 100);  /* ceil */
    if (rank == 0) rank = 1;
    return scratch[rank - 1];
}
