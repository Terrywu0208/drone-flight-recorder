#include "health.h"

void health_init(health_t *h)
{
    h->last_raw_key = 0; h->identical_run = 0; h->error_run = 0;
    h->stale_episodes = 0; h->no_data_episodes = 0;
    h->stale = false; h->no_data = false;
}

void health_sensor_feed(health_t *h, bool ok, uint32_t raw_key)
{
    if (!ok) {
        if (++h->error_run >= HEALTH_NO_DATA_THRESHOLD && !h->no_data) {
            h->no_data = true;
            h->no_data_episodes++;
        }
        return;
    }
    if (h->no_data) { h->no_data = false; }
    h->error_run = 0;
    if (h->identical_run > 0 && raw_key == h->last_raw_key) {
        h->identical_run++;
    } else {
        h->identical_run = 1;
        h->last_raw_key = raw_key;
        h->stale = false;              /* a differing read clears the latch */
    }
    if (h->identical_run >= HEALTH_STALE_THRESHOLD && !h->stale) {
        h->stale = true;
        h->stale_episodes++;
    }
}
