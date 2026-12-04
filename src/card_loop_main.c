// SD wiring diagnostic (env card_loop). Three steps, prints on serial:
//  1. MISO idle level with internal pull-down  -> tells if the 10k pull-up is wired
//  2. SPI loopback: jumper GP31 (MOSI) to GP28 (MISO), card REMOVED
//  3. Raw reply to CMD0 from the card (jumper removed, module wired, card in)
#ifdef CARD_LOOP
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"

#define MISO 28
#define CS   29
#define SCK  30
#define MOSI 31

extern void init_sdcard_io(void);
extern void enable_sdcard(void);
extern void disable_sdcard(void);

static uint8_t xfer(uint8_t b) { uint8_t r = 0; spi_write_read_blocking(spi1, &b, &r, 1); return r; }

static int cmd(uint8_t c, uint32_t arg, uint8_t crc)
{
    xfer(0x40 | c);
    xfer(arg >> 24); xfer(arg >> 16); xfer(arg >> 8); xfer(arg);
    xfer(crc);
    for (int i = 0; i < 100; i++) { uint8_t r = xfer(0xff); if (r != 0xff) return r; }
    return 0xff;
}

int main(void)
{
    stdio_init_all();
    sleep_ms(3000);
    printf("\n=== SD wiring diagnostic ===\n");

    // 1. pull-up check
    gpio_init(MISO); gpio_set_dir(MISO, GPIO_IN);
    gpio_pull_down(MISO); sleep_ms(5);
    int a = gpio_get(MISO);
    gpio_pull_up(MISO); sleep_ms(5);
    int b = gpio_get(MISO);
    gpio_disable_pulls(MISO);
    printf("1) GP28 with internal pull-down reads %d, with pull-up reads %d\n", a, b);
    if (a == 1) printf("   -> HIGH even when pulled down: external pull-up to 3.3V is present (good)\n");
    else        printf("   -> LOW when pulled down: NO external pull-up (or MISO shorted to GND). Add 10k GP28 -> 3.3V\n");

    // SPI1 on the SD pins
    gpio_set_function(MISO, GPIO_FUNC_SPI);
    gpio_set_function(SCK,  GPIO_FUNC_SPI);
    gpio_set_function(MOSI, GPIO_FUNC_SPI);
    gpio_init(CS); gpio_set_dir(CS, GPIO_OUT); gpio_put(CS, 1);
    spi_init(spi1, 400000);
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

    // 2. loopback
    int ok = 0;
    const uint8_t pat[] = { 0x00, 0x55, 0xAA, 0xFF, 0x12, 0x34, 0x80, 0x01 };
    for (unsigned i = 0; i < sizeof pat; i++) if (xfer(pat[i]) == pat[i]) ok++;
    printf("2) Loopback (needs jumper GP31->GP28, card out): %d/%u bytes matched\n", ok, (unsigned)sizeof pat);
    if (ok == (int)sizeof pat) printf("   -> Proton SPI pins GP28/GP30/GP31 work. Jumper test passed.\n");
    else printf("   -> No loopback: jumper not in place, or those pins are not reaching the SPI block.\n");

    // 3. CMD0 raw reply
    for (int i = 0; i < 10; i++) xfer(0xff);        // 80 clocks, CS high
    gpio_put(CS, 0);
    const uint8_t cmd0[] = { 0x40, 0, 0, 0, 0, 0x95 };
    for (int i = 0; i < 6; i++) xfer(cmd0[i]);
    printf("3) Reply bytes to CMD0 (want 01 within the first 8):");
    int got01 = 0;
    for (int i = 0; i < 10; i++) { uint8_t r = xfer(0xff); printf(" %02x", r); if (r == 0x01) got01 = 1; }
    gpio_put(CS, 1);
    printf("\n   -> %s\n", got01 ? "CARD ANSWERED - wiring is good" :
           "all ff = nothing answers; all 00 = MISO stuck low; check wires, CS (GP29), power, card");

    // 4. Same start-up sequence the file system driver uses, printing every reply
    printf("4) Driver-style start-up (jumper removed, card in):\n");
    init_sdcard_io();
    disable_sdcard();
    for (int i = 0; i < 10; i++) xfer(0xff);
    enable_sdcard();
    int r0 = cmd(0, 0, 0x95);
    disable_sdcard(); xfer(0xff);
    printf("   CMD0  -> %02x (want 01)\n", r0);
    enable_sdcard();
    int r8 = cmd(8, 0x1aa, 0x87);
    uint8_t r7[4];
    for (int i = 0; i < 4; i++) r7[i] = xfer(0xff);
    disable_sdcard(); xfer(0xff);
    printf("   CMD8  -> %02x  r7 = %02x %02x %02x %02x (want 01, 00 00 01 aa)\n", r8, r7[0], r7[1], r7[2], r7[3]);
    for (int k = 0; k < 8; k++) {
        enable_sdcard();
        int r55 = cmd(55, 0, 0x01);
        int r41 = cmd(41, 0x40000000, 0x01);
        disable_sdcard(); xfer(0xff);
        printf("   try %d: CMD55 -> %02x, ACMD41 -> %02x (want 01 then eventually 00)\n", k, r55, r41);
        sleep_ms(20);
    }
    for (;;) sleep_ms(1000);
}
#endif
