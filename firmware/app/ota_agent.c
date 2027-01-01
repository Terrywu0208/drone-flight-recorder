#include "ota_agent.h"
#include "FreeRTOS.h"
#include "task.h"
#include "console.h"
#include "ota_core.h"
#include "flash_layout.h"
#include <string.h>

#define LINE_MAX 560            /* 512 hex chars + "D" + margin */
#define CHUNK_MAX 256

static ota_core_t s_ota;
static int s_in_session;
static uint32_t s_last_ack;

static void progress_hook(const char *name, uint32_t done, uint32_t total)
{
    console_puts("[PROGRESS] ");
    console_puts(name);
    console_puts(" bytes_done=");
    console_u32(done);
    console_puts(" bytes_total=");
    console_u32(total);
    console_puts("\n");
}

void ota_agent_init(void)
{
    ota_core_set_marker_hook(progress_hook);
}

static void print_error(const char *what, int rc)
{
    console_puts("OTA_ERROR ");
    console_puts(what);
    console_puts(" rc=");
    if (rc < 0) { console_putc('-'); rc = -rc; }
    console_u32((uint32_t)rc);
    console_puts("\n");
}

static int parse_u32(const char **p, uint32_t *out)
{
    const char *s = *p;
    if (*s < '0' || *s > '9') return -1;
    uint32_t v = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10u + (uint32_t)(*s - '0'); s++; }
    *out = v; *p = s;
    return 0;
}

static int parse_hex32(const char **p, uint32_t *out)
{
    const char *s = *p;
    uint32_t v = 0;
    int n = 0;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) {
        v <<= 4;
        v |= (uint32_t)(*s <= '9' ? *s - '0' : (*s <= 'F' ? *s - 'A' + 10 : *s - 'a' + 10));
        s++; n++;
    }
    if (n == 0) return -1;
    *out = v; *p = s;
    return 0;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void handle_begin(const char *args)
{
    uint32_t len, crc, version;
    const char *p = args;
    if (parse_u32(&p, &len) != 0 || *p++ != ' ') { print_error("begin_args", -1); return; }
    if (parse_hex32(&p, &crc) != 0 || *p++ != ' ') { print_error("begin_args", -1); return; }
    if (parse_u32(&p, &version) != 0) { print_error("begin_args", -1); return; }
    int rc = ota_core_begin(&s_ota, len, crc, version, 0);
    if (rc != OTA_OK) { print_error("begin", rc); return; }
    s_in_session = 1;
    s_last_ack = 0;
    console_puts("[STAGE] OTA_BEGIN slot=");
    console_putc(s_ota.target_slot ? 'B' : 'A');
    console_puts(" size=");
    console_u32(len);
    console_puts("\n");
}

static void handle_data(const char *hex)
{
    if (!s_in_session) { print_error("data_without_begin", -1); return; }
    static uint8_t buf[CHUNK_MAX];
    uint32_t n = 0;
    while (hex[0] && hex[1]) {
        int hi = hexval(hex[0]), lo = hexval(hex[1]);
        if (hi < 0 || lo < 0 || n >= CHUNK_MAX) { print_error("bad_hex", -1); s_in_session = 0; ota_core_abort(&s_ota); return; }
        buf[n++] = (uint8_t)((hi << 4) | lo);
        hex += 2;
    }
    if (hex[0]) { print_error("odd_hex", -1); s_in_session = 0; ota_core_abort(&s_ota); return; }
    int rc = ota_core_write(&s_ota, buf, n);
    if (rc != OTA_OK) { print_error("write", rc); s_in_session = 0; ota_core_abort(&s_ota); return; }
    if (s_ota.offset - s_last_ack >= 1024 || s_ota.offset == s_ota.body_len) {
        s_last_ack = s_ota.offset;
        console_puts("OTA_ACK ");
        console_u32(s_ota.offset);
        console_puts("\n");
    }
}

static void handle_end(void)
{
    if (!s_in_session) { print_error("end_without_begin", -1); return; }
    s_in_session = 0;
    int rc = ota_core_finish(&s_ota);
    if (rc == OTA_OK) {
        console_puts("[STAGE] OTA_VERIFY_OK crc=");
        console_hex(s_ota.body_crc32, 8);
        console_puts("\n[STAGE] OTA_PENDING_SET slot=");
        console_putc(s_ota.target_slot ? 'B' : 'A');
        console_puts("\nOTA_DONE\n");
    } else if (rc == OTA_ERR_CRC) {
        console_puts("[STAGE] OTA_VERIFY_FAIL reason=crc\n");
    } else if (rc == OTA_ERR_SIZE) {
        console_puts("[STAGE] OTA_VERIFY_FAIL reason=size\n");
    } else if (rc == OTA_ERR_SIG) {
        console_puts("[STAGE] OTA_VERIFY_FAIL reason=signature\n");
    } else if (rc == OTA_ERR_DOWNGRADE) {
        console_puts("[STAGE] OTA_VERIFY_FAIL reason=downgrade\n");
    } else {
        print_error("finish", rc);
    }
}

static void handle_line(char *line)
{
    if (strncmp(line, "OTA_BEGIN ", 10) == 0) handle_begin(line + 10);
    else if (line[0] == 'D' && line[1] != 0) handle_data(line + 1);
    else if (strcmp(line, "OTA_END") == 0) handle_end();
    /* anything else is ignored: the UART is shared with telemetry */
}

void ota_agent_task(void *arg)
{
    (void)arg;
    static char line[LINE_MAX];
    uint32_t n = 0;
    for (;;) {
        int c = console_getc_nonblock();
        if (c < 0) { vTaskDelay(pdMS_TO_TICKS(2)); continue; }
        if (c == '\r') continue;
        if (c == '\n') {
            line[n] = 0;
            if (n) handle_line(line);
            n = 0;
        } else if (n < LINE_MAX - 1) {
            line[n++] = (char)c;
        } else {
            n = 0;   /* overlong line: drop it, resync on the next \n */
        }
    }
}
