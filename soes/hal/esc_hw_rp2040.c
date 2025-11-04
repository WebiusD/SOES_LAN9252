// esc_hw_rp2040.c  -- snippet for RP2040 (Pico SDK)
#include <stdint.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/irq.h"
#include "esc_hw_rp2040.h"

#define LAN9252_SPI_PORT  spi0
#define LAN9252_SCK_PIN   18   // example
#define LAN9252_MOSI_PIN  19
#define LAN9252_MISO_PIN  16
#define LAN9252_CS_PIN    17
#define LAN9252_nINT_PIN  20
#define LAN9252_nRST_PIN  21

// choose SPI mode that matches the LAN9252 config (0..3)
#define SPI_MODE_POLARITY 0 // CPOL
#define SPI_MODE_PHASE    0 // CPHA

// Initialize SPI and GPIOs
void lan9252_hw_init(void)
{
    // stdio init if you want prints:
    stdio_init_all();

    // SPI init
    spi_init(LAN9252_SPI_PORT, 2000 * 1000); // 2 MHz for bring-up
    // Format: 8 bits, CPOL/CPHA, MSB first
    uint32_t clk_polarity = SPI_MODE_POLARITY ? SPI_CPOL_1 : SPI_CPOL_0;
    uint32_t clk_phase    = SPI_MODE_PHASE    ? SPI_CPHA_1 : SPI_CPHA_0;
    // pico SDK spi_set_format takes mode flags in a single call:
    spi_set_format(LAN9252_SPI_PORT, 8,
                   (SPI_MODE_PHASE ? 1 : 0), // cpha: 0 or 1
                   (SPI_MODE_POLARITY ? 1 : 0), // cpol: 0 or 1
                   SPI_MSB_FIRST);

    // Set pins
    gpio_set_function(LAN9252_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(LAN9252_MOSI_PIN, GPIO_FUNC_SPI);
    gpio_set_function(LAN9252_MISO_PIN, GPIO_FUNC_SPI);

    // CS as GPIO output (manual control)
    gpio_init(LAN9252_CS_PIN);
    gpio_set_dir(LAN9252_CS_PIN, GPIO_OUT);
    gpio_put(LAN9252_CS_PIN, 1); // deassert (active low CS)

    // reset pin
    gpio_init(LAN9252_nRST_PIN);
    gpio_set_dir(LAN9252_nRST_PIN, GPIO_OUT);
    gpio_put(LAN9252_nRST_PIN, 1);

    // nINT input w/ IRQ on falling edge (LAN9252 drives low)
    gpio_init(LAN9252_nINT_PIN);
    gpio_set_dir(LAN9252_nINT_PIN, GPIO_IN);
    gpio_pull_up(LAN9252_nINT_PIN);
    // attach IRQ later to a handler that will inform SOES (see below)
}

// Simple blocking transfer helper
void lan9252_cs_assert(void)  { gpio_put(LAN9252_CS_PIN, 0); }
void lan9252_cs_deassert(void){ gpio_put(LAN9252_CS_PIN, 1); }

int lan9252_spi_transfer(const uint8_t *tx, uint8_t *rx, size_t len)
{
    // Make sure CS is controlled manually for deterministic framing
    spi_write_read_blocking(LAN9252_SPI_PORT, tx, rx, len);
    return 0;
}

// Example: read register routines expected by driver: (illustrative)
int esc_read_bytes(uint32_t address, uint8_t *buf, uint32_t len)
{
    // The LAN9252 SPI protocol requires a command header per datasheet.
    // The existing SOES driver sends constructed command bytes; if you use the
    // SOES lan9252 HAL you only need to provide a read/write primitive used by that HAL.
    // This function is a simplified example that asserts CS, performs transfer, deasserts.
    uint8_t cmd[8];
    // fill cmd with LAN9252 opcodes and address (per LAN9252 datasheet)
    // NOTE: actual header format belongs in the lan9252 HAL. This is an example stub.
    lan9252_cs_assert();
    // send header then read data
    spi_write_blocking(LAN9252_SPI_PORT, cmd, 4);
    spi_read_blocking(LAN9252_SPI_PORT, 0x00, buf, len);
    lan9252_cs_deassert();
    return 0;
}

// IRQ handler (called on falling edge of nINT)
void gpio_callback(uint gpio, uint32_t events) {
    if (gpio == LAN9252_nINT_PIN) {
        // notify SOES: typically set a flag or call the hal-provided function,
        // e.g. esc_int_handler(); // implement in your HAL wrapper to wake SOES.
    }
}

// attach IRQ
void lan9252_attach_irq(void) {
    gpio_set_irq_enabled_with_callback(LAN9252_nINT_PIN,
        GPIO_IRQ_EDGE_FALL, true, &gpio_callback);
}

// reset sequence
void lan9252_reset_assert(void)   { gpio_put(LAN9252_nRST_PIN, 0); }
void lan9252_reset_deassert(void) { gpio_put(LAN9252_nRST_PIN, 1); }
