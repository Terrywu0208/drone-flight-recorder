/* bootloader — dual-slot boot decision for the flight recorder.
 *
 * Flow (markers are the P3 contract, docs/uart-protocol.md):
 *   BOOT_START -> load the winning config page -> settle the pending
 *   slot (promote if confirmed, count the attempt, or roll back after
 *   BOOT_TRIES_MAX unconfirmed boots — each outcome persisted to the
 *   other config page BEFORE jumping) -> BOOT_CONFIG -> validate the
 *   target image (header + CRC32 + Ed25519 signature + anti-rollback
 *   version floor) -> BOOT_JUMP, or BOOT_ROLLBACK /
 *   BOOT_RECOVERY_UART when validation fails.
 *
 * The bootloader writes flash only through boot_config (M4): config
 * updates are CRC-committed ping-pong writes, so a power cut during a
 * boot decision leaves the previous configuration in force and the
 * decision is simply re-derived on the next boot.
 */
#include <stdint.h>
#include <string.h>
#include "console.h"
#include "stm32f746.h"
#include "crc.h"
#include "flash_layout.h"
#include "boot_config.h"
#include "flash_if.h"
#include "image_auth.h"
#include "sig_pubkey.h"

#ifndef BUILD_ID_STR
#define BUILD_ID_STR "dev"
#endif

static uint32_t slot_base(int slot) { return slot == 0 ? SLOT_A_ADDR : SLOT_B_ADDR; }
static char slot_char(int slot) { return slot == 0 ? 'A' : 'B'; }

/* Returns 0 when the image may boot. Failure classes feed the
 * BOOT_ROLLBACK reason field: 1 bad header (magic/length), 2 body
 * CRC mismatch (corruption), 4 version below the anti-rollback
 * floor, 3 signature mismatch (forgery — checked last because it is
 * the expensive one, and after the floor so a downgraded but validly
 * signed image reports the real reason). */
static int image_check(int slot, uint32_t min_version)
{
    const image_header_t *h = (const image_header_t *)slot_base(slot);
    if (h->magic != IMAGE_MAGIC) return 1;
    if (h->image_length == 0 || h->image_length > IMAGE_MAX_SIZE - IMAGE_HEADER_SIZE)
        return 1;
    const uint8_t *body = (const uint8_t *)h + IMAGE_HEADER_SIZE;
    if (crc32_ieee(body, h->image_length) != h->image_crc32) return 2;
    if (h->version < min_version) return 4;
    if (image_auth_verify(body, h->image_length, h->version, SIG_PUBKEY) != IMAGE_AUTH_OK)
        return 3;
    return 0;
}

static const char *check_reason(int check)
{
    switch (check) {
    case 1: return "bad_header";
    case 2: return "bad_crc";
    case 3: return "bad_signature";
    case 4: return "downgrade";
    default: return "invalid";
    }
}

static void announce_config(const boot_config_t *c, uint32_t generation)
{
    console_puts("[STAGE] BOOT_CONFIG gen=");
    console_u32(generation);
    console_puts(" active=");
    console_putc(slot_char(c->active_slot));
    console_puts(" pending=");
    if (c->pending_slot == CONFIG_PENDING_NONE) console_puts("none");
    else console_putc(slot_char(c->pending_slot));
    console_puts(" boot_count=");
    console_u32(c->boot_count);
    console_puts(" min_version=");
    console_u32(c->min_version);
    console_puts("\n");
}

static void emit_rollback(int from, int to, const char *reason)
{
    console_puts("[STAGE] BOOT_ROLLBACK from=");
    console_putc(slot_char(from));
    console_puts(" to=");
    console_putc(slot_char(to));
    console_puts(" reason=");
    console_puts(reason);
    console_puts("\n");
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
    flash_if_init();

    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t *cfg = &st.page;

    int target;
    int unconfirmed_from = -1;
    if (cfg->pending_slot != CONFIG_PENDING_NONE &&
        (cfg->flags & CONFIG_FLAG_CONFIRMED)) {
        /* Confirmed but never promoted (the app normally promotes at
         * confirm time; this closes the gap if power died between). */
        boot_config_t n = *cfg;
        n.active_slot = cfg->pending_slot;
        n.pending_slot = CONFIG_PENDING_NONE;
        n.boot_count = 0;
        n.flags = 0;
        boot_config_save(&st, &n);
        cfg = &st.page;
        target = cfg->active_slot;
    } else if (cfg->pending_slot != CONFIG_PENDING_NONE &&
               cfg->boot_count >= BOOT_TRIES_MAX) {
        /* The pending image had its tries and never confirmed: roll
         * back, persisted, so the decision survives the next reset. */
        unconfirmed_from = cfg->pending_slot;
        boot_config_t n = *cfg;
        n.pending_slot = CONFIG_PENDING_NONE;
        n.boot_count = 0;
        n.flags = 0;
        boot_config_save(&st, &n);
        cfg = &st.page;
        target = cfg->active_slot;
    } else if (cfg->pending_slot != CONFIG_PENDING_NONE) {
        /* Count this attempt BEFORE jumping: a crash-looping image
         * must consume its tries even though it never runs cleanly. */
        boot_config_t n = *cfg;
        n.boot_count = (uint8_t)(cfg->boot_count + 1);
        boot_config_save(&st, &n);
        cfg = &st.page;
        target = cfg->pending_slot;
    } else {
        target = cfg->active_slot;
    }

    announce_config(cfg, st.generation);
    if (unconfirmed_from >= 0)
        emit_rollback(unconfirmed_from, target, "unconfirmed");

    /* Validation fallback (design ruling 2026-12-29, prompted by P3's
     * farm): whichever slot is the target — pending or active — a
     * validation failure tries the OTHER slot before giving up. A
     * field device has no UART operator, so BOOT_RECOVERY_UART while
     * a valid image sits in the other slot would be a brick by
     * another name. If the failed target was the pending image, the
     * pending flag is cleared persistently so the corrupt image is
     * not retried on every boot. */
    int check = image_check(target, cfg->min_version);
    if (check != 0) {
        int other = 1 - target;
        if (image_check(other, cfg->min_version) == 0) {
            emit_rollback(target, other, check_reason(check));
            if (target == cfg->pending_slot) {
                boot_config_t n = *cfg;
                n.pending_slot = CONFIG_PENDING_NONE;
                n.boot_count = 0;
                boot_config_save(&st, &n);
            }
            target = other;
        } else {
            console_stage("BOOT_RECOVERY_UART", NULL);
            for (;;) { }
        }
    }

    {
        char kv[10];
        kv[0] = 's'; kv[1] = 'l'; kv[2] = 'o'; kv[3] = 't'; kv[4] = '=';
        kv[5] = slot_char(target); kv[6] = 0;
        console_stage("BOOT_JUMP", kv);
    }
    jump_to(target);
    return 0;
}
