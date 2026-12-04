// screens_test_main.c -- all THREE screens together, no NeoTrellis, no audio,
// no buttons, one core. Build with PlatformIO > screens_test > Upload.
//
//   arrow screen   : the arrow video plays at its real speed (7.5 frames/s)
//   status screen  : score climbs with PERFECT / GOOD / MISS messages
//   score screen   : after the video ends, name entry + GAME OVER + table
// Then it starts over. This checks that the three TFTs can share the SPI0
// wires (SCK GP22, MOSI GP23) without garbling each other.
#ifdef SCREENS_TEST

#include <stdio.h>
#include "pico/stdlib.h"
#include "game_types.h"
#include "video.h"
#include "display.h"

#ifndef ANIM
#define ANIM 1
#endif
#if ANIM == 1
#define GAME_MODE MODE_EASY
#elif ANIM == 2
#define GAME_MODE MODE_MEDIUM
#else
#define GAME_MODE MODE_HARD
#endif

#define EVENT_MS     700    // a fake hit every 0.7 s
#define HIT_SHOW_MS  450

int main(void)
{
    stdio_init_all();
    sleep_ms(1000);

    video_init();            // arrow screen (SPI0: CS 21, DC 19, RST 20)
    display_init();          // score screens (SPI0: CS 16/17, DC 18, RST 15)
    printf("screens_test: %u video frames\n", video_frame_count());

    static const HitType PATTERN[] = {
        HIT_PERFECT, HIT_GOOD, HIT_PERFECT, HIT_PERFECT, HIT_MISS, HIT_GOOD, HIT_PERFECT, HIT_MISS
    };
    uint32_t base = 0;

    for (;;) {
        display_set_mode(GAME_MODE);
        display_new_game();
        display_show_highscores(GAME_MODE, -1);
        video_show_frame(0);
        sleep_ms(1500);

        uint32_t score = 0;
        unsigned n_event = 0, last_frame = (unsigned)-1;
        int64_t  hit_clear_at = -1;
        uint64_t t0 = time_us_64();

        for (;;) {
            uint64_t now = time_us_64();
            unsigned f = (unsigned)((now - t0) / VIDEO_FRAME_US);
            if (f >= video_frame_count()) break;               // video finished

            if (f != last_frame) {                              // new video frame
                video_show_frame(f);
                last_frame = f;
            }

            int64_t ms = (int64_t)((now - t0) / 1000);
            if (ms >= (int64_t)(n_event + 1) * EVENT_MS) {      // fake hit
                HitType h = PATTERN[n_event % (sizeof PATTERN / sizeof PATTERN[0])];
                score += (h == HIT_PERFECT) ? 100 : (h == HIT_GOOD) ? 50 : 0;
                display_show_hit(h);
                display_set_score(score);
                hit_clear_at = ms + HIT_SHOW_MS;
                n_event++;
            }
            if (hit_clear_at >= 0 && ms >= hit_clear_at) {
                display_clear_hit();
                hit_clear_at = -1;
            }
        }

        // Song over: name entry, game over, table.
        display_clear_hit();
        char name[4] = "AAA";
        const char *want = "NAV";
        for (int pos = 0; pos < 3; pos++) {
            for (char c = 'A'; c <= want[pos]; c += (char)((want[pos] - 'A') > 6 ? 5 : 1)) {
                name[pos] = c;
                display_show_initials(name, pos);
                sleep_ms(120);
            }
            name[pos] = want[pos];
            display_show_initials(name, pos);
            sleep_ms(300);
        }
        int rank = display_game_over(score + base, name);
        printf("lap done: score %lu rank %d\n", (unsigned long)(score + base), rank);
        base += 150;
        sleep_ms(5000);
    }
}
#endif
