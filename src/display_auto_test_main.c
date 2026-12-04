// display_auto_test_main.c -- hands-free test of the two score screens.
// No buttons, NeoTrellis, audio or arrow screen needed: it just runs a demo
// loop on the status screen and the high-score screen. Build it with
// PlatformIO > display_auto > Upload.
//
// Loop (about 40 s): for EASY, MEDIUM, HARD in turn:
//   fresh status screen -> score climbs with PERFECT / GOOD / MISS messages
//   -> name entry -> GAME OVER and the high-score table (new score highlighted)
#ifdef DISPLAY_AUTO

#include <stdio.h>
#include "pico/stdlib.h"
#include "display.h"

int main(void)
{
    stdio_init_all();
    sleep_ms(1000);
    display_init();
    printf("display_auto test running\n");

    static const char *const NAMES[] = { "NAV", "ABC", "XYZ" };
    static const HitType PATTERN[] = {
        HIT_PERFECT, HIT_GOOD, HIT_PERFECT, HIT_MISS, HIT_PERFECT, HIT_GOOD, HIT_PERFECT, HIT_MISS
    };

    uint32_t base = 0;
    for (;;) {
        for (int m = 0; m < NUM_MODES; m++) {
            printf("mode %d\n", m);
            display_set_mode((Mode)m);
            display_new_game();
            display_show_highscores((Mode)m, -1);
            display_show_message("PRESS ARROW");
            sleep_ms(1500);

            uint32_t score = 0;
            display_clear_hit();
            for (unsigned i = 0; i < sizeof PATTERN / sizeof PATTERN[0]; i++) {
                HitType h = PATTERN[i];
                score += (h == HIT_PERFECT) ? 100 : (h == HIT_GOOD) ? 50 : 0;
                display_show_hit(h);
                display_set_score(score);
                sleep_ms(600);
                display_clear_hit();
                sleep_ms(200);
            }
            score += base;                      // each lap scores a bit higher

            // name entry: type N-A-V one letter at a time
            const char *name = NAMES[m];
            char shown[4] = "AAA";
            for (int pos = 0; pos < 3; pos++) {
                for (char c = 'A'; c <= name[pos]; c += (char)((name[pos] - 'A') > 6 ? 5 : 1)) {
                    shown[pos] = c;
                    display_show_initials(shown, pos);
                    sleep_ms(120);
                }
                shown[pos] = name[pos];
                display_show_initials(shown, pos);
                sleep_ms(300);
            }

            int rank = display_game_over(score, name);
            printf("game over: score %lu rank %d\n", (unsigned long)score, rank);
            sleep_ms(4000);
        }
        base += 150;
    }
}
#endif
