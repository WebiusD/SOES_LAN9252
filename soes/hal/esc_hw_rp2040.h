#ifndef ESC_HW_RP2040_H_
#define ESC_HW_RP2040_H_

#include <stdint.h>
#include "hardware/gpio.h"

void lan9252_hw_init(void);

void lan9252_cs_assert(void);
void lan9252_cs_deassert(void);

int lan9252_spi_transfer(const uint8_t *tx, uint8_t *rx, size_t len);
int esc_read_bytes(uint32_t address, uint8_t *buf, uint32_t len);

void gpio_callback(uint gpio, uint32_t events);
void lan9252_attach_irq(void);

void lan9252_reset_assert(void);
void lan9252_reset_deassert(void);

#endif /* ESC_HW_RP2040_H_ */