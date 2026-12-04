// input_sim.c -- stand-in for the NeoTrellis, so the whole game can be tried
// with no pad connected. Used by the nopad_easy / nopad_medium / nopad_hard
// PlatformIO environments (they define NO_PAD and leave out trellis.c).
//
//  * A bot "presses" each arrow close to its chart time (timing error about
//    -70..+170 ms, one arrow in ten skipped), so you see PERFECT / GOOD / MISS.
//  * Serial monitor keys also count as presses: w = UP, s = DOWN, a = LEFT,
//    d = RIGHT (any other key = UP).
//  * When nothing is happening for 4 s (menu, name entry, game over) the bot
//    presses RIGHT, so the game starts, accepts the name "AAA" and restarts
//    on its own.
#ifdef NO_PAD
#include <stdio.h>
#include "pico/stdlib.h"
#include "input.h"
#include "audio_player.h"
#include "charts.h"

#define EVQ_SIZE 32
static InputEvent evq[EVQ_SIZE];
static uint8_t evq_head, evq_tail;

static void push(Lane lane, uint64_t time_us)
{
    uint8_t next = (uint8_t)((evq_head + 1) % EVQ_SIZE);
    if (next == evq_tail) return;
    evq[evq_head].time_us = time_us;
    evq[evq_head].lane = lane;
    evq[evq_head].pressed = true;
    evq_head = next;
}

static uint32_t rng = 2463534242u;
static uint32_t rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}

static int32_t  err_ms[CHART_LEN];
static bool     done[CHART_LEN];
static uint64_t cur_t0;
static bool     was_playing;
static uint64_t last_activity;

static void new_song(uint64_t t0)
{
    cur_t0 = t0;
    for (unsigned i = 0; i < CHART_LEN; i++) {
        done[i] = (rnd() % 10 == 0);                    // skipped = will be a MISS
        err_ms[i] = (int32_t)(rnd() % 241) - 70;        // -70 .. +170 ms
    }
}

bool input_init(void)
{
    evq_head = evq_tail = 0;
    last_activity = time_us_64();
    printf("NO PAD: bot player on. Keys: w/s/a/d = UP/DOWN/LEFT/RIGHT\n");
    return true;
}

void input_poll(void)
{
    uint64_t now = time_us_64();

    // Keys typed in the serial monitor.
    int c;
    while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        Lane l = LANE_UP;
        if (c == 'a') l = LANE_LEFT;
        else if (c == 's') l = LANE_DOWN;
        else if (c == 'd') l = LANE_RIGHT;
        push(l, now);
        last_activity = now;
    }

    bool playing = player_has_started();
    if (playing) {
        uint64_t t0 = player_start_time_us();
        if (t0 != cur_t0) new_song(t0);
        int32_t now_ms = (int32_t)((int64_t)(now - t0) / 1000);
        for (unsigned i = 0; i < CHART_LEN; i++) {
            int32_t tn = (int32_t)g_chart[i].ms + err_ms[i];
            if (!done[i] && now_ms >= tn) {
                done[i] = true;
                push((Lane)g_chart[i].lane, t0 + (uint64_t)tn * 1000u);
            }
        }
        last_activity = now;
    } else {
        if (was_playing) last_activity = now;           // song just ended
        if (now - last_activity > 4000000u) {           // idle: move things along
            push(LANE_RIGHT, now);
            last_activity = now;
        }
    }
    was_playing = playing;
}

bool input_get(InputEvent *ev)
{
    if (evq_tail == evq_head) return false;
    *ev = evq[evq_tail];
    evq_tail = (uint8_t)((evq_tail + 1) % EVQ_SIZE);
    return true;
}
#endif
