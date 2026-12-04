// display.h -- public interface for the two score screens.
// Teammates call ONLY these functions. They never touch the LCD library.
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include "game_types.h"

// ---------------------------------------------------------------------------
// EDIT THESE to match what the team agreed on.
//
// Team pin map:
//   All three TFTs share ONE SPI0 bus: SCK = GP22, MOSI = GP23.
//     Arrow screen (video.c):  CS GP21, DC GP19, RESET GP20
//     Status screen:           CS GP16, DC GP18, RESET GP15
//     High-score screen:       CS GP17, DC GP18, RESET GP15
//   NeoTrellis (input.c):      I2C1 on GP2 (SDA) / GP3 (SCL)
//   Speaker (audio.c):         PWM on GP36
//   SD card (SPI1, sd_* builds): MISO GP28, CS GP29, SCK GP30, MOSI GP31
//     holds the songs and SCORES.TXT (the high-score table)
//
// SCK and TX must both belong to the SPI controller named in DISP_SPI.
//   SPI0 pins: SCK = 2, 6, 18, 22, 34, 38   TX = 3, 7, 19, 23, 35, 39
//   SPI1 pins: SCK = 10, 14, 26, 30, 42, 46 TX = 11, 15, 27, 31, 43, 47
// Avoid GP21 and GP26 (pushbutton debounce circuits slow SPI down).
// ---------------------------------------------------------------------------
#define DISP_SPI            spi0
#define DISP_PIN_SCK        22   // shared with the arrow screen
#define DISP_PIN_TX         23   // shared with the arrow screen
#define DISP_PIN_CS_STATUS  16   // screen A: mode + live score
#define DISP_PIN_CS_SCORES  17   // screen B: high-score table
#define DISP_PIN_DC         18   // shared by both score screens
#define DISP_PIN_RST        15   // shared by both score screens
#define DISP_BAUD           (12 * 1000 * 1000)  // start at 12 MHz like the lab

#define NUM_SCORES 5   // entries kept per difficulty

// Call once at startup (sets up SPI, resets and initializes both screens).
void display_init(void);

// Status screen (screen A)
void display_new_game(void);             // redraw a fresh status screen
void display_set_mode(Mode m);           // shows EASY / MEDIUM / HARD
void display_set_score(uint32_t score);  // shows the live score
void display_show_hit(HitType h);        // PERFECT! / GOOD / MISS
void display_clear_hit(void);            // blank the hit message
void display_show_message(const char *msg);               // e.g. "PRESS ARROW"
void display_show_initials(const char *initials, int pos); // name entry, pos 0..2

// High-score screen (screen B)
// highlight_rank: 0..NUM_SCORES-1 to highlight a row, or -1 for none.
void display_show_highscores(Mode m, int highlight_rank);

// Call when the song ends. Inserts the score into that mode's table if it
// qualifies, shows GAME OVER on screen A and the table on screen B.
// Returns the rank (0 = best) or -1 if it did not make the table.
// initials: 3 characters, e.g. "NAV".
int display_game_over(uint32_t score, const char *initials);

#endif
