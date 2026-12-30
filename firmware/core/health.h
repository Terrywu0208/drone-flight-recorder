/* Sensor health monitoring: the first fault class this project detects.
 *
 * Two ways a flight sensor lies to you:
 *  - STALE: reads keep succeeding but the raw values stop changing
 *    (a hung sensor, a wedged bus peripheral, a model frozen by the
 *    test harness). Real hardware does this; so does the Renode freeze
 *    injection, which works by no longer changing the properties.
 *  - NO_DATA: reads keep failing (NACK / bus error).
 * Either condition, sustained past its threshold, raises a latched
 * fault and counts episodes. Pure logic, host-tested. */
#ifndef CORE_HEALTH_H
#define CORE_HEALTH_H

#include <stdint.h>
#include <stdbool.h>

#define HEALTH_STALE_THRESHOLD     250u  /* identical raw reads: 5 s at 50 Hz */
#define HEALTH_NO_DATA_THRESHOLD   25u   /* consecutive bus errors: 0.5 s at 50 Hz */

typedef struct {
    uint32_t last_raw_key;
    uint32_t identical_run;
    uint32_t error_run;
    uint32_t stale_episodes;
    uint32_t no_data_episodes;
    bool stale;        /* latched until a differing read arrives */
    bool no_data;      /* latched until a successful read arrives */
} health_t;

void health_init(health_t *h);
/* Feed one read attempt. raw_key identifies the raw sample (the caller
 * packs the raw ADC tuple); ok=false means the bus transaction failed. */
void health_sensor_feed(health_t *h, bool ok, uint32_t raw_key);
static inline bool health_fault(const health_t *h) { return h->stale || h->no_data; }

#endif
