#include "i2c.h"
#include "stm32f746.h"

#define I2C_POLL_LIMIT 100000u

void i2c_init(void)
{
    RCC_AHB1ENR |= RCC_AHB1ENR_GPIOB;
    RCC_APB1ENR |= RCC_APB1ENR_I2C1;
    GPIO_MODER(GPIOB_BASE) = (GPIO_MODER(GPIOB_BASE) & ~((3u << 12) | (3u << 14)))
                             | ((2u << 12) | (2u << 14));     /* PB6/PB7 AF */
    GPIO_OTYPER(GPIOB_BASE) |= (1u << 6) | (1u << 7);         /* open-drain */
    GPIO_AFRL(GPIOB_BASE) = (GPIO_AFRL(GPIOB_BASE) & ~((0xFu << 24) | (0xFu << 28)))
                            | ((4u << 24) | (4u << 28));      /* AF4 */
    I_TIMINGR = 0x00303D5Bu;   /* ~100 kHz at 16 MHz I2CCLK (RM0410 table) */
    I_CR1 = I_CR1_PE;
}

static uint32_t s_errors;

uint32_t i2c_error_count(void)
{
    return s_errors;
}

void i2c_bus_recover(void)
{
    /* Take the pins back from the peripheral: PB6 = SCL as a GPIO
     * output, PB7 = SDA left as input (released; the pull-up holds it
     * unless the stuck slave is driving it). 9 clocks shift out any
     * partial byte; then drive a STOP condition and hand the pins
     * back to the peripheral. */
    I_CR1 &= ~I_CR1_PE;
    GPIO_MODER(GPIOB_BASE) = (GPIO_MODER(GPIOB_BASE) & ~(3u << 12)) | (1u << 12);
    for (int i = 0; i < 9; i++) {
        GPIO_BSRR(GPIOB_BASE) = (1u << (6 + 16));   /* SCL low */
        for (volatile int d = 0; d < 200; d++) { }
        GPIO_BSRR(GPIOB_BASE) = (1u << 6);          /* SCL high */
        for (volatile int d = 0; d < 200; d++) { }
    }
    i2c_init();
}

/* One place where failures become visible: every failed transaction
 * is counted, and a timeout additionally triggers bus recovery. */
static int note_result(int rc)
{
    if (rc != I2C_OK) {
        s_errors++;
        if (rc == I2C_ERR_TIMEOUT) i2c_bus_recover();
    }
    return rc;
}

static int wait_flag(uint32_t flag)
{
    uint32_t t = I2C_POLL_LIMIT;
    while (!(I_ISR & flag)) {
        if (I_ISR & I_ISR_NACKF) return I2C_ERR_NACK;
        if (--t == 0) return I2C_ERR_TIMEOUT;
    }
    return I2C_OK;
}

static int wait_stop(void)
{
    int rc = wait_flag(I_ISR_STOPF);
    I_ICR = I_ICR_STOPCF | I_ICR_NACKCF;
    return rc;
}

int i2c_write(uint8_t addr7, const uint8_t *data, uint32_t len)
{
    I_CR2 = ((uint32_t)addr7 << 1) | (len << 16) | I_CR2_START;
    for (uint32_t i = 0; i < len; i++) {
        int rc = wait_flag(I_ISR_TXIS);
        if (rc) { I_CR2 |= I_CR2_STOP; wait_stop(); return note_result(rc); }
        I_TXDR = data[i];
    }
    int rc = wait_flag(I_ISR_TC);
    I_CR2 |= I_CR2_STOP;
    int rc2 = wait_stop();
    return note_result(rc ? rc : rc2);
}

int i2c_write_read(uint8_t addr7, uint8_t reg, uint8_t *data, uint32_t len)
{
    I_CR2 = ((uint32_t)addr7 << 1) | (1u << 16) | I_CR2_START;
    int rc = wait_flag(I_ISR_TXIS);
    if (rc) { I_CR2 |= I_CR2_STOP; wait_stop(); return note_result(rc); }
    I_TXDR = reg;
    rc = wait_flag(I_ISR_TC);
    if (rc) { I_CR2 |= I_CR2_STOP; wait_stop(); return note_result(rc); }
    I_CR2 = ((uint32_t)addr7 << 1) | I_CR2_RD_WRN | (len << 16) | I_CR2_START;
    for (uint32_t i = 0; i < len; i++) {
        rc = wait_flag(I_ISR_RXNE);
        if (rc) { I_CR2 |= I_CR2_STOP; wait_stop(); return note_result(rc); }
        data[i] = (uint8_t)I_RXDR;
    }
    rc = wait_flag(I_ISR_TC);
    I_CR2 |= I_CR2_STOP;
    int rc2 = wait_stop();
    return note_result(rc ? rc : rc2);
}
