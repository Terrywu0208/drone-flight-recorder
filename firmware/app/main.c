/* Flight-recorder application: FreeRTOS pipeline (M2).
 *
 *   sensor_task  (prio 3, 50 Hz)  BME280 -> sample queue (SPSC ring)
 *   logger_task  (prio 2)         queue -> framed records -> flash_log
 *   health_task  (prio 1, 1 Hz)   fault edges -> UART + fault records
 *   telemetry_task (prio 1, 1 Hz) STATS line: counters, jitter
 *                                 percentiles, stack watermarks, heap
 *
 * Timestamps come from the TIM2 1 MHz timebase, never the RTOS tick
 * (docs/spikes.md, spike S2). Drops are always counted, never silent.
 */
#include <stdint.h>
#include <stddef.h>
#include "FreeRTOS.h"
#include "task.h"
#include "console.h"
#include "i2c.h"
#include "timebase.h"
#include "bme280.h"
#include "ring_buffer.h"
#include "record.h"
#include "health.h"
#include "flash_log.h"
#include "boot_config.h"
#include "ota_agent.h"
#include "ota_core.h"
#include "spi.h"
#include "spi_nor.h"
#include "jitter.h"
#include "flash_layout.h"

#ifndef APP_SLOT_CHAR
#define APP_SLOT_CHAR '?'
#endif

#define SAMPLE_PERIOD_MS   20u          /* 50 Hz */
#define REC_TYPE_SENSOR    0x01u
#define REC_TYPE_FAULT     0xF0u
#define FAULT_CODE_STALE   1u
#define FAULT_CODE_NO_DATA 2u

typedef struct {
    uint32_t seq;
    uint32_t t_ms;
    int32_t temp_x100;
    uint32_t press_pa;
    uint32_t hum_x1024;
} sample_t;

static bme280_t s_dev;
static int s_sensor_ok;

static uint8_t s_queue_storage[2048];   /* power of two, ~100 samples */
static ring_buffer_t s_queue;                    /* sensor -> logger */
static uint32_t s_record_seq;

static health_t s_health;
static uint32_t s_jitter_storage[512];
static uint32_t s_jitter_scratch[512];
static jitter_t s_jitter;

static volatile uint32_t s_samples, s_drops, s_records;
static TaskHandle_t s_h_sensor, s_h_logger, s_h_health, s_h_telemetry;

/* Self-confirmation (M4): if this image is the pending slot, promote
 * it to active after the boot self-check (sensor probe + one real
 * compensated read + log init) has passed. Runs before the scheduler
 * starts, so no other task is touching flash concurrently. A test
 * fixture build (-DAPP_NO_CONFIRM) skips this to exercise rollback. */
static void confirm_if_pending(void)
{
#ifndef APP_NO_CONFIRM
    boot_config_state_t st;
    if (boot_config_load(&st) != 0) return;
    int my_slot = (APP_SLOT_CHAR == 'B') ? 1 : 0;
    if (st.page.pending_slot != (uint8_t)my_slot) return;
    boot_config_t n = st.page;
    n.active_slot = (uint8_t)my_slot;
    n.pending_slot = CONFIG_PENDING_NONE;
    n.boot_count = 0;
    n.flags = 0;
    /* Confirming an image also raises the anti-rollback floor to its
     * version: from now on, older images are refused (B3). */
    const image_header_t *h =
        (const image_header_t *)(my_slot ? SLOT_B_ADDR : SLOT_A_ADDR);
    if (h->magic == IMAGE_MAGIC && h->version > n.min_version)
        n.min_version = h->version;
    if (boot_config_save(&st, &n) == 0) {
        console_puts("[STAGE] IMAGE_CONFIRMED slot=");
        console_putc(APP_SLOT_CHAR);
        console_puts("\n");
    }
#endif
}

/* ---- OTA staging on the SPI NOR flash (B3) ---- */
static spi_nor_t s_nor;

static int stage_erase(void *ctx, uint32_t addr, uint32_t len)
{
    spi_nor_t *dev = (spi_nor_t *)ctx;
    uint32_t end = addr + len;
    for (uint32_t a = addr & ~(SPI_NOR_SUBSECTOR_SIZE - 1); a < end;
         a += SPI_NOR_SUBSECTOR_SIZE)
        if (spi_nor_erase_subsector(dev, a) != SPI_NOR_OK) return -1;
    return 0;
}

static int stage_program(void *ctx, uint32_t addr, const uint8_t *data, uint32_t len)
{
    return spi_nor_program((spi_nor_t *)ctx, addr, data, len) == SPI_NOR_OK ? 0 : -1;
}

static int stage_read(void *ctx, uint32_t addr, uint8_t *buf, uint32_t len)
{
    return spi_nor_read((spi_nor_t *)ctx, addr, buf, len) == SPI_NOR_OK ? 0 : -1;
}

static void setup_ota_stage(void)
{
    spi_init();
    spi_nor_bus_t bus = spi_nor_bus_spi();
    if (spi_nor_init(&s_nor, &bus) != SPI_NOR_OK) {
        console_puts("[STAGE] STAGE_FAIL reason=nor_probe\n");
        return;
    }
    ota_stage_t stage = { &s_nor, stage_erase, stage_program, stage_read };
    ota_core_bind_stage(&stage);
    console_puts("[STAGE] STAGE_READY jedec=");
    console_hex(s_nor.jedec[0], 2);
    console_hex(s_nor.jedec[1], 2);
    console_hex(s_nor.jedec[2], 2);
    console_puts(" capacity=");
    console_u32(s_nor.capacity);
    console_puts("\n");
}

static void marker_hook(const char *name, uint32_t done, uint32_t total)
{
    console_puts("[PROGRESS] ");
    console_puts(name);
    console_puts(" bytes_done=");
    console_u32(done);
    console_puts(" bytes_total=");
    console_u32(total);
    console_puts("\n");
}

static void print_kv_u32(const char *key, uint32_t v)
{
    console_puts(key);
    console_u32(v);
}

static void sensor_task(void *arg)
{
    (void)arg;
    console_puts("[STAGE] SAMPLE_LOOP_START rate_hz=50\n");
    TickType_t last_wake = xTaskGetTickCount();
    uint64_t prev_wake_us = timebase_now_us();
    uint32_t seq = 0;
    for (;;) {
        vTaskDelayUntil(&last_wake, SAMPLE_PERIOD_MS);
        uint64_t now_us = timebase_now_us();
        /* Period error, not phase vs an absolute schedule: the RTOS tick
         * and TIM2 sit in different clock domains in the simulator and
         * carry a constant phase offset (~77 ms observed); the period
         * error cancels it and measures actual scheduling jitter. */
        int64_t err = (int64_t)(now_us - prev_wake_us) - (int64_t)(SAMPLE_PERIOD_MS * 1000u);
        jitter_add(&s_jitter, err < 0 ? (uint32_t)(-err) : (uint32_t)err);
        prev_wake_us = now_us;

        sample_t s;
        s.seq = seq++;
        s.t_ms = (uint32_t)(now_us / 1000u);
        uint32_t at = 0, ap = 0, ah = 0;
        int rc = s_sensor_ok ? bme280_read_raw(&s_dev, &ap, &at, &ah) : -1;
        uint32_t raw_key = (at * 2654435761u) ^ (ap * 40503u) ^ ah;
        health_sensor_feed(&s_health, rc == BME280_OK, raw_key);
        if (rc == BME280_OK) {
            bme280_reading_t r;
            bme280_compensate(&s_dev.calib, ap, at, ah, &r);
            s.temp_x100 = r.temp_c_x100; s.press_pa = r.press_pa; s.hum_x1024 = r.hum_rh_x1024;
        } else {
            s.temp_x100 = 0; s.press_pa = 0; s.hum_x1024 = 0;
        }
        if (ring_buffer_write(&s_queue, (const uint8_t *)&s, sizeof s) == sizeof s) s_samples++;
        else s_drops++;
    }
}

static void write_record(uint8_t type, uint32_t t_ms, const uint8_t *payload, uint8_t len)
{
    record_t rec;
    rec.seq = s_record_seq++;
    rec.timestamp_ms = t_ms;
    rec.type = type;
    rec.length = len;
    for (uint8_t i = 0; i < len; i++) rec.payload[i] = payload[i];
    if (flash_log_append(&rec) == 0) s_records++;
    else s_drops++;   /* a truncated (torn) write loses this record, counted */
}

static void logger_task(void *arg)
{
    (void)arg;
    int last_fault = 0;
    for (;;) {
#ifdef TEST_STALL_LOGGER
        /* M5 fault-injection build (PLAN 4.2): the logger wedges on
         * purpose. The ring fills, the sensor task's drop counter
         * must climb — loss is counted, never silent. */
        vTaskDelay(portMAX_DELAY);
#endif
        sample_t s;
        int got = 0;
        while (ring_buffer_read(&s_queue, (uint8_t *)&s, sizeof s) == sizeof s) {
            uint8_t payload[12];
            payload[0] = (uint8_t)s.temp_x100;        payload[1] = (uint8_t)(s.temp_x100 >> 8);
            payload[2] = (uint8_t)(s.temp_x100 >> 16); payload[3] = (uint8_t)(s.temp_x100 >> 24);
            payload[4] = (uint8_t)s.press_pa;          payload[5] = (uint8_t)(s.press_pa >> 8);
            payload[6] = (uint8_t)(s.press_pa >> 16);  payload[7] = (uint8_t)(s.press_pa >> 24);
            payload[8] = (uint8_t)s.hum_x1024;         payload[9] = (uint8_t)(s.hum_x1024 >> 8);
            payload[10] = (uint8_t)(s.hum_x1024 >> 16); payload[11] = (uint8_t)(s.hum_x1024 >> 24);
            write_record(REC_TYPE_SENSOR, s.t_ms, payload, sizeof payload);
            got = 1;
        }
        int fault = health_fault(&s_health) ? 1 : 0;
        if (fault && !last_fault) {
            uint8_t code = s_health.stale ? FAULT_CODE_STALE : FAULT_CODE_NO_DATA;
            write_record(REC_TYPE_FAULT, timebase_now_ms(), &code, 1);
        }
        last_fault = fault;
        if (!got) vTaskDelay(1);
    }
}

static void health_task(void *arg)
{
    (void)arg;
    int announced = 0;
    for (;;) {
        vTaskDelay(1000);
        int fault = health_fault(&s_health) ? 1 : 0;
        if (fault && !announced) {
            console_puts("HEALTH FAULT ");
            console_puts(s_health.stale ? "sensor_stale" : "sensor_no_data");
            print_kv_u32(" episodes=", s_health.stale ? s_health.stale_episodes : s_health.no_data_episodes);
            console_puts("\n");
            announced = 1;
        } else if (!fault && announced) {
            console_puts("HEALTH OK sensor recovered\n");
            announced = 0;
        }
    }
}

static void telemetry_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(1000);
        console_puts("STATS");
        print_kv_u32(" uptime_ms=", timebase_now_ms());
        print_kv_u32(" samples=", s_samples);
        print_kv_u32(" drops=", s_drops);
        print_kv_u32(" records=", s_records);
        print_kv_u32(" log_bytes=", flash_log_info()->bytes_used);
        print_kv_u32(" jitter_us_p50=", jitter_percentile(&s_jitter, s_jitter_scratch, 50));
        print_kv_u32(" jitter_us_p99=", jitter_percentile(&s_jitter, s_jitter_scratch, 99));
        print_kv_u32(" jitter_us_max=", s_jitter.max);
        print_kv_u32(" stack_sensor=", (uint32_t)uxTaskGetStackHighWaterMark(s_h_sensor));
        print_kv_u32(" stack_logger=", (uint32_t)uxTaskGetStackHighWaterMark(s_h_logger));
        print_kv_u32(" stack_health=", (uint32_t)uxTaskGetStackHighWaterMark(s_h_health));
        print_kv_u32(" stack_telemetry=", (uint32_t)uxTaskGetStackHighWaterMark(s_h_telemetry));
        print_kv_u32(" heap_free=", (uint32_t)xPortGetFreeHeapSize());
        console_puts("\n");
    }
}

/* ---- FreeRTOS hooks ------------------------------------------------ */

void vAssertCalled(const char *file, int line)
{
    console_puts("ASSERT ");
    console_puts(file);
    console_putc(':');
    console_u32((uint32_t)line);
    console_puts("\n");
    for (;;) { }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    console_puts("STACK_OVERFLOW task=");
    console_puts(name);
    console_puts("\n");
    for (;;) { }
}

void vApplicationMallocFailedHook(void)
{
    console_puts("MALLOC_FAIL\n");
    for (;;) { }
}

/* ---- entry ---------------------------------------------------------- */

int main(void)
{
    console_init();
    i2c_init();
    timebase_init();

    console_puts("[STAGE] APP_START slot=");
    console_putc(APP_SLOT_CHAR);
    console_puts(" version=0.1.0\n");

    bme280_bus_t bus = bme280_bus_i2c();
    s_sensor_ok = (bme280_init(&s_dev, &bus) == BME280_OK);
    if (s_sensor_ok) {
        console_puts("[STAGE] SENSOR_PROBE_OK id=0x60\n");
    } else {
        console_puts("[STAGE] SENSOR_PROBE_FAIL reason=bus\n");
    }

    ring_buffer_init(&s_queue, s_queue_storage, sizeof s_queue_storage);
    health_init(&s_health);
    jitter_init(&s_jitter, s_jitter_storage, 512);

    flash_log_set_marker_hook(marker_hook);
    if (flash_log_init() == 0) {
        console_puts("[STAGE] LOG_READY");
        print_kv_u32(" gen=", flash_log_info()->generation);
        print_kv_u32(" recovered=", flash_log_info()->valid_records);
        print_kv_u32(" erase_count=", flash_log_info()->erase_count);
        console_puts("\n");
    } else {
        console_puts("[STAGE] LOG_FAIL\n");
    }
    if (s_sensor_ok) {
        bme280_reading_t first;
        if (bme280_read(&s_dev, &first) == BME280_OK) confirm_if_pending();
    }
    setup_ota_stage();
    ota_agent_init();
    console_puts("[STAGE] RTOS_START tasks=5 tick_hz=1000\n");
    xTaskCreate(sensor_task, "sensor", 512, NULL, 3, &s_h_sensor);
    xTaskCreate(logger_task, "logger", 512, NULL, 2, &s_h_logger);
    xTaskCreate(health_task, "health", 384, NULL, 1, &s_h_health);
    xTaskCreate(telemetry_task, "telemetry", 512, NULL, 1, &s_h_telemetry);
    xTaskCreate(ota_agent_task, "ota", 768, NULL, 1, NULL);
    vTaskStartScheduler();
    for (;;) { }
}
