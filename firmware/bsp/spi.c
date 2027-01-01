/* spi.c — see spi.h for the transaction discipline and why SPE is
 * toggled at chip-select boundaries (spike S4). */
#include "spi.h"
#include "stm32f746.h"

#define SPI_POLL_LIMIT 100000u
#define CS_PIN 4u   /* PA4 */

void spi_init(void)
{
    RCC_AHB1ENR |= RCC_AHB1ENR_GPIOA;
    RCC_APB2ENR |= RCC_APB2ENR_SPI1;

    /* PA4 output (CS, idle high); PA5/6/7 alternate function 5. */
    GPIO_MODER(GPIOA_BASE) =
        (GPIO_MODER(GPIOA_BASE) & ~((3u << 8) | (3u << 10) | (3u << 12) | (3u << 14)))
        | ((1u << 8) | (2u << 10) | (2u << 12) | (2u << 14));
    GPIO_AFRL(GPIOA_BASE) =
        (GPIO_AFRL(GPIOA_BASE) & ~((0xFu << 20) | (0xFu << 24) | (0xFu << 28)))
        | ((5u << 20) | (5u << 24) | (5u << 28));
    GPIO_BSRR(GPIOA_BASE) = (1u << CS_PIN);

    S_CR2 = S_CR2_DS_8BIT | S_CR2_FRXTH;
    /* Master, baud = fPCLK/8, software slave management. */
    S_CR1 = S_CR1_SSM | S_CR1_SSI | (2u << 3) | S_CR1_MSTR;
    S_CR1 |= S_CR1_SPE;
}

void spi_cs(int asserted)
{
    /* Plain GPIO chip select, exactly as on hardware: the flash
     * frames one command per CS window (in Renode the platform wires
     * PA4 to the flash model's chip-select input — spike S4). */
    GPIO_BSRR(GPIOA_BASE) = asserted ? (1u << (CS_PIN + 16)) : (1u << CS_PIN);
}

int spi_xfer(const uint8_t *tx, uint8_t *rx, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        uint32_t t = SPI_POLL_LIMIT;
        while (!(S_SR & S_SR_TXE) && --t) { }
        if (!t) return SPI_ERR_TIMEOUT;
        S_DR8 = tx ? tx[i] : 0xFFu;
        t = SPI_POLL_LIMIT;
        while (!(S_SR & S_SR_RXNE) && --t) { }
        if (!t) return SPI_ERR_TIMEOUT;
        uint8_t in = S_DR8;
        if (rx) rx[i] = in;
    }
    return SPI_OK;
}
