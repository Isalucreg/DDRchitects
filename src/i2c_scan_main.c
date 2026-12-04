// i2c_scan_main.c -- wiring check for the NeoTrellis. Build with PlatformIO > i2c_scan
// and open the serial monitor (115200). Every 2 seconds it prints:
//   1) the idle level of GP2 (SDA) and GP3 (SCL). With the NeoTrellis powered
//      both should read 1, because the pad pulls them up to its VIN.
//   2) every I2C address that answers. The NeoTrellis should show up as 0x2E.
#ifdef I2C_SCAN
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#define SDA_PIN 2
#define SCL_PIN 3

static int scan(bool internal_pullups)
{
    i2c_init(i2c1, 100 * 1000);
    gpio_set_function(SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN, GPIO_FUNC_I2C);
    if (internal_pullups) { gpio_pull_up(SDA_PIN); gpio_pull_up(SCL_PIN); }
    else                  { gpio_disable_pulls(SDA_PIN); gpio_disable_pulls(SCL_PIN); }

    int found = 0;
    for (int addr = 0x08; addr < 0x78; addr++) {
        uint8_t b;
        if (i2c_read_timeout_us(i2c1, (uint8_t)addr, &b, 1, false, 5000) >= 0) {
            printf("    device answered at 0x%02X%s\n", addr, addr == 0x2E ? "  <-- NeoTrellis" : "");
            found++;
        }
    }
    i2c_deinit(i2c1);
    return found;
}

int main(void)
{
    stdio_init_all();
    sleep_ms(2000);
    for (;;) {
        gpio_init(SDA_PIN); gpio_set_dir(SDA_PIN, GPIO_IN); gpio_disable_pulls(SDA_PIN);
        gpio_init(SCL_PIN); gpio_set_dir(SCL_PIN, GPIO_IN); gpio_disable_pulls(SCL_PIN);
        sleep_ms(20);
        printf("\nIdle levels (no pulls): GP2 SDA=%d  GP3 SCL=%d   (want 1 and 1)\n",
               gpio_get(SDA_PIN), gpio_get(SCL_PIN));

        printf("Scan with pad's own pull-ups only:\n");
        int n = scan(false);
        if (n == 0) {
            printf("  nothing answered. Scan again with the Proton's internal pull-ups on:\n");
            n = scan(true);
        }
        printf(n ? "  -> %d device(s) found\n" : "  -> NOTHING FOUND (check power, GND, and that SDA/SCL are on GP2/GP3)\n", n);
        sleep_ms(2000);
    }
}
#endif
