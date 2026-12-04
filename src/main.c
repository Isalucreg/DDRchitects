// main.c -- DDRchitects: the whole game on ONE Proton board.
//
//   core 0 (this file): audio feeding, NeoTrellis polling, scoring, game flow
//   core 1 (gfx_main):  every screen -- arrow video + the two score screens.
//                       Only core 1 touches the LCD driver, because lcd.c can
//                       only handle one drawing call at a time.
//
// Modules:   audio_player.c (PWM music, GP36)   input.c/trellis.c (I2C pad)
//            video.c (arrow screen, SPI0)       display.c (score screens, SPI1)
//
// Difficulty is chosen at build time (PlatformIO env easy / medium / hard),
// because only one video + one song fit in the 16 MB flash.
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/util/queue.h"

#include "game_types.h"
#include "audio_player.h"
#include "input.h"
#include "video.h"
#include "display.h"
#include "charts.h"          // ANIM comes from the PlatformIO environment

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

// ---- Tuning knobs ----------------------------------------------------------
// Shift the arrow timing if hits feel early/late. Positive = arrows reach the
// receptors later than the chart says (e.g. the music runs behind the video).
#ifndef CHART_OFFSET_MS
#define CHART_OFFSET_MS  0
#endif
#define WIN_PERFECT_MS   110     // press within this of the arrow = PERFECT
#define WIN_GOOD_MS      230     // ...within this = GOOD, otherwise MISS
#define PTS_PERFECT      100
#define PTS_GOOD         50
#define HIT_MSG_US       450000  // how long PERFECT/GOOD/MISS stays on screen

// ---- Messages from core 0 to the graphics core -------------------------------
typedef enum {
    G_READY,      // fresh screens, waiting for a player
    G_START,      // song started at time t (video follows the audio clock)
    G_SCORE,      // a = new score
    G_HIT,        // a = HitType
    G_FINISH,     // song over: video stops
    G_INITIALS,   // s = 3 letters, a = position being edited
    G_GAMEOVER    // a = score, s = initials -> high-score table
} GfxType;

typedef struct {
    uint8_t  type;
    uint32_t a;
    uint64_t t;
    char     s[4];
} GfxCmd;

static queue_t gfx_q;

static void gfx_send(GfxType type, uint32_t a, uint64_t t, const char *s)
{
    GfxCmd c = { .type = (uint8_t)type, .a = a, .t = t, .s = "" };
    if (s) memcpy(c.s, s, 3);
    queue_add_blocking(&gfx_q, &c);
}

// ---- Core 1: all drawing -------------------------------------------------------
static void gfx_main(void)
{
    video_init();                 // arrow screen (SPI0)
    display_init();               // score screens (SPI1)
    display_set_mode(GAME_MODE);
    video_show_frame(0);

    bool     playing = false;
    uint64_t t0 = 0, hit_clear_at = 0;
    int      last_frame = -1;

    for (;;) {
        GfxCmd c;
        while (queue_try_remove(&gfx_q, &c)) {
            switch (c.type) {
            case G_READY:
                playing = false;
                display_new_game();
                display_set_mode(GAME_MODE);
                display_show_highscores(GAME_MODE, -1);
                display_show_message("PRESS ARROW");
                video_show_frame(0);
                break;
            case G_START:
                display_clear_hit();
                t0 = c.t;
                last_frame = -1;
                playing = true;
                break;
            case G_SCORE:
                display_set_score(c.a);
                break;
            case G_HIT:
                display_show_hit((HitType)c.a);
                hit_clear_at = time_us_64() + HIT_MSG_US;
                break;
            case G_FINISH:
                playing = false;
                hit_clear_at = 0;
                display_clear_hit();
                break;
            case G_INITIALS:
                display_show_initials(c.s, (int)c.a);
                break;
            case G_GAMEOVER:
                display_game_over(c.a, c.s);
                break;
            }
        }

        if (playing) {
            uint64_t now = time_us_64();
            if (now >= t0) {
                unsigned f = (unsigned)((now - t0) / VIDEO_FRAME_US);
                if (f >= video_frame_count()) f = video_frame_count() - 1;
                if ((int)f != last_frame) {
                    video_show_frame(f);
                    last_frame = (int)f;
                }
            }
        }

        if (hit_clear_at && time_us_64() >= hit_clear_at) {
            display_clear_hit();
            hit_clear_at = 0;
        }
        sleep_us(200);
    }
}

// ---- Core 0: scoring ---------------------------------------------------------
static bool     judged[CHART_LEN];
static unsigned first_open;          // chart notes before this are all judged
static uint32_t score;
static uint64_t song_t0_us;

static void judge(HitType h)
{
    if (h == HIT_PERFECT)   score += PTS_PERFECT;
    else if (h == HIT_GOOD) score += PTS_GOOD;
    gfx_send(G_HIT, h, 0, NULL);
    gfx_send(G_SCORE, score, 0, NULL);
}

static int32_t note_time_ms(unsigned i)
{
    return (int32_t)g_chart[i].ms + CHART_OFFSET_MS;
}

// A press arrived: give it to the closest open arrow in that lane, if any.
static void score_press(const InputEvent *ev)
{
    int32_t tp = (int32_t)((int64_t)(ev->time_us - song_t0_us) / 1000);
    int best = -1;
    int32_t best_err = WIN_GOOD_MS + 1;
    for (unsigned i = first_open; i < CHART_LEN; i++) {
        int32_t dt = tp - note_time_ms(i);
        if (dt < -WIN_GOOD_MS) break;              // chart is time-sorted
        if (judged[i] || g_chart[i].lane != ev->lane) continue;
        int32_t err = dt < 0 ? -dt : dt;
        if (err < best_err) { best_err = err; best = (int)i; }
    }
    if (best < 0) return;                          // nothing to hit: ignore
    judged[best] = true;
    judge(best_err <= WIN_PERFECT_MS ? HIT_PERFECT : HIT_GOOD);
}

// Arrows nobody pressed in time are misses.
static void expire_misses(void)
{
    int32_t now_ms = (int32_t)((int64_t)(time_us_64() - song_t0_us) / 1000);
    while (first_open < CHART_LEN) {
        if (judged[first_open]) { first_open++; continue; }
        if (now_ms > note_time_ms(first_open) + WIN_GOOD_MS) {
            judged[first_open++] = true;
            judge(HIT_MISS);
        } else {
            break;
        }
    }
}

// ---- Core 0: game flow -----------------------------------------------------
static bool next_press(InputEvent *ev)
{
    while (input_get(ev))
        if (ev->pressed) return true;
    return false;
}

static void wait_for_any_press(void)
{
    InputEvent ev;
    sleep_ms(500);
    while (input_get(&ev)) { }               // drop anything still queued
    for (;;) {
        input_poll();
        if (next_press(&ev)) return;
        sleep_ms(5);
    }
}

// UP/DOWN change the letter, RIGHT = next letter / confirm, LEFT = back.
static void enter_initials(char out[4])
{
    char name[4] = "AAA";
    int pos = 0;
    InputEvent ev;
    sleep_ms(800);                           // let go of the last arrow first
    while (input_get(&ev)) { }
    gfx_send(G_INITIALS, (uint32_t)pos, 0, name);
    while (pos < 3) {
        input_poll();
        if (!next_press(&ev)) { sleep_ms(5); continue; }
        switch (ev.lane) {
        case LANE_UP:    name[pos] = name[pos] == 'Z' ? 'A' : name[pos] + 1; break;
        case LANE_DOWN:  name[pos] = name[pos] == 'A' ? 'Z' : name[pos] - 1; break;
        case LANE_RIGHT: pos++; break;
        case LANE_LEFT:  if (pos > 0) pos--; break;
        default: break;
        }
        gfx_send(G_INITIALS, (uint32_t)(pos < 3 ? pos : 2), 0, name);
    }
    memcpy(out, name, 4);
    out[3] = '\0';
}

static void play_one_game(void)
{
    memset(judged, 0, sizeof judged);
    first_open = 0;
    score = 0;

    gfx_send(G_READY, 0, 0, NULL);
    wait_for_any_press();

    gfx_send(G_SCORE, 0, 0, NULL);
    sleep_ms(300);                           // let the screens finish redrawing

    // Start the song. The game clock starts when samples start playing.
    if (!player_play_song(1)) {
        // Only happens with SD audio: card missing / unreadable / file missing.
        printf("Cannot start song - check the SD card (FAT32, EZ.WAV/MD.WAV/HD.WAV in root) and wiring.\n");
        gfx_send(G_FINISH, 0, 0, NULL);
        sleep_ms(2000);
        return;                              // back to READY; try again
    }
    while (!player_has_started())
        player_update();
    song_t0_us = player_start_time_us();
    gfx_send(G_START, 0, song_t0_us, NULL);

    // Main loop: keep audio fed, read the pad, judge arrows.
    while (player_has_started() || player_is_playing()) {
        player_update();
        input_poll();
        InputEvent ev;
        while (input_get(&ev))
            if (ev.pressed) score_press(&ev);
        expire_misses();
        if (!player_is_playing()) break;
    }

    gfx_send(G_FINISH, 0, 0, NULL);
    gfx_send(G_SCORE, score, 0, NULL);
    printf("Song finished. Score %lu\n", (unsigned long)score);

    char initials[4];
    enter_initials(initials);
    gfx_send(G_GAMEOVER, score, 0, initials);
    wait_for_any_press();                    // then back to READY for a new game
}

// Core 1 formats text with snprintf, which needs more stack than the 2 KB default.
static uint32_t core1_stack[2048];   // 8 KB

int main(void)
{
    stdio_init_all();
    queue_init(&gfx_q, sizeof(GfxCmd), 32);
    multicore_launch_core1_with_stack(gfx_main, core1_stack, sizeof core1_stack);

    player_init();

    while (!input_init()) {
        printf("NeoTrellis not found (check 3.3V, GND, SDA=GP2, SCL=GP3, addr 0x2E). Retrying...\n");
        sleep_ms(1000);
    }
    printf("DDRchitects ready. Mode %d, %d arrows in chart.\n", (int)GAME_MODE, (int)CHART_LEN);

    for (;;)
        play_one_game();
}
