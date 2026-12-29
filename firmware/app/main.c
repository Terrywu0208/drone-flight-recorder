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
    static bme280_t sensor;
    static bme280_bus_t bus;
    bus = bme280_bus_i2c();
    int rc = bme280_init(&sensor, &bus);
    if (rc == BME280_OK) {
        console_stage("SENSOR_PROBE_OK", "id=0x60");
        /* One compensated reading, printed as a plain data line (never a
         * reserved prefix): the M1 end-to-end check against the values
         * fed into the simulated sensor. */
        bme280_reading_t r;
        if (bme280_read(&sensor, &r) == BME280_OK) {
            console_puts("MEAS temp_c_x100=");
            console_u32((uint32_t)r.temp_c_x100);
            console_puts(" press_pa=");
            console_u32(r.press_pa);
            console_puts(" hum_rh_x1024=");
            console_u32(r.hum_rh_x1024);
            console_puts("\n");
        }
    } else {
        console_stage("SENSOR_PROBE_FAIL",
                      rc == BME280_ERR_BAD_ID ? "reason=bad_id" : "reason=nack");
    }

    console_stage("SAMPLE_LOOP_START", "rate_hz=50");
    ring_buffer_init(&ring, ring_storage, sizeof ring_storage);

    uint32_t seq = 0;
    for (;;) {
        bme280_reading_t rr;
        if (bme280_read(&sensor, &rr) == BME280_OK) {
            record_t rec = { .seq = seq++, .timestamp_ms = seq * 20,
                             .type = 1, .length = 8 };
            rec.payload[0] = (uint8_t)(rr.temp_c_x100 >> 8);
            rec.payload[1] = (uint8_t)(rr.temp_c_x100);
            rec.payload[2] = (uint8_t)(rr.press_pa >> 16);
            rec.payload[3] = (uint8_t)(rr.press_pa >> 8);
            rec.payload[4] = (uint8_t)(rr.press_pa);
            rec.payload[5] = (uint8_t)(rr.hum_rh_x1024 >> 8);
            rec.payload[6] = (uint8_t)(rr.hum_rh_x1024);
            rec.payload[7] = 0;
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
