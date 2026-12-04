#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "ff.h"
#include "diskio.h"
#include <stdio.h>

spi_inst_t *sd = spi1;

__attribute((weak)) void init_sdcard_io() {
    puts("init_sdcard_io() not implemented.");
}
__attribute((weak)) void sdcard_io_high_speed(void) {
    puts("sdcard_io_high_speed() not implemented.");
}
__attribute((weak)) void enable_sdcard(void) {
    puts("enable_sdcard() not implemented.");
}
__attribute((weak)) void disable_sdcard(void) {
    puts("disable_sdcard() not implemented.");
}

void spi_clear_rxfifo(spi_inst_t *s) {
    while (spi_is_readable(s)) {
        (void)spi_get_hw(s)->dr;
    }
}

uint8_t sdcard_write(uint8_t b)
{
    uint8_t rx = 0xff;
    spi_write_read_blocking(sd, &b, &rx, 1);
    return rx;
}

void sdcard_init_clock()
{
    for (int i = 0; i < 10; i++)
        sdcard_write(0xff);
}

int sdcard_cmd(uint8_t cmd, uint32_t arg, int crc)
{
    sdcard_write(64 + cmd);
    sdcard_write((arg >> 24) & 0xff);
    sdcard_write((arg >> 16) & 0xff);
    sdcard_write((arg >> 8) & 0xff);
    sdcard_write((arg >> 0) & 0xff);
    sdcard_write(crc);
    int value = 0xff;
    for (int count = 0; count < 100; count++) {
        value = sdcard_write(0xff);
        if (value != 0xff) break;
    }
    return value;
}

int sdcard_r3(void)
{
    int value = 0;
    value = (value << 8) | sdcard_write(0xff);
    value = (value << 8) | sdcard_write(0xff);
    value = (value << 8) | sdcard_write(0xff);
    value = (value << 8) | sdcard_write(0xff);
    return value;
}

int sdcard_readblock(BYTE buffer[], int len)
{
    int value = 0xff;
    for (int count = 0; count < 100000; count++) {
        value = sdcard_write(0xff);
        if (value != 0xff) break;
    }
    if (value != 0xfe)
        return value;

    spi_read_blocking(sd, 0xff, buffer, (size_t)len);
    (void)sdcard_write(0xff); /* CRC1 */
    (void)sdcard_write(0xff); /* CRC2 */
    return 0xfe;
}

int sdcard_writeblock(const BYTE buffer[], int len)
{
    int value = 0xff;
    value = sdcard_write(0xff);
    value = sdcard_write(0xfe);
    for (int i = 0; i < len; i++)
        value = sdcard_write(buffer[i]);
    value = sdcard_write(0x01);
    value = sdcard_write(0x01);
    do {
        value = sdcard_write(0xff);
    } while (value == 0xff);
    int status = value & 0x1f;
    do {
        value = sdcard_write(0xff);
    } while (value != 0xff);
    return status;
}

static DSTATUS sdcard_status = STA_NOINIT;

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv != 0) return STA_NOINIT;

    int value = 0xff;
    int count = 0;

    while (1) {
        count++;
        if (count > 1000) {
            printf("SD init failed after %d tries (last CMD0=0x%02x)\n", count - 1, value);
            sdcard_status = STA_NOINIT;
            return STA_NOINIT;
        }

        init_sdcard_io();
        if (!(spi_get_hw(sd)->cr1 & SPI_SSPCR1_SSE_BITS)) {
            return STA_NOINIT;
        }

        disable_sdcard();
        sdcard_init_clock();
        spi_clear_rxfifo(sd);

        enable_sdcard();
        value = sdcard_cmd(0, 0x00000000, 0x95);
        disable_sdcard();
        sdcard_write(0xff);

        if (value == 0x01) {
            break;
        }
        sleep_ms(2);
    }

    enable_sdcard();
    uint8_t r1_cmd8 = (uint8_t)sdcard_cmd(8, 0x000001aa, 0x87);
    uint32_t r7 = (uint32_t)sdcard_r3();
    disable_sdcard();
    sdcard_write(0xff);

    uint32_t acmd41_arg = (r1_cmd8 == 0x01 && (r7 & 0xfffu) == 0x1aau) ? 0x40000000u : 0x00000000u;

    int acmd_tries = 0;
    do {
        if (++acmd_tries > 1000) {
            printf("ACMD41 timeout (last r1=0x%02x)\n", value);
            sdcard_status = STA_NOINIT;
            return STA_NOINIT;
        }
        enable_sdcard();
        sdcard_cmd(55, 0x00000000, 0x01);
        value = sdcard_cmd(41, acmd41_arg, 0x01);
        disable_sdcard();
        sdcard_write(0xff);
        sleep_ms(1);
    } while (value != 0x00);

    enable_sdcard();
    if (sdcard_cmd(58, 0x00000000, 0x01) == 0x00) {
        (void)sdcard_r3();
    }
    disable_sdcard();
    sdcard_write(0xff);

    enable_sdcard();
    sdcard_cmd(16, 0x00000200, 0x01);
    disable_sdcard();
    sdcard_write(0xff);

    sdcard_io_high_speed();          // card is ready: leave the 400 kHz init clock
    sdcard_status = 0;
    return sdcard_status;
}

DSTATUS disk_status(BYTE pdrv)
{
    if (sdcard_status != 0) {
        sdcard_status = disk_initialize(pdrv);
    }
    enable_sdcard();
    if (sdcard_cmd(58, 0x00000000, 0x01) == 0) {
        sdcard_r3();
        return RES_OK;
    }
    disable_sdcard();

    sdcard_status = STA_NOINIT;
    return disk_initialize(pdrv);
}

#if FF_FS_READONLY == 0
DRESULT disk_write(BYTE pdrv, const BYTE *buffer, LBA_t sector, UINT count)
{
    if (pdrv != 0 || count == 0) return RES_PARERR;
    if (sdcard_status != 0) return RES_NOTRDY;

    int value;
    int status = RES_OK;
    enable_sdcard();
    for (UINT c = 0; c < count; c++) {
        const BYTE *p = &buffer[512u * c];
        value = sdcard_cmd(24, (uint32_t)(sector + c), 0x01);
        if (value != 0) {
            status = RES_ERROR;
            break;
        }
        value = sdcard_writeblock(p, 512);
        if (value != 0x05) {
            status = RES_ERROR;
            break;
        }
    }
    disable_sdcard();
    return status;
}
#endif

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    DRESULT res = RES_ERROR;
    BYTE csd[16];

    if (disk_status(pdrv) & STA_NOINIT)
        return RES_NOTRDY;

    switch (cmd) {
    case CTRL_SYNC:
        return RES_OK;
    case GET_SECTOR_COUNT:
        if (sdcard_cmd(9, 0x00000000, 0x1) != 0)
            break;
        sdcard_readblock(csd, 16);
        {
            int cs = csd[9] + (((int)csd[8]) << 8) + (((int)csd[7]) << 16) + 1;
            *(int *)buff = cs << 9;
        }
        return RES_OK;
    case GET_BLOCK_SIZE:
        *(int *)buff = 256;
        return RES_OK;
    default:
        return RES_PARERR;
    }
    return res;
}

uint32_t g_read_calls = 0;
uint32_t g_read_sectors = 0;
uint32_t g_disk_read_us = 0;

DRESULT disk_read(BYTE pdrv, BYTE *buffer, LBA_t sector, UINT count)
{
    if (pdrv != 0 || count == 0) return RES_PARERR;
    if (sdcard_status != 0) return RES_NOTRDY;

    int value;
    int status = RES_OK;
    enable_sdcard();

    uint32_t t0 = time_us_32();
    g_read_calls++;
    g_read_sectors += count;

    if (count == 1) {
        value = sdcard_cmd(17, (uint32_t)sector, 0x01);
        if (value != 0 || sdcard_readblock(buffer, 512) != 0xfe) {
            status = RES_ERROR;
        }
    } else {
        value = sdcard_cmd(18, (uint32_t)sector, 0x01);
        if (value != 0) {
            status = RES_ERROR;
        } else {
            for (UINT c = 0; c < count; c++) {
                if (sdcard_readblock(&buffer[512u * c], 512) != 0xfe) {
                    status = RES_ERROR;
                    break;
                }
            }
            (void)sdcard_cmd(12, 0x00000000, 0x01);
            for (int i = 0; i < 10000; i++) {
                if (sdcard_write(0xff) == 0xff) break;
            }
        }
    }

    g_disk_read_us += time_us_32() - t0;

    disable_sdcard();
    (void)sdcard_write(0xff);
    return status;
}