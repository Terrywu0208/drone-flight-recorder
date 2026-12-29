/* app — flight recorder application (skeleton stage).
 *
 * Emits the contract markers BOOT-independent sequence:
 *   APP_START -> SENSOR_PROBE_OK/FAIL -> SAMPLE_LOOP_START
 * then runs a polled sampling loop: BME280 raw burst -> framed record ->
 * ring buffer (drained by the logger from M3; here drained to /dev/null so
 * the drop counter stays honest). The FreeRTOS pipeline replaces the polled
 * loop in M2 (RTOS_START arrives then); flash_log's LOG_READY arrives in M3.
 */
#include <stdint.h>
#include "console.h"
#include "i2c.h"
#include "bme280.h"
#include "ring_buffer.h"
#include "record.h"

#ifndef APP_SLOT_CHAR
#define APP_SLOT_CHAR 'A'
#endif
#ifndef APP_VERSION_STR
#define APP_VERSION_STR "0.1.0"
#endif

static uint8_t ring_storage[1024];
static ring_buffer_t ring;

static void delay_loops(uint32_t n)
{
    volatile uint32_t i;
    for (i = 0; i < n; i++) { }
}

int main(void)
{
    console_init();
    {
        char kv[48];
        int i = 0; const char *p = "slot=";
        while (*p) kv[i++] = *p++;
        kv[i++] = APP_SLOT_CHAR;
        p = " version=" APP_VERSION_STR; while (*p) kv[i++] = *p++;
        kv[i] = 0;
        console_stage("APP_START", kv);
    }

    i2c_init();
    uint8_t chip_id = 0;
    int rc = bme280_probe(&chip_id);
    if (rc == BME280_OK) {
        char kv[24];
        int i = 0; const char *p = "id=0x";
        while (*p) kv[i++] = *p++;
        const char *h = "0123456789abcdef";
        kv[i++] = h[(chip_id >> 4) & 0xF];
        kv[i++] = h[chip_id & 0xF];
        kv[i] = 0;
        console_stage("SENSOR_PROBE_OK", kv);
    } else {
        console_stage("SENSOR_PROBE_FAIL",
                      rc == BME280_ERR_BAD_ID ? "reason=bad_id" : "reason=nack");
    }

    console_stage("SAMPLE_LOOP_START", "rate_hz=50");
    ring_buffer_init(&ring, ring_storage, sizeof ring_storage);

    uint32_t seq = 0;
    for (;;) {
        uint8_t raw[8];
        if (bme280_read_raw(raw) == BME280_OK) {
            record_t rec = { .seq = seq++, .timestamp_ms = seq * 20,
                             .type = 1, .length = 8 };
            for (int k = 0; k < 8; k++) rec.payload[k] = raw[k];
            uint8_t frame[RECORD_HEADER_SIZE + 8 + RECORD_CRC_SIZE];
            size_t n = record_encode(&rec, frame);
            if (n) (void)ring_buffer_write(&ring, frame, (uint32_t)n);
            uint8_t drain[64];
            (void)ring_buffer_read(&ring, drain, sizeof drain);
        }
        delay_loops(20000);
    }
    return 0;
}
