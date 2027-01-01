/* ota_test_app — minimal slot-B fixture image for OTA end-to-end
 * tests. NOT the product firmware: it prints APP_START with a
 * distinct version, confirms itself if it is the pending slot (the
 * real app confirms only after its sensor/log self-check), and idles.
 * Its small size keeps UART transfers in tests short. */
#include <stdint.h>
#include "console.h"
#include "flash_if.h"
#include "boot_config.h"
#include "flash_layout.h"

int main(void)
{
    console_init();
    console_puts("[STAGE] APP_START slot=B version=0.2.0\n");
    flash_if_init();
    boot_config_state_t st;
    if (boot_config_load(&st) == 0 && st.page.pending_slot == 1) {
        boot_config_t n = st.page;
        n.active_slot = 1;
        n.pending_slot = CONFIG_PENDING_NONE;
        n.boot_count = 0;
        n.flags = 0;
        const image_header_t *h = (const image_header_t *)SLOT_B_ADDR;
        if (h->magic == IMAGE_MAGIC && h->version > n.min_version)
            n.min_version = h->version;   /* mirror the real confirm */
        if (boot_config_save(&st, &n) == 0)
            console_puts("[STAGE] IMAGE_CONFIRMED slot=B\n");
    }
    for (;;) { }
    return 0;
}
