/* bootloader — dual-slot boot decision for the flight recorder.
 *
 * Flow (markers are the P3 contract, docs/uart-protocol.md):
 *   BOOT_START -> read both config pages, pick the valid one with the
 *   higher generation -> BOOT_CONFIG -> validate the target slot's image
 *   header + CRC32 -> BOOT_JUMP and hand over, or BOOT_ROLLBACK /
 *   BOOT_RECOVERY_UART when validation fails.
 *
 * Scope note: the bootloader reads config and images but never writes
 * flash — boot_count increments and config updates arrive with the
 * flash_if module (M3/M4), which owns all flash programming.
 */
#include <stdint.h>
#include <string.h>
#include "console.h"
#include "stm32f746.h"
#include "crc.h"
#include "flash_layout.h"

#ifndef BUILD_ID_STR
#define BUILD_ID_STR "dev"
#endif

static const boot_config_t *cfg_at(uint32_t addr)
{
    return (const boot_config_t *)addr;
}

static int config_valid(const boot_config_t *c)
{
    if (c->magic != CONFIG_MAGIC) return 0;
    uint32_t want = crc32_ieee((const uint8_t *)c, 16);
    return want == c->page_crc32;
}

static uint32_t slot_base(int slot) { return slot == 0 ? SLOT_A_ADDR : SLOT_B_ADDR; }
static char slot_char(int slot) { return slot == 0 ? 'A' : 'B'; }

/* Returns 0 when the image is valid, 1 for a bad header (magic/length),
 * 2 for a body CRC mismatch — the distinction feeds the BOOT_ROLLBACK
 * reason field. */
static int image_check(int slot)
{
    const image_header_t *h = (const image_header_t *)slot_base(slot);
    if (h->magic != IMAGE_MAGIC) return 1;
    if (h->image_length == 0 || h->image_length > IMAGE_MAX_SIZE - IMAGE_HEADER_SIZE)
        return 1;
    const uint8_t *body = (const uint8_t *)h + IMAGE_HEADER_SIZE;
    if (crc32_ieee(body, h->image_length) != h->image_crc32) return 2;
    return 0;
}

static void announce_config(const boot_config_t *c, int have_config)
{
    char kv[96];
    int i = 0;
    const char *p;
    p = "gen="; while (*p) kv[i++] = *p++;
    /* gen value */
    uint32_t gen = have_config ? c->generation : 0;
    char num[11]; int n = 0;
    if (!gen) num[n++] = '0';
    char tmp[11]; int t = 0;
    while (gen) { tmp[t++] = (char)('0' + gen % 10); gen /= 10; }
    while (t) num[n++] = tmp[--t];
    num[n] = 0;
    p = num; while (*p) kv[i++] = *p++;
    p = " active="; while (*p) kv[i++] = *p++;
    kv[i++] = slot_char(have_config ? c->active_slot : 0);
    p = " pending="; while (*p) kv[i++] = *p++;
    if (!have_config || c->pending_slot == CONFIG_PENDING_NONE) {
        p = "none"; while (*p) kv[i++] = *p++;
    } else {
        kv[i++] = slot_char(c->pending_slot);
    }
    p = " boot_count="; while (*p) kv[i++] = *p++;
    uint32_t bc = have_config ? c->boot_count : 0;
    kv[i++] = (char)('0' + (bc % 10));
    kv[i] = 0;
    console_stage("BOOT_CONFIG", kv);
}

static void jump_to(int slot)
{
    uint32_t base = slot_base(slot) + IMAGE_VECTOR_OFFSET;  /* VTOR alignment, see flash_layout.h */
    const uint32_t *vec = (const uint32_t *)base;
    SCB_VTOR = base;
    __asm volatile ("msr msp, %0" :: "r"(vec[0]));
    ((void (*)(void))vec[1])();
    for (;;) { }
}

int main(void)
{
    console_init();
    console_stage("BOOT_START", "build=" BUILD_ID_STR);

    const boot_config_t *a = cfg_at(CONFIG_A_ADDR);
    const boot_config_t *b = cfg_at(CONFIG_B_ADDR);
    int va = config_valid(a), vb = config_valid(b);
    const boot_config_t *cfg = NULL;
    if (va && vb) cfg = a->generation >= b->generation ? a : b;
    else if (va) cfg = a;
    else if (vb) cfg = b;
    announce_config(cfg, cfg != NULL);

    int active = cfg ? cfg->active_slot : 0;
    int pending = cfg ? cfg->pending_slot : CONFIG_PENDING_NONE;
    int target = (pending != CONFIG_PENDING_NONE) ? pending : active;

    /* Fallback rule (design ruling 2026-12-29, prompted by P3's farm):
     * whichever slot is the target — pending or active — a validation
     * failure tries the OTHER slot before giving up. A field device has
     * no UART operator, so BOOT_RECOVERY_UART while a valid image sits
     * in the other slot would be a brick by another name. The fallback
     * is not persisted (the bootloader never writes flash); the next
     * boot re-derives the same decision deterministically. */
    int check = image_check(target);
    if (check != 0) {
        int other = 1 - target;
        if (image_check(other) == 0) {
            char kv[80];
            int i = 0; const char *p;
            p = "from="; while (*p) kv[i++] = *p++;
            kv[i++] = slot_char(target);
            p = " to="; while (*p) kv[i++] = *p++;
            kv[i++] = slot_char(other);
            p = (check == 1) ? " reason=bad_header" : " reason=bad_crc";
            while (*p) kv[i++] = *p++;
            kv[i] = 0;
            console_stage("BOOT_ROLLBACK", kv);
            target = other;
        } else {
            console_stage("BOOT_RECOVERY_UART", NULL);
            for (;;) { }
        }
    }

    {
        char kv[32];
        int i = 0; const char *p = "slot=";
        while (*p) kv[i++] = *p++;
        kv[i++] = slot_char(target);
        kv[i] = 0;
        console_stage("BOOT_JUMP", kv);
    }
    jump_to(target);
    return 0;
}
