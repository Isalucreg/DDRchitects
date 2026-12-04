// SD card SPI wiring for the DDRchitects game (Proton RP2350B).
// Implements the five hooks that diskio.c leaves as weak stubs.
//
// The SD slot of one of the ILI9341 TFT modules (the MSP2202 "SD_*" pins) is
// wired to the SPI1 pin group GP28..GP31, which does not collide with
//   UART GP0/GP1, NeoTrellis I2C GP2/GP3, TFTs GP15..GP23 (SPI0),
//   audio PWM GP36, SWD GP24, debounce GP21/GP26.
//
//   SD_MISO -> GP28  (SPI1 RX)   + 10 kOhm pull-up to 3.3 V
//   SD_CS   -> GP29  (SPI1 CSn, driven as plain GPIO)
//   SD_SCK  -> GP30  (SPI1 SCK)
//   SD_MOSI -> GP31  (SPI1 TX)
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"

#define SD_MISO 28
#define SD_CS   29
#define SD_SCK  30
#define SD_MOSI 31

#define SD_SLOW_HZ 400000     // required while the card is being initialised
#define SD_FAST_HZ 12000000   // after init

extern spi_inst_t *sd;        // defined in diskio.c (spi1)

void init_spi_sdcard(void)
{
    gpio_set_function(SD_MISO, GPIO_FUNC_SPI);
    gpio_set_function(SD_SCK,  GPIO_FUNC_SPI);
    gpio_set_function(SD_MOSI, GPIO_FUNC_SPI);

    gpio_init(SD_CS);
    gpio_set_dir(SD_CS, GPIO_OUT);
    gpio_put(SD_CS, 1);

    spi_init(sd, SD_SLOW_HZ);
    spi_set_format(sd, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

// Deselect the card: CS high, clock out one dummy byte, and park MOSI high.
void disable_sdcard(void)
{
    gpio_put(SD_CS, 1);
    uint8_t b = 0xff;
    spi_write_blocking(sd, &b, 1);
    gpio_set_function(SD_MOSI, GPIO_FUNC_SIO);
    gpio_set_dir(SD_MOSI, GPIO_OUT);
    gpio_put(SD_MOSI, 1);
}

// Select the card: MOSI back to the SPI block, CS low.
void enable_sdcard(void)
{
    gpio_set_function(SD_MOSI, GPIO_FUNC_SPI);
    gpio_put(SD_CS, 0);
}

void sdcard_io_high_speed(void)
{
    spi_set_baudrate(sd, SD_FAST_HZ);
}

void init_sdcard_io(void)
{
    init_spi_sdcard();
    disable_sdcard();
}

// ---- shared mount + lock ---------------------------------------------------
#include <stdio.h>
#include "pico/mutex.h"
#include "sd_io.h"

auto_init_mutex(sd_mutex);       // ready before either core runs
static FATFS   sd_fs;
static bool    sd_is_mounted = false;

void sd_lock(void)
{
    mutex_enter_blocking(&sd_mutex);
}

void sd_unlock(void)
{
    mutex_exit(&sd_mutex);
}

bool sd_ensure_mounted(void)
{
    if (sd_is_mounted) return true;
    FRESULT r = f_mount(&sd_fs, "", 1);
    if (r != FR_OK) {
        printf("SD mount failed (FatFs error %d)\n", (int)r);
        return false;
    }
    sd_is_mounted = true;
    return true;
}
