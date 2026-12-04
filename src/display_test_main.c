// display_test_main.c -- stand-alone test of the two score screens only
// (no NeoTrellis / SD / audio / arrow screen).
// Build it with:  PlatformIO > display_test > Upload   (env:display_test in
// platformio.ini defines DISPLAY_TEST and leaves out the real main.c).
// Two buttons stand in for the rest of the game:
//   HIT button  (GP10): adds points and shows PERFECT / GOOD / MISS in turn
//   MODE button (GP11): cycles EASY -> MEDIUM -> HARD
//   Press HIT while holding MODE: ends the game (score goes into the table)
#ifdef DISPLAY_TEST

#include <stdbool.h>
#include "pico/stdlib.h"
#include "display.h"

#define PIN_BTN_HIT   10   // was GP13, which is now the NeoTrellis SCL line
#define PIN_BTN_MODE  11

static void btn_init(unsigned int pin)
{
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);                 // pressed = pin reads 0
}

static bool pressed(unsigned int pin) { return !gpio_get(pin); }

int main(void)
{
    stdio_init_all();
    btn_init(PIN_BTN_HIT);
    btn_init(PIN_BTN_MODE);

    display_init();

    uint32_t score = 0;
    Mode mode = MODE_EASY;
    int hits = 0;
    bool game_over = false;
    bool prev_hit = false, prev_mode = false;

    while (1) {
        bool hit = pressed(PIN_BTN_HIT);
        bool md  = pressed(PIN_BTN_MODE);

        if (hit && !prev_hit) {                       // HIT just pressed
            if (md) {                                 // both: end the game
                display_game_over(score, "NAV");
                game_over = true;
            } else {
                if (game_over) {                      // start a fresh game
                    display_new_game();
                    score = 0;
                    game_over = false;
                }
                HitType t = (HitType)(hits++ % 3);    // MISS, GOOD, PERFECT...
                if (t == HIT_PERFECT) score += 100;
                if (t == HIT_GOOD)    score += 50;
                display_show_hit(t);
                display_set_score(score);
            }
        } else if (md && !prev_mode && !hit) {        // MODE just pressed
            mode = (Mode)((mode + 1) % NUM_MODES);
            display_set_mode(mode);
            display_show_highscores(mode, -1);
        }

        prev_hit = hit;
        prev_mode = md;
        sleep_ms(20);                                 // crude debounce
    }
}

#endif // DISPLAY_TEST
