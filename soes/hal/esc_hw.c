/*
 * Licensed under the GNU General Public License version 2 with exceptions.
 * See LICENSE file in the project root for full license information
 */

/** \file
 * \brief
 * ESC hardware layer functions for LAN9252 (RP2040 adaptation).
 *
 * Implements the low-level EtherCAT Slave Controller access using
 * the RP2040 SPI interface and GPIO pins for the LAN9252.
 */

#include "esc.h"
#include <string.h>
#include "esc_hw_rp2040.h"
#include "pico/stdlib.h"

#ifndef BIT
#define BIT(x) (1U << (x))
#endif

#define ESC_CMD_SERIAL_WRITE     0x02
#define ESC_CMD_SERIAL_READ      0x03
#define ESC_CMD_FAST_READ        0x0B
#define ESC_CMD_RESET_SQI        0xFF

#define ESC_CMD_FAST_READ_DUMMY  1
#define ESC_CMD_ADDR_INC         BIT(6)

#define ESC_PRAM_RD_FIFO_REG     0x000
#define ESC_PRAM_WR_FIFO_REG     0x020
#define ESC_PRAM_RD_ADDR_LEN_REG 0x308
#define ESC_PRAM_RD_CMD_REG      0x30C
#define ESC_PRAM_WR_ADDR_LEN_REG 0x310
#define ESC_PRAM_WR_CMD_REG      0x314

#define ESC_PRAM_CMD_BUSY        BIT(31)
#define ESC_PRAM_CMD_ABORT       BIT(30)

#define ESC_PRAM_CMD_CNT(x)      ((x >> 8) & 0x1F)
#define ESC_PRAM_CMD_AVAIL       BIT(0)

#define ESC_PRAM_SIZE(x)         ((x) << 16)
#define ESC_PRAM_ADDR(x)         ((x) << 0)

#define ESC_CSR_DATA_REG         0x300
#define ESC_CSR_CMD_REG          0x304

#define ESC_CSR_CMD_BUSY         BIT(31)
#define ESC_CSR_CMD_READ         (BIT(31) | BIT(30))
#define ESC_CSR_CMD_WRITE        BIT(31)
#define ESC_CSR_CMD_SIZE(x)      (x << 16)

#define ESC_RESET_CTRL_REG       0x1F8
#define ESC_RESET_CTRL_RST       BIT(6)

/* ------------------------------------------------------------------------- */
/*  Local low-level helpers                                                  */
/* ------------------------------------------------------------------------- */

/* LAN9252 single write (32-bit) */
static void lan9252_write_32(uint16_t address, uint32_t val)
{
    uint8_t data[7];

    data[0] = ESC_CMD_SERIAL_WRITE;
    data[1] = (address >> 8) & 0xFF;
    data[2] = (address & 0xFF);
    data[3] = (val & 0xFF);
    data[4] = (val >> 8) & 0xFF;
    data[5] = (val >> 16) & 0xFF;
    data[6] = (val >> 24) & 0xFF;

    lan9252_cs_assert();
    lan9252_spi_transfer(data, NULL, sizeof(data));
    lan9252_cs_deassert();
}

/* LAN9252 single read (32-bit) */
static uint32_t lan9252_read_32(uint32_t address)
{
    uint8_t tx[4];
    uint8_t rx[4];

    tx[0] = ESC_CMD_FAST_READ;
    tx[1] = (address >> 8) & 0xFF;
    tx[2] = (address & 0xFF);
    tx[3] = ESC_CMD_FAST_READ_DUMMY;

    lan9252_cs_assert();
    lan9252_spi_transfer(tx, NULL, sizeof(tx));     // send command + address
    lan9252_spi_transfer(NULL, rx, sizeof(rx));     // read 4 bytes back
    lan9252_cs_deassert();

    return ((uint32_t)rx[3] << 24) |
           ((uint32_t)rx[2] << 16) |
           ((uint32_t)rx[1] << 8)  |
           ((uint32_t)rx[0]);
}

/* ------------------------------------------------------------------------- */
/*  ESC CSR/PRAM access functions                                            */
/* ------------------------------------------------------------------------- */

static void ESC_read_csr(uint16_t address, void *buf, uint16_t len)
{
    uint32_t value = (ESC_CSR_CMD_READ | ESC_CSR_CMD_SIZE(len) | address);

    lan9252_write_32(ESC_CSR_CMD_REG, value);

    do {
        value = lan9252_read_32(ESC_CSR_CMD_REG);
    } while (value & ESC_CSR_CMD_BUSY);

    value = lan9252_read_32(ESC_CSR_DATA_REG);
    memcpy(buf, &value, len);
}

static void ESC_write_csr(uint16_t address, void *buf, uint16_t len)
{
    uint32_t value;
    memcpy(&value, buf, len);

    lan9252_write_32(ESC_CSR_DATA_REG, value);
    value = (ESC_CSR_CMD_WRITE | ESC_CSR_CMD_SIZE(len) | address);
    lan9252_write_32(ESC_CSR_CMD_REG, value);

    do {
        value = lan9252_read_32(ESC_CSR_CMD_REG);
    } while (value & ESC_CSR_CMD_BUSY);
}

/* Process RAM read */
static void ESC_read_pram(uint16_t address, void *buf, uint16_t len)
{
    uint32_t value;
    uint8_t *temp_buf = buf;
    uint16_t byte_offset = 0;
    uint8_t fifo_cnt, first_byte_position, temp_len, data[4];

    /* Abort any previous command */
    value = ESC_PRAM_CMD_ABORT;
    lan9252_write_32(ESC_PRAM_RD_CMD_REG, value);

    do {
        value = lan9252_read_32(ESC_PRAM_RD_CMD_REG);
    } while (value & ESC_PRAM_CMD_BUSY);

    value = ESC_PRAM_SIZE(len) | ESC_PRAM_ADDR(address);
    lan9252_write_32(ESC_PRAM_RD_ADDR_LEN_REG, value);

    value = ESC_PRAM_CMD_BUSY;
    lan9252_write_32(ESC_PRAM_RD_CMD_REG, value);

    do {
        value = lan9252_read_32(ESC_PRAM_RD_CMD_REG);
    } while ((value & ESC_PRAM_CMD_AVAIL) == 0);

    fifo_cnt = ESC_PRAM_CMD_CNT(value);
    value = lan9252_read_32(ESC_PRAM_RD_FIFO_REG);
    fifo_cnt--;

    first_byte_position = (address & 0x03);
    temp_len = ((4 - first_byte_position) > len) ? len : (4 - first_byte_position);

    memcpy(temp_buf, ((uint8_t *)&value + first_byte_position), temp_len);
    len -= temp_len;
    byte_offset += temp_len;

    /* Continue reading FIFO */
    data[0] = ESC_CMD_FAST_READ;
    data[1] = (ESC_PRAM_RD_FIFO_REG >> 8) & 0xFF;
    data[2] = (ESC_PRAM_RD_FIFO_REG & 0xFF);
    data[3] = ESC_CMD_FAST_READ_DUMMY;

    lan9252_cs_assert();
    lan9252_spi_transfer(data, NULL, sizeof(data));

    while (len > 0) {
        temp_len = (len > 4) ? 4 : len;
        lan9252_spi_transfer(NULL, temp_buf + byte_offset, 4); // always 4-byte read
        fifo_cnt--;
        len -= temp_len;
        byte_offset += temp_len;
    }

    lan9252_cs_deassert();
}

/* Process RAM write */
static void ESC_write_pram(uint16_t address, void *buf, uint16_t len)
{
    uint32_t value;
    uint8_t *temp_buf = buf;
    uint16_t byte_offset = 0;
    uint8_t fifo_cnt, first_byte_position, temp_len, data[3];

    value = ESC_PRAM_CMD_ABORT;
    lan9252_write_32(ESC_PRAM_WR_CMD_REG, value);

    do {
        value = lan9252_read_32(ESC_PRAM_WR_CMD_REG);
    } while (value & ESC_PRAM_CMD_BUSY);

    value = ESC_PRAM_SIZE(len) | ESC_PRAM_ADDR(address);
    lan9252_write_32(ESC_PRAM_WR_ADDR_LEN_REG, value);

    value = ESC_PRAM_CMD_BUSY;
    lan9252_write_32(ESC_PRAM_WR_CMD_REG, value);

    do {
        value = lan9252_read_32(ESC_PRAM_WR_CMD_REG);
    } while ((value & ESC_PRAM_CMD_AVAIL) == 0);

    fifo_cnt = ESC_PRAM_CMD_CNT(value);
    first_byte_position = (address & 0x03);
    temp_len = ((4 - first_byte_position) > len) ? len : (4 - first_byte_position);

    memcpy(((uint8_t *)&value + first_byte_position), temp_buf, temp_len);
    lan9252_write_32(ESC_PRAM_WR_FIFO_REG, value);

    len -= temp_len;
    byte_offset += temp_len;
    fifo_cnt--;

    data[0] = ESC_CMD_SERIAL_WRITE;
    data[1] = (ESC_PRAM_WR_FIFO_REG >> 8) & 0xFF;
    data[2] = (ESC_PRAM_WR_FIFO_REG & 0xFF);

    lan9252_cs_assert();
    lan9252_spi_transfer(data, NULL, sizeof(data));

    while (len > 0) {
        temp_len = (len > 4) ? 4 : len;
        value = 0;
        memcpy(&value, temp_buf + byte_offset, temp_len);
        lan9252_spi_transfer((uint8_t *)&value, NULL, sizeof(value));

        fifo_cnt--;
        len -= temp_len;
        byte_offset += temp_len;
    }

    lan9252_cs_deassert();
}

/* ------------------------------------------------------------------------- */
/*  Public ESC interface for SOES                                            */
/* ------------------------------------------------------------------------- */

void ESC_read(uint16_t address, void *buf, uint16_t len)
{
    if (address >= 0x1000) {
        ESC_read_pram(address, buf, len);
    } else {
        uint16_t size;
        uint8_t *temp_buf = buf;

        while (len > 0) {
            size = (len > 4) ? 4 : len;

            if (address & BIT(0)) {
                size = 1;
            } else if (address & BIT(1)) {
                size = (size & BIT(0)) ? 1 : 2;
            } else if (size == 3) {
                size = 1;
            }

            ESC_read_csr(address, temp_buf, size);
            len -= size;
            temp_buf += size;
            address += size;
        }
    }

    ESC_read_csr(ESCREG_ALEVENT, (void *)&ESCvar.ALevent, sizeof(ESCvar.ALevent));
    ESCvar.ALevent = etohs(ESCvar.ALevent);
}

void ESC_write(uint16_t address, void *buf, uint16_t len)
{
    if (address >= 0x1000) {
        ESC_write_pram(address, buf, len);
    } else {
        uint16_t size;
        uint8_t *temp_buf = buf;

        while (len > 0) {
            size = (len > 4) ? 4 : len;

            if (address & BIT(0)) {
                size = 1;
            } else if (address & BIT(1)) {
                size = (size & BIT(0)) ? 1 : 2;
            } else if (size == 3) {
                size = 1;
            }

            ESC_write_csr(address, temp_buf, size);
            len -= size;
            temp_buf += size;
            address += size;
        }
    }

    ESC_read_csr(ESCREG_ALEVENT, (void *)&ESCvar.ALevent, sizeof(ESCvar.ALevent));
    ESCvar.ALevent = etohs(ESCvar.ALevent);
}

/* Reset ESC core (optional external reset) */
void ESC_reset(void)
{
    lan9252_reset_assert();
    sleep_ms(10);
    lan9252_reset_deassert();
}

/* Initialize ESC hardware for RP2040 */
void ESC_init(const esc_cfg_t *config)
{
    (void)config;

    uint32_t value;

    lan9252_hw_init();
    lan9252_attach_irq();

    /* Optional hardware reset */
    lan9252_reset_assert();
    sleep_ms(10);
    lan9252_reset_deassert();
    sleep_ms(5);

    /* Reset EtherCAT core via register */
    lan9252_write_32(ESC_RESET_CTRL_REG, ESC_RESET_CTRL_RST);
    do {
        value = lan9252_read_32(ESC_RESET_CTRL_REG);
    } while (value & ESC_RESET_CTRL_RST);
}
