/* Host tests for the SPI NOR protocol driver against a fake chip
 * that decodes the command stream over a RAM array. The fake applies
 * real NOR rules: page program wraps inside the 256-byte page (so a
 * driver that fails to split a cross-page write corrupts data and
 * fails here), programming only clears bits, erase restores 0xFF. */
#include "unity.h"
#include "spi_nor.h"
#include <string.h>

#define FAKE_SIZE (1u << 20)
static uint8_t fake_mem[FAKE_SIZE];
static int fake_wel;
static int fake_dead;              /* nonzero: bus returns 0xFF always */

/* decoder state, reset on every CS assert */
static uint8_t d_cmd;
static uint32_t d_count;           /* bytes seen after the command */
static uint32_t d_addr;
static uint32_t d_page_base;

static void fake_cs(void *ctx, int asserted)
{
    (void)ctx;
    if (asserted) { d_cmd = 0; d_count = 0; d_addr = 0; }
}

static int fake_xfer(void *ctx, const uint8_t *tx, uint8_t *rx, uint32_t len)
{
    (void)ctx;
    for (uint32_t i = 0; i < len; i++) {
        uint8_t in = tx ? tx[i] : 0xFF;
        uint8_t out = 0xFF;
        if (fake_dead) { if (rx) rx[i] = 0xFF; continue; }
        if (d_cmd == 0) {
            d_cmd = in; d_count = 0;
            if (d_cmd == 0x06) fake_wel = 1;               /* WREN */
            if (rx) rx[i] = 0xFF;
            continue;
        }
        switch (d_cmd) {
        case 0x9F: {                                        /* RDID */
            static const uint8_t id[3] = { 0x20, 0xBB, 0x14 };
            out = d_count < 3 ? id[d_count] : 0xFF;
            break;
        }
        case 0x05:                                          /* RDSR */
            out = fake_wel ? 0x02 : 0x00;                   /* WIP always 0 */
            break;
        case 0x03:                                          /* READ */
            if (d_count < 3) { d_addr = (d_addr << 8) | in; }
            else out = fake_mem[d_addr++];
            break;
        case 0x02:                                          /* PP */
            if (d_count < 3) {
                d_addr = (d_addr << 8) | in;
                if (d_count == 2) d_page_base = d_addr & ~0xFFu;
            } else {
                uint32_t a = d_page_base | (d_addr & 0xFFu);  /* page wrap */
                fake_mem[a] &= in;
                d_addr++;
            }
            break;
        case 0x20:                                          /* SE 4 KiB */
            if (d_count < 3) {
                d_addr = (d_addr << 8) | in;
                if (d_count == 2) {
                    memset(&fake_mem[d_addr & ~0xFFFu], 0xFF, 4096);
                    fake_wel = 0;
                }
            }
            break;
        default: break;
        }
        d_count++;
        if (rx) rx[i] = out;
    }
    return 0;
}

static spi_nor_t dev;

static void setup_dev(void)
{
    memset(fake_mem, 0xFF, sizeof fake_mem);
    fake_wel = 0; fake_dead = 0;
    spi_nor_bus_t bus = { 0, fake_xfer, fake_cs };
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_init(&dev, &bus));
}

void test_nor_init_and_capacity(void)
{
    setup_dev();
    TEST_ASSERT_EQUAL_UINT8(0x20, dev.jedec[0]);
    TEST_ASSERT_EQUAL_UINT32(1u << 20, dev.capacity);
}

void test_nor_init_dead_bus(void)
{
    fake_dead = 1;
    spi_nor_bus_t bus = { 0, fake_xfer, fake_cs };
    spi_nor_t d2;
    TEST_ASSERT_EQUAL(SPI_NOR_ERR_NODEV, spi_nor_init(&d2, &bus));
}

void test_nor_program_readback_cross_page(void)
{
    setup_dev();
    uint8_t data[300], got[300];
    for (int i = 0; i < 300; i++) data[i] = (uint8_t)(i * 7 + 3);
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_program(&dev, 200, data, 300));
    memset(got, 0, sizeof got);
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_read(&dev, 200, got, 300));
    TEST_ASSERT_EQUAL_MEMORY(data, got, 300);
}

void test_nor_program_and_semantics(void)
{
    setup_dev();
    uint8_t v = 0xF0, got = 0;
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_program(&dev, 0x1000, &v, 1));
    v = 0x0F;
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_program(&dev, 0x1000, &v, 1));
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_read(&dev, 0x1000, &got, 1));
    TEST_ASSERT_EQUAL_UINT8(0x00, got);   /* bits only clear */
}

void test_nor_erase_subsector(void)
{
    setup_dev();
    uint8_t data[16], got[16];
    memset(data, 0x5A, sizeof data);
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_program(&dev, 0x0800, data, 16));
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_program(&dev, 0x1800, data, 16));
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_erase_subsector(&dev, 0x0800));
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_read(&dev, 0x0800, got, 16));
    for (int i = 0; i < 16; i++) TEST_ASSERT_EQUAL_UINT8(0xFF, got[i]);
    TEST_ASSERT_EQUAL(SPI_NOR_OK, spi_nor_read(&dev, 0x1800, got, 16));
    TEST_ASSERT_EQUAL_UINT8(0x5A, got[0]);   /* neighbour untouched */
}

void test_nor_param_errors(void)
{
    setup_dev();
    uint8_t b[4];
    TEST_ASSERT_EQUAL(SPI_NOR_ERR_PARAM, spi_nor_read(&dev, (1u << 20) - 2, b, 4));
    TEST_ASSERT_EQUAL(SPI_NOR_ERR_PARAM, spi_nor_program(&dev, 1u << 20, b, 1));
    TEST_ASSERT_EQUAL(SPI_NOR_ERR_PARAM, spi_nor_erase_subsector(&dev, 1u << 20));
}

void suite_spi_nor(void)
{
    RUN_TEST(test_nor_init_and_capacity);
    RUN_TEST(test_nor_init_dead_bus);
    RUN_TEST(test_nor_program_readback_cross_page);
    RUN_TEST(test_nor_program_and_semantics);
    RUN_TEST(test_nor_erase_subsector);
    RUN_TEST(test_nor_param_errors);
}
