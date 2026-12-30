#include "flash_log.h"
#include "flash_layout.h"
#include "flash_if.h"
#include <string.h>

#define LOG_BASE   LOG_REGION_ADDR
#define LOG_SIZE   LOG_REGION_SIZE
#define HDR_SIZE   8u
#define FRAME_MAX  (RECORD_HEADER_SIZE + RECORD_MAX_PAYLOAD + RECORD_CRC_SIZE)

static flash_log_info_t s_info;
static uint32_t s_append;                 /* offset within the sector */
static void (*s_hook)(const char *name, uint32_t done, uint32_t total);

static int read_at(uint32_t off, void *buf, uint32_t len)
{
    return flash_if_read(LOG_BASE + off, buf, len);
}

/* Try to decode a record at `off`. Returns frame length, or 0. */
static uint32_t try_decode(uint32_t off, record_t *rec)
{
    uint8_t win[FRAME_MAX];
    uint32_t avail = LOG_SIZE - off;
    uint32_t n = avail < FRAME_MAX ? avail : FRAME_MAX;
    if (n < RECORD_HEADER_SIZE + RECORD_CRC_SIZE) return 0;
    if (read_at(off, win, n) != 0) return 0;
    return (uint32_t)record_decode(win, n, rec);
}

/* Is [off, LOG_SIZE) entirely erased? Checked in chunks. */
static int tail_erased(uint32_t off)
{
    uint8_t chunk[256];
    for (uint32_t p = off; p < LOG_SIZE; p += sizeof chunk) {
        uint32_t n = LOG_SIZE - p < sizeof chunk ? LOG_SIZE - p : sizeof chunk;
        if (read_at(p, chunk, n) != 0) return 0;
        for (uint32_t i = 0; i < n; i++) if (chunk[i] != 0xFF) return 0;
    }
    return 1;
}

/* Offset just past the last non-erased byte (>= HDR_SIZE). */
static uint32_t append_after_residue(void)
{
    uint8_t chunk[256];
    for (uint32_t end = LOG_SIZE; end > HDR_SIZE;) {
        uint32_t n = end - HDR_SIZE < sizeof chunk ? end - HDR_SIZE : sizeof chunk;
        uint32_t p = end - n;
        if (read_at(p, chunk, n) != 0) break;
        for (uint32_t i = n; i-- > 0;) {
            if (chunk[i] != 0xFF) {
                uint32_t a = p + i + 1;
                return a < HDR_SIZE ? HDR_SIZE : a;
            }
        }
        end = p;
    }
    return HDR_SIZE;
}

static int write_header(uint32_t gen, uint32_t ec)
{
    log_sector_header_t h;
    h.generation = gen;
    h.erase_count = ec;
    return flash_if_program(LOG_BASE, &h, sizeof h);
}

static int recycle(uint32_t gen, uint32_t ec)
{
    if (flash_if_erase_range(LOG_BASE, LOG_SIZE) != 0) return -1;
    if (write_header(gen, ec) != 0) return -1;
    s_info.generation = gen;
    s_info.erase_count = ec;
    s_info.valid_records = 0;
    s_append = HDR_SIZE;
    return 0;
}

int flash_log_init(void)
{
    memset(&s_info, 0, sizeof s_info);
    if (flash_if_init() != 0) return -1;

    log_sector_header_t h;
    if (read_at(0, &h, sizeof h) != 0) return -1;
    /* Plausibility, not just non-erased: the header has no magic/CRC
     * (fixed layout), so garbage that happens not to be 0 or 0xFFFFFFFF
     * must be rejected on physical grounds — a generation means one
     * full-sector erase cycle, and this flash is rated for roughly
     * 10k erase cycles per sector. Anything past 100k cycles is not a
     * counter, it is corruption. */
    int header_ok = (h.generation != 0 && h.generation < 100000u &&
                     h.erase_count < 100000u);

    if (!header_ok) {
        if (tail_erased(0)) {                    /* factory-fresh sector */
            if (write_header(1, 0) != 0) return -1;
            s_info.generation = 1;
            s_append = HDR_SIZE;
            return 0;
        }
        /* Garbage where a header should be (e.g. a cut during the header
         * program): the sector's contents cannot be trusted. Recycle it;
         * the loss is bounded to this sector and reported, not hidden. */
        s_info.recovered_dirty = true;
        return recycle(1, 1);
    }

    s_info.generation = h.generation;
    s_info.erase_count = h.erase_count;

    /* Sequential decode, then resync past any torn residue. */
    uint32_t off = HDR_SIZE, last_end = HDR_SIZE, count = 0;
    record_t rec;
    while (off + RECORD_HEADER_SIZE + RECORD_CRC_SIZE <= LOG_SIZE) {
        uint32_t n = try_decode(off, &rec);
        if (n > 0) { count++; off += n; last_end = off; continue; }
        if (tail_erased(off)) { last_end = off; break; }
        s_info.recovered_dirty = true;
        /* Byte-step resync: find the next decodable record. */
        uint32_t found = 0;
        for (uint32_t p = off + 1; p + RECORD_HEADER_SIZE + RECORD_CRC_SIZE <= LOG_SIZE; p++) {
            if (try_decode(p, &rec) > 0) { found = p; break; }
            /* cheap exit: long erased run means the tail is clean */
            uint8_t b[16];
            if (p + 16 <= LOG_SIZE && read_at(p, b, 16) == 0) {
                int all_ff = 1;
                for (int i = 0; i < 16; i++) if (b[i] != 0xFF) { all_ff = 0; break; }
                if (all_ff && tail_erased(p)) { found = 0; off = p; last_end = p; break; }
            }
        }
        if (!found) break;
        off = found;
    }
    s_info.valid_records = count;
    uint32_t after = append_after_residue();
    s_append = after > last_end ? after : last_end;
    if (s_append < HDR_SIZE) s_append = HDR_SIZE;
    s_info.bytes_used = s_append - HDR_SIZE;
    return 0;
}

const flash_log_info_t *flash_log_info(void)
{
    return &s_info;
}

void flash_log_set_marker_hook(void (*hook)(const char *name, uint32_t done, uint32_t total))
{
    s_hook = hook;
}

int flash_log_append(const record_t *rec)
{
    uint8_t frame[FRAME_MAX];
    size_t n = record_encode(rec, frame);
    if (n == 0) return -1;

    if (s_append + n > LOG_SIZE) {
        if (recycle(s_info.generation + 1, s_info.erase_count + 1) != 0) return -1;
        s_info.recycles++;
    }

    /* Phase 1: everything except the CRC. Phase 2 (the commit): the
     * CRC itself. A cut in phase 1 leaves a body the CRC check rejects;
     * a cut in phase 2 leaves CRC bytes erased/mismatched. */
    int rc = flash_if_program(LOG_BASE + s_append, frame, (uint32_t)n - RECORD_CRC_SIZE);
    if (rc == 0) {
        if (s_hook) s_hook("WP_LOG_PRE_COMMIT", s_append, LOG_SIZE);
        rc = flash_if_program(LOG_BASE + s_append + (uint32_t)n - RECORD_CRC_SIZE,
                              frame + n - RECORD_CRC_SIZE, RECORD_CRC_SIZE);
        if (rc == 0 && s_hook) s_hook("WP_LOG_POST_COMMIT", s_append + (uint32_t)n, LOG_SIZE);
    }
    if (rc != 0) {
        /* Skip past whatever partial bytes landed, so the next append
         * starts on erased ground. */
        uint32_t after = append_after_residue();
        if (after > s_append) s_append = after;
        s_info.bytes_used = s_append - HDR_SIZE;
        return rc;
    }
    s_append += (uint32_t)n;
    s_info.valid_records++;
    s_info.bytes_used = s_append - HDR_SIZE;
    return 0;
}

void flash_log_iter_begin(flash_log_iter_t *it)
{
    it->offset = HDR_SIZE;
}

int flash_log_iter_next(flash_log_iter_t *it, record_t *rec)
{
    while (it->offset + RECORD_HEADER_SIZE + RECORD_CRC_SIZE <= s_append) {
        uint32_t n = try_decode(it->offset, rec);
        if (n > 0) { it->offset += n; return 1; }
        it->offset++;   /* skip residue one byte at a time (resync) */
    }
    return 0;
}
