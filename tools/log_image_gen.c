/* log_image_gen — host tool: build a 1 MB flash image whose log sector
 * holds a known set of records (sensor samples + one fault record, with
 * a torn record in the middle), for exercising tools/log_dump.py and
 * for cross-checking the firmware scan rules in Python.
 * Usage: log_image_gen OUT.bin */
#include "flash_if.h"
#include "flash_log.h"
#include "flash_layout.h"
#include <stdio.h>
#include <string.h>

static uint8_t s_flash[0x100000];

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: log_image_gen OUT.bin\n"); return 2; }
    flash_if_host_bind(s_flash);
    if (flash_log_init() != 0) return 1;
    for (uint32_t i = 0; i < 5; i++) {
        record_t r;
        r.seq = i; r.timestamp_ms = 100 * i; r.type = 0x01; r.length = 12;
        int32_t t = 2500 + (int32_t)i * 7;
        put32(r.payload, (uint32_t)t);
        put32(r.payload + 4, 101325 - i * 3);
        put32(r.payload + 8, 51200 + i * 11);
        if (flash_log_append(&r) != 0) return 1;
    }
    record_t torn;
    torn.seq = 5; torn.timestamp_ms = 500; torn.type = 0x01; torn.length = 12;
    memset(torn.payload, 0xAB, 12);
    flash_if_fault_torn_after(9);            /* dies mid-body */
    (void)flash_log_append(&torn);           /* expected to fail */
    record_t fault;
    fault.seq = 6; fault.timestamp_ms = 520; fault.type = 0xF0; fault.length = 1;
    fault.payload[0] = 1;                    /* sensor_stale */
    if (flash_log_append(&fault) != 0) return 1;

    FILE *f = fopen(argv[1], "wb");
    if (!f) return 1;
    fwrite(s_flash, 1, sizeof s_flash, f);
    fclose(f);
    printf("wrote %s (log gen=%u records=%u)\n", argv[1],
           flash_log_info()->generation, flash_log_info()->valid_records);
    return 0;
}
