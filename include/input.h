// input.h -- NeoTrellis arrow pad (I2C0: SDA GP12, SCL GP13).
#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include <stdint.h>
#include "game_types.h"

typedef struct {
    uint64_t time_us;   // time_us_64() when the press / release was read
    Lane     lane;
    bool     pressed;   // true = pressed, false = released
} InputEvent;

// Set up I2C and the NeoTrellis. Returns false if it did not answer
// (check power, wiring and the 0x2E address).
bool input_init(void);

// Call often (every few ms): reads the pad and queues events.
void input_poll(void);

// Pop the oldest queued event. Returns false when there is none.
bool input_get(InputEvent *ev);

#endif
