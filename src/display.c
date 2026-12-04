// display.c -- text screens for DDRchitects, built on the course lcd.c library.
//
// Two ILI9341 TFTs share SCK, TX, DC and RST. Only chip-select (CS) differs.
// lcd.c already routes all its work through function pointers (select /
// reset / reg_select), so we hand it our own versions that toggle whichever
// CS pin belongs to the screen we are drawing on. lcd.c itself is unchanged.
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "lcd.h"
#include "display.h"

// lcd.c keeps the SPI controller it is currently using in this global.
extern spi_inst_t *SPI;

// ---------------------------------------------------------------------------
// Screen selection
// ---------------------------------------------------------------------------
typedef enum { SCR_STATUS, SCR_SCORES } Screen;
static unsigned int active_cs = DISP_PIN_CS_STATUS;

static void use_screen(Screen s)
{
    active_cs = (s == SCR_STATUS) ? DISP_PIN_CS_STATUS : DISP_PIN_CS_SCORES;
}

// Same behavior as lcd.c's tft_select, but on the active screen's CS pin.
static void sel(int val)
{
    if (val == 0) {
        while (spi_is_busy(DISP_SPI)) { }
        gpio_put(active_cs, 1);
    } else {
        // If CS is already low, a draw call was interrupted by another draw
        // call (e.g. from an ISR). Hang here so the bug is caught early.
        while (!gpio_get(active_cs)) { }
        gpio_put(active_cs, 0);
    }
}

static void reg_sel(int val)   // 1 = command, 0 = data
{
    gpio_put(DISP_PIN_DC, val == 1 ? 0 : 1);
}

static void reset_noop(int val) { (void)val; }  // we reset the panels once

// ---------------------------------------------------------------------------
// Sharing lcd.c with other screens.
// lcd.c is a single-screen driver: it keeps ONE "current" SPI controller and
// ONE set of select/reset/DC callbacks in globals. Another screen (the arrow
// animation) may be using those same globals. So every public function here
// swaps OUR settings in on entry and puts the previous ones back on exit.
// Calls nest safely (display_game_over calls display_show_highscores).
// ---------------------------------------------------------------------------
typedef struct {
    spi_inst_t *spi;
    void (*reset)(int);
    void (*select)(int);
    void (*reg_select)(int);
} LcdCtx;

static LcdCtx saved_ctx;
static int ctx_depth = 0;

static void ctx_enter(void)
{
    if (ctx_depth++ > 0) return;
    saved_ctx.spi        = SPI;
    saved_ctx.reset      = lcddev.reset;
    saved_ctx.select     = lcddev.select;
    saved_ctx.reg_select = lcddev.reg_select;
    SPI = DISP_SPI;
    lcddev.reset      = reset_noop;
    lcddev.select     = sel;
    lcddev.reg_select = reg_sel;
    // Another device on this SPI controller (e.g. the SD card) may have
    // changed the speed or format since our last call, so set them again.
    spi_set_baudrate(DISP_SPI, DISP_BAUD);
    spi_set_format(DISP_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

static void ctx_leave(void)
{
    if (--ctx_depth > 0) return;
    SPI                = saved_ctx.spi;
    lcddev.reset       = saved_ctx.reset;
    lcddev.select      = saved_ctx.select;
    lcddev.reg_select  = saved_ctx.reg_select;
}

// ---------------------------------------------------------------------------
// Scalable text. lcd.c only offers font sizes 12 and 16, so we draw our own
// big characters from lcd.c's 8x16 font table: every font pixel becomes a
// scale x scale block. scale 1 = 8x16 px per char, 2 = 16x32, 3 = 24x48.
// Draws opaque (background color fills the whole cell) so new text
// overwrites old text. The panel is 240 wide x 320 tall.
// ---------------------------------------------------------------------------
#define CHAR_W 8
#define CHAR_H 16

// Text sizes -- change these to resize things.
#define SCALE_TITLE 2
#define SCALE_LABEL 2
#define SCALE_VALUE 3
#define SCALE_ROW   2

// Font table and low-level helpers that live in lcd.c (not in lcd.h).
extern const unsigned char asc2_1608[95][16];
void LCD_SetWindow(uint16_t xStart, uint16_t yStart, uint16_t xEnd, uint16_t yEnd);
void LCD_WriteData16_Prepare(void);
void LCD_WriteData16(u16 data);
void LCD_WriteData16_End(void);

static void big_char(int x, int y, uint16_t fg, uint16_t bg, char c, int scale)
{
    if (c < ' ' || c > '~') c = ' ';
    const unsigned char *glyph = asc2_1608[c - ' '];

    lcddev.select(1);
    LCD_SetWindow((u16)x, (u16)y,
                  (u16)(x + CHAR_W * scale - 1), (u16)(y + CHAR_H * scale - 1));
    LCD_WriteData16_Prepare();
    for (int row = 0; row < CHAR_H; row++) {
        for (int ry = 0; ry < scale; ry++) {          // repeat each row
            unsigned char bits = glyph[row];
            for (int col = 0; col < CHAR_W; col++) {
                uint16_t color = (bits & 1) ? fg : bg;
                bits >>= 1;
                for (int rx = 0; rx < scale; rx++)    // repeat each column
                    LCD_WriteData16(color);
            }
        }
    }
    LCD_WriteData16_End();
    lcddev.select(0);
}

// Draw a string; characters that would not fit on screen are dropped.
static void text(int x, int y, uint16_t fg, uint16_t bg, const char *s, int scale)
{
    int cw = CHAR_W * scale;
    if (y + CHAR_H * scale > LCD_H) return;
    for (; *s; s++) {
        if (x + cw > LCD_W) break;
        big_char(x, y, fg, bg, *s, scale);
        x += cw;
    }
}

// ---------------------------------------------------------------------------
// Mode names (all padded to 6 chars so a new name overwrites an old one)
// ---------------------------------------------------------------------------
static const char *const MODE_NAME[NUM_MODES]  = { "EASY  ", "MEDIUM", "HARD  " };
static const uint16_t     MODE_COLOR[NUM_MODES] = { GREEN, YELLOW, RED };
static Mode cur_mode = MODE_EASY;

// ---------------------------------------------------------------------------
// High-score table (RAM only; lost at power-off)
// ---------------------------------------------------------------------------
typedef struct {
    char     initials[4];
    uint32_t score;
} HighScore;

static HighScore table[NUM_MODES][NUM_SCORES];

static int highscore_insert(Mode m, uint32_t score, const char *initials)
{
    for (int i = 0; i < NUM_SCORES; i++) {
        if (score > table[m][i].score) {
            for (int j = NUM_SCORES - 1; j > i; j--)
                table[m][j] = table[m][j - 1];          // shift lower ones down
            table[m][i].score = score;
            strncpy(table[m][i].initials, initials, 3);
            table[m][i].initials[3] = '\0';
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Status screen (screen A)
// ---------------------------------------------------------------------------
#define Y_TITLE   10
#define Y_MODE_L  56
#define Y_MODE_V  92
#define Y_SCORE_L 156
#define Y_SCORE_V 192
#define Y_HIT     256
#define X_LEFT    16

static void draw_status_frame(void)
{
    use_screen(SCR_STATUS);
    LCD_Clear(BLACK);
    text(X_LEFT, Y_TITLE,   YELLOW, BLACK, "DDRCHITECTS", SCALE_TITLE);
    text(X_LEFT, Y_MODE_L,  WHITE,  BLACK, "MODE", SCALE_LABEL);
    text(X_LEFT, Y_SCORE_L, WHITE,  BLACK, "SCORE", SCALE_LABEL);
}

void display_new_game(void)
{
    ctx_enter();
    draw_status_frame();
    display_set_mode(cur_mode);
    display_set_score(0);
    ctx_leave();
}

void display_set_mode(Mode m)
{
    if (m >= NUM_MODES) return;
    cur_mode = m;
    ctx_enter();
    use_screen(SCR_STATUS);
    text(X_LEFT, Y_MODE_V, MODE_COLOR[m], BLACK, MODE_NAME[m], SCALE_VALUE);
    ctx_leave();
}

void display_set_score(uint32_t score)
{
    char buf[16];
    snprintf(buf, sizeof buf, "%06lu", (unsigned long)score);  // fixed width
    ctx_enter();
    use_screen(SCR_STATUS);
    text(X_LEFT, Y_SCORE_V, WHITE, BLACK, buf, SCALE_VALUE);
    ctx_leave();
}

void display_show_hit(HitType h)
{
    ctx_enter();
    use_screen(SCR_STATUS);
    switch (h) {
    case HIT_PERFECT: text(X_LEFT, Y_HIT, GREEN,  BLACK, "PERFECT!", SCALE_VALUE); break;
    case HIT_GOOD:    text(X_LEFT, Y_HIT, YELLOW, BLACK, "GOOD    ", SCALE_VALUE); break;
    default:          text(X_LEFT, Y_HIT, RED,    BLACK, "MISS    ", SCALE_VALUE); break;
    }
    ctx_leave();
}

void display_clear_hit(void)
{
    ctx_enter();
    use_screen(SCR_STATUS);
    text(X_LEFT, Y_HIT, BLACK, BLACK, "         ", SCALE_VALUE);
    ctx_leave();
}

// One-line message in the hit area (e.g. "PRESS ARROW"). Clears the old text.
void display_show_message(const char *msg)
{
    ctx_enter();
    use_screen(SCR_STATUS);
    text(X_LEFT, Y_HIT, BLACK, BLACK, "         ", SCALE_VALUE);   // wipe
    text(X_LEFT, Y_HIT, CYAN, BLACK, msg, SCALE_LABEL);
    ctx_leave();
}

// Name entry: "NAME ABC" with the letter being edited highlighted.
void display_show_initials(const char *initials, int pos)
{
    ctx_enter();
    use_screen(SCR_STATUS);
    text(X_LEFT, Y_HIT, WHITE, BLACK, "NAME ", SCALE_VALUE);
    for (int i = 0; i < 3; i++) {
        char c[2] = { initials[i], '\0' };
        text(X_LEFT + (5 + i) * CHAR_W * SCALE_VALUE, Y_HIT,
             i == pos ? YELLOW : WHITE, BLACK, c, SCALE_VALUE);
    }
    ctx_leave();
}

// ---------------------------------------------------------------------------
// High-score screen (screen B)
// ---------------------------------------------------------------------------
void display_show_highscores(Mode m, int highlight_rank)
{
    if (m >= NUM_MODES) return;
    char line[32];
    ctx_enter();
    use_screen(SCR_SCORES);
    LCD_Clear(BLACK);
    text(X_LEFT, Y_TITLE, YELLOW, BLACK, "HIGH SCORES", SCALE_TITLE);
    text(X_LEFT, 52, MODE_COLOR[m], BLACK, MODE_NAME[m], SCALE_ROW);
    for (int i = 0; i < NUM_SCORES; i++) {
        snprintf(line, sizeof line, "%d. %s %06lu", i + 1,
                 table[m][i].initials, (unsigned long)table[m][i].score);
        text(X_LEFT, 100 + i * 40, (i == highlight_rank) ? GREEN : WHITE,
             BLACK, line, SCALE_ROW);
    }
    ctx_leave();
}

int display_game_over(uint32_t score, const char *initials)
{
    int rank = highscore_insert(cur_mode, score, initials);

    char buf[16];
    snprintf(buf, sizeof buf, "%06lu", (unsigned long)score);
    ctx_enter();
    use_screen(SCR_STATUS);
    text(X_LEFT, Y_HIT, RED, BLACK, "GAME OVER", SCALE_VALUE);
    text(X_LEFT, Y_SCORE_V, WHITE, BLACK, buf, SCALE_VALUE);

    display_show_highscores(cur_mode, rank);
    ctx_leave();
    return rank;
}

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------
void display_init(void)
{
    // Empty table: "---" and 0 in every slot.
    for (int m = 0; m < NUM_MODES; m++)
        for (int i = 0; i < NUM_SCORES; i++) {
            strcpy(table[m][i].initials, "---");
            table[m][i].score = 0;
        }

    // Control pins: outputs, idle levels (CS high, RST high, DC low).
    const unsigned int outs[] = { DISP_PIN_CS_STATUS, DISP_PIN_CS_SCORES,
                                  DISP_PIN_DC, DISP_PIN_RST };
    for (unsigned i = 0; i < sizeof outs / sizeof outs[0]; i++) {
        gpio_set_function(outs[i], GPIO_FUNC_SIO);
        gpio_set_dir(outs[i], GPIO_OUT);
    }
    gpio_put(DISP_PIN_CS_STATUS, 1);
    gpio_put(DISP_PIN_CS_SCORES, 1);
    gpio_put(DISP_PIN_RST, 1);
    gpio_put(DISP_PIN_DC, 0);

    // SPI controller used by both screens.
    gpio_set_function(DISP_PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(DISP_PIN_TX,  GPIO_FUNC_SPI);
    spi_init(DISP_SPI, DISP_BAUD);

    ctx_enter();                          // our SPI + callbacks, restored below

    // Reset BOTH panels once (they share RST), then initialize each one.
    gpio_put(DISP_PIN_RST, 0);
    sleep_ms(100);
    gpio_put(DISP_PIN_RST, 1);
    sleep_ms(50);

    use_screen(SCR_STATUS);
    LCD_Init(reset_noop, sel, reg_sel);
    use_screen(SCR_SCORES);
    LCD_Init(reset_noop, sel, reg_sel);   // reset_noop: don't wipe screen A

    draw_status_frame();
    display_set_mode(MODE_EASY);
    display_set_score(0);
    display_show_highscores(MODE_EASY, -1);

    ctx_leave();
}
