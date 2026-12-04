// bringup_main.c -- step-by-step power-on check. Build with PlatformIO >
// bringup > Upload, open the serial monitor (115200).
//
// It starts one subsystem at a time, waits 3 s, and prints what it did. It
// also remembers (across restarts) the last step it reached and WHY the chip
// last restarted, so if the board keeps rebooting you can see which step
// triggers it:  "reset cause: BROWN-OUT" means the 3.3 V supply sagged,
// "RUN pin low" means something pulled reset (debugger / wiring),
// "watchdog" / "other" means software.
#ifdef BRINGUP

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/watchdog.h"
#include "hardware/structs/powman.h"
#include "hardware/i2c.h"
#include "audio_player.h"
#include "display.h"
#include "video.h"

#define MAGIC 0xB007C0DEu
#define SCR_MAGIC  watchdog_hw->scratch[0]
#define SCR_BOOTS  watchdog_hw->scratch[1]
#define SCR_STAGE  watchdog_hw->scratch[2]

static void stage(unsigned n, const char *what)
{
    SCR_STAGE = n;
    printf("\n--- step %u: %s ---\n", n, what);
}

static void core1_entry(void)
{
    for (;;) tight_loop_contents();
}

static uint32_t core1_stack[2048];

int main(void)
{
    stdio_init_all();
    sleep_ms(1500);

    uint32_t cr = powman_hw->chip_reset;
    if (SCR_MAGIC != MAGIC) { SCR_MAGIC = MAGIC; SCR_BOOTS = 0; SCR_STAGE = 0; }
    SCR_BOOTS++;
    printf("\n========== BOOT #%lu ==========\n", (unsigned long)SCR_BOOTS);
    printf("reset cause: %s%s%s%s%s\n",
           (cr & POWMAN_CHIP_RESET_HAD_POR_BITS) ? "power-on " : "",
           (cr & POWMAN_CHIP_RESET_HAD_BOR_BITS) ? "BROWN-OUT " : "",
           (cr & POWMAN_CHIP_RESET_HAD_RUN_LOW_BITS) ? "RUN-pin-low " : "",
           watchdog_caused_reboot() ? "watchdog " : "",
           (cr & POWMAN_CHIP_RESET_HAD_DP_RESET_REQ_BITS) ? "debugger " : "");
    printf("last step reached before this boot: %lu\n", (unsigned long)SCR_STAGE);
    powman_hw->chip_reset = 0;                         // clear flags (writes ignored if read-only)

    stage(1, "score screens (display_init)");
    display_init();
    display_set_mode(MODE_EASY);
    display_new_game();
    display_show_message("STEP 1 OK");
    sleep_ms(3000);

    stage(2, "arrow screen (video_init + frame 0)");
    video_init();
    video_show_frame(0);
    sleep_ms(3000);

    stage(3, "audio (player_init, play song 1 for 5 s)");
    player_init();
    player_play_song(1);
    absolute_time_t until = make_timeout_time_ms(5000);
    while (!time_reached(until)) player_update();
    player_stop();

    stage(4, "second core (launch core 1)");
    multicore_launch_core1_with_stack(core1_entry, core1_stack, sizeof core1_stack);
    sleep_ms(1000);
    printf("core 1 running\n");

    stage(5, "I2C bus idle levels (NeoTrellis wires GP2/GP3)");
    gpio_init(2); gpio_set_dir(2, GPIO_IN); gpio_disable_pulls(2);
    gpio_init(3); gpio_set_dir(3, GPIO_IN); gpio_disable_pulls(3);
    sleep_ms(20);
    printf("GP2 SDA=%d GP3 SCL=%d (1/1 means the pad is powered and pulling up)\n",
           gpio_get(2), gpio_get(3));

    stage(6, "done");
    printf("ALL STEPS PASSED\n");
    for (;;) { sleep_ms(1000); }
}
#endif
