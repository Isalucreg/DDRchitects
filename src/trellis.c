#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "input.h"

#define TRELLIS_I2C         i2c1
#define TRELLIS_SDA_PIN     2
#define TRELLIS_SCL_PIN     3
#define TRELLIS_ADDR        0x2E
#define TRELLIS_I2C_HZ      100000

// seesaw module and register addresses from Adafruit's seesaw
#define SS_STATUS           0x00
#define SS_STATUS_HW_ID     0x01
#define SS_STATUS_SWRST     0x7F
#define SS_NEOPIXEL         0x0E
#define SS_NP_PIN           0x01
#define SS_NP_SPEED         0x02
#define SS_NP_BUF_LEN       0x03
#define SS_NP_BUF           0x04
#define SS_NP_SHOW          0x05
#define SS_KEYPAD           0x10
#define SS_KEY_EVENT        0x01
#define SS_KEY_INTENSET     0x02
#define SS_KEY_COUNT        0x04
#define SS_KEY_FIFO         0x10

// Keypad edge codes: RISING = pressed, FALLING = released.
#define KEY_FALLING         2
#define KEY_RISING          3

// Low LED brightness
#define IDLE_WHITE          25
#define PRESSED_WHITE       150

// Colors use RGB order
typedef struct {
    uint8_t red, green, blue;
} rgb_t;

static const rgb_t idle_arrow_colors[4] = {
    {45,  0,  0}, // LEFT:  red
    { 0,  0, 45}, // UP:    blue
    { 0, 45,  0}, // DOWN:  green
    {35,  0, 35}  // RIGHT: purple
};

static const rgb_t pressed_arrow_colors[4] = {
    {180,   0,   0}, // LEFT:  bright red
    {  0,   0, 180}, // UP:    bright blue
    {  0, 180,   0}, // DOWN:  bright green
    {145,   0, 145}  // RIGHT: bright purple
};

static const char *const direction_names[4] = {
    "LEFT", "UP", "DOWN", "RIGHT"
};

static bool key_held[16] = {false};
static uint8_t quadrant_hold_count[4] = {0};

// Write [module, register, optional data...] to seesaw.
static bool ss_write(const uint8_t *bytes, size_t len) {
    return i2c_write_blocking(TRELLIS_I2C, TRELLIS_ADDR,
                              bytes, len, false) == (int)len;
}

static bool ss_write1(uint8_t module, uint8_t reg, uint8_t value) {
    const uint8_t cmd[] = {module, reg, value};
    return ss_write(cmd, sizeof(cmd));
}

static bool ss_read(uint8_t module, uint8_t reg, uint8_t *dst,
                    size_t len, uint32_t settle_us) {
    const uint8_t cmd[] = {module, reg};
    if (!ss_write(cmd, sizeof(cmd))) return false;
    sleep_us(settle_us);
    return i2c_read_blocking(TRELLIS_I2C, TRELLIS_ADDR,
                             dst, len, false) == (int)len;
}

// Rotate logical 4x4 grid (0..15) 90 deg counter-clockwise -> physical key on board
static uint8_t logical_to_physical_key(uint8_t log_key) {
    uint8_t row = log_key / 4;
    uint8_t col = log_key % 4;
    uint8_t phys_row = (uint8_t)(3 - col);
    uint8_t phys_col = row;
    return (uint8_t)(phys_row * 4 + phys_col);
}

// Inverse (90 deg clockwise): physical key on board -> logical key
static int8_t physical_to_logical_key(uint8_t phys_key) {
    if (phys_key >= 16) return -1;
    uint8_t phys_row = phys_key / 4;
    uint8_t phys_col = phys_key % 4;
    uint8_t log_row = phys_col;
    uint8_t log_col = (uint8_t)(3 - phys_row);
    return (int8_t)(log_row * 4 + log_col);
}

// Native seesaw key IDs have 4 columns and 8 slots per row
static uint8_t key_to_seesaw(uint8_t key) {
    return (uint8_t)((key / 4) * 8 + (key % 4));
}

static int8_t seesaw_to_key(uint8_t raw_key) {
    uint8_t row = raw_key / 8;
    uint8_t col = raw_key % 8;
    if (row >= 4 || col >= 4) return -1;
    return (int8_t)(row * 4 + col);
}

static uint8_t key_quadrant(uint8_t key) {
    uint8_t row = key / 4;
    uint8_t col = key % 4;
    return (uint8_t)((row >= 2 ? 2 : 0) + (col >= 2 ? 1 : 0));
}

static bool is_white_center(uint8_t key) {
    return key == 5 || key == 6 || key == 9 || key == 10;
}

// Write a single LED color in NeoPixel's GRB byte order
static bool set_led(uint8_t key, uint8_t red, uint8_t green, uint8_t blue) {
    uint16_t offset = (uint16_t)key * 3;
    const uint8_t cmd[] = {
        SS_NEOPIXEL, SS_NP_BUF,
        (uint8_t)(offset >> 8), (uint8_t)offset,
        green, red, blue
    };
    return ss_write(cmd, sizeof(cmd));
}

static bool leds_show(void) {
    const uint8_t cmd[] = {SS_NEOPIXEL, SS_NP_SHOW};
    return ss_write(cmd, sizeof(cmd));
}

// Only update the quadrant whose logical pressed state changed
static bool draw_quadrant(uint8_t quadrant, bool pressed) {
    for (uint8_t key = 0; key < 16; ++key) {
        if (key_quadrant(key) != quadrant) continue;
        if (is_white_center(key)) {
            uint8_t value = pressed ? PRESSED_WHITE : IDLE_WHITE;
            if (!set_led(key, value, value, value)) return false;
        } else {
            rgb_t color = pressed ? pressed_arrow_colors[quadrant]
                                  : idle_arrow_colors[quadrant];
            if (!set_led(key, color.red, color.green, color.blue)) return false;
        }
    }
    return leds_show();
}

// Register a press AND release event for a given logical key
static bool enable_key(uint8_t key) {
    uint8_t phys_key = logical_to_physical_key(key);
    uint8_t ss_key = key_to_seesaw(phys_key);
    // seesaw keyState layout: bit0 = enable, bits[4:1] = edge mask
    const uint8_t rising[] = {
        SS_KEYPAD, SS_KEY_EVENT, ss_key,
        (uint8_t)(1u | ((1u << KEY_RISING) << 1))
    };
    const uint8_t falling[] = {
        SS_KEYPAD, SS_KEY_EVENT, ss_key,
        (uint8_t)(1u | ((1u << KEY_FALLING) << 1))
    };
    return ss_write(rising, sizeof(rising)) && ss_write(falling, sizeof(falling));
}

static bool trellis_init(void) {
    // Give the NeoTrellis time to boot after power-up
    sleep_ms(60);
    if (!ss_write1(SS_STATUS, SS_STATUS_SWRST, 0xFF)) return false;
    sleep_ms(20);

    uint8_t hw_id = 0;
    if (!ss_read(SS_STATUS, SS_STATUS_HW_ID, &hw_id, 1, 1000)) return false;
    printf("seesaw hardware ID: 0x%02X\n", hw_id);

    // 800 kHz WS2812/NeoPixel, 16 RGB pixels = 48 buffer bytes
    if (!ss_write1(SS_NEOPIXEL, SS_NP_SPEED, 1)) return false;
    const uint8_t len_cmd[] = {SS_NEOPIXEL, SS_NP_BUF_LEN, 0, 48};
    if (!ss_write(len_cmd, sizeof(len_cmd))) return false;
    if (!ss_write1(SS_NEOPIXEL, SS_NP_PIN, 3)) return false;

    // Enable seesaw event generation and all 16 logical keys
    if (!ss_write1(SS_KEYPAD, SS_KEY_INTENSET, 1)) return false;
    for (uint8_t key = 0; key < 16; ++key) {
        if (!enable_key(key)) return false;
    }

    // Static DDR arrow layout on power-up
    for (uint8_t key = 0; key < 16; ++key) {
        if (is_white_center(key)) {
            if (!set_led(key, IDLE_WHITE, IDLE_WHITE, IDLE_WHITE)) return false;
        } else {
            rgb_t color = idle_arrow_colors[key_quadrant(key)];
            if (!set_led(key, color.red, color.green, color.blue)) return false;
        }
    }
    return leds_show();
}

// Pad quadrants are numbered 0..3 = LEFT, UP, DOWN, RIGHT; the game's lanes
// are LEFT, UP, DOWN, RIGHT as mapped here.
static const Lane quadrant_to_lane[4] = {LANE_LEFT, LANE_UP, LANE_DOWN, LANE_RIGHT};

// Small ring buffer of press/release events for the game (input_get()).
#define EVQ_SIZE 32
static InputEvent evq[EVQ_SIZE];
static volatile uint8_t evq_head = 0, evq_tail = 0;

static void push_event(uint8_t quadrant, bool pressed) {
    uint8_t next = (uint8_t)((evq_head + 1) % EVQ_SIZE);
    if (next == evq_tail) return;                 // full: drop the new event
    evq[evq_head].time_us = time_us_64();
    evq[evq_head].lane = quadrant_to_lane[quadrant];
    evq[evq_head].pressed = pressed;
    evq_head = next;
}

static void handle_button_event(uint8_t key, bool pressed) {
    uint8_t q = key_quadrant(key);

    if (pressed) {
        if (key_held[key]) return;       // Ignore duplicate press event
        key_held[key] = true;
        if (quadrant_hold_count[q]++ == 0) {
            draw_quadrant(q, true);
            push_event(q, true);
#ifdef TRELLIS_TEST
            printf("DDR,%lu,PRESS,%s\n",
                   (unsigned long)to_ms_since_boot(get_absolute_time()),
                   direction_names[q]);
#endif
        }
    } else {
        if (!key_held[key]) return;      // Ignore duplicate release event
        key_held[key] = false;
        if (quadrant_hold_count[q] > 0 && --quadrant_hold_count[q] == 0) {
            draw_quadrant(q, false);
            push_event(q, false);
#ifdef TRELLIS_TEST
            printf("DDR,%lu,RELEASE,%s\n",
                   (unsigned long)to_ms_since_boot(get_absolute_time()),
                   direction_names[q]);
#endif
        }
    }
}

// Read seesaw's FIFO. In polling mode the Adafruit driver requests count+2 bytes;
// extra empty entries are skipped because their edges aren't press/release.
static bool trellis_poll(void) {
    uint8_t count = 0;
    if (!ss_read(SS_KEYPAD, SS_KEY_COUNT, &count, 1, 500)) return false;
    if (count == 0) return true;

    size_t request = (size_t)count + 2;
    if (request > 32) request = 32;
    uint8_t events[32] = {0};
    if (!ss_read(SS_KEYPAD, SS_KEY_FIFO, events, request, 1000)) return false;

    for (size_t i = 0; i < request; ++i) {
        uint8_t edge = events[i] & 0x03;
        if (edge != KEY_RISING && edge != KEY_FALLING) continue;
        int8_t phys_key = seesaw_to_key(events[i] >> 2);
        if (phys_key < 0) continue;
        int8_t key = physical_to_logical_key((uint8_t)phys_key);
        if (key < 0) continue;
        handle_button_event((uint8_t)key, edge == KEY_RISING);
    }
    return true;
}

//---------------------------------------------------------------------
// Public interface used by the game (see input.h)
//---------------------------------------------------------------------
bool input_init(void) {
    i2c_init(TRELLIS_I2C, TRELLIS_I2C_HZ);
    gpio_set_function(TRELLIS_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(TRELLIS_SCL_PIN, GPIO_FUNC_I2C);
    // The NeoTrellis PCB provides its own pull-ups to its VIN supply
    evq_head = evq_tail = 0;
    return trellis_init();
}

void input_poll(void) {
    trellis_poll();          // on an I2C error just try again next time
}

bool input_get(InputEvent *ev) {
    if (evq_tail == evq_head) return false;
    *ev = evq[evq_tail];
    evq_tail = (uint8_t)((evq_tail + 1) % EVQ_SIZE);
    return true;
}

//---------------------------------------------------------------------
// Stand-alone test: PlatformIO env "trellis_test" (defines TRELLIS_TEST)
//---------------------------------------------------------------------
#ifdef TRELLIS_TEST
int main(void) {
    stdio_init_all();

    printf("Starting NeoTrellis DDR controller...\n");
    if (!input_init()) {
        printf("NeoTrellis init failed. Check power, wiring and 0x2E address.\n");
        while (true) sleep_ms(1000);
    }
    printf("Ready! Press any key in a quadrant.\n");

    while (true) {
        InputEvent ev;
        while (input_get(&ev)) { }      // drain the queue (events print themselves)
        if (!trellis_poll()) {
            printf("Warning: NeoTrellis I2C read error\n");
            sleep_ms(20);
        }
        sleep_ms(20);
    }
}
#endif