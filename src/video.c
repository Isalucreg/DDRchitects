// video.c -- arrow screen. This is Isabelle's TFT code from main.c, turned
// into a module: video_init() once, then video_show_frame(i) whenever the
// game clock says it is time for frame i.
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "lcd.h"
#include "video.h"

// Must match the constants at the top of lcd.c (CS 21, DC 19, RESET 20, spi0).
#define PIN_SDI    23
#define PIN_CS     21
#define PIN_SCK    22
#define PIN_DC     19
#define PIN_nRESET 20

// The arrow screen shares SPI0 (SCK GP22, MOSI GP23) with the two score
// screens, which run slower. Each module re-applies its own speed on entry.
#define VIDEO_BAUD (50 * 1000 * 1000)

#define ANIMATION        // tells animations.h to pull in the frame data
#define SRC_W 120u
#define SRC_H 160u
#define DST_W 240u
#define DST_H 320u
#include "animations.h"  // ANIM = 1/2/3 from the PlatformIO environment
#ifdef CARD_AUDIO
// Audio lives on the SD card, so every video frame fits in flash.
#define PLAY_NUM_FRAMES FLASH_NUM_FRAMES
#define g_play_frames   FRAMES
#else
#include "frame_plan.h"  // which frames to keep (see tools/gen_game_data.py)
#endif

static uint16_t g_full_240x320[DST_W * DST_H];   // 153,600 bytes

void video_init(void)
{
    gpio_set_function(PIN_CS, GPIO_FUNC_SIO);
    gpio_set_function(PIN_DC, GPIO_FUNC_SIO);
    gpio_set_function(PIN_nRESET, GPIO_FUNC_SIO);

    gpio_set_dir(PIN_CS, GPIO_OUT);
    gpio_set_dir(PIN_DC, GPIO_OUT);
    gpio_set_dir(PIN_nRESET, GPIO_OUT);

    gpio_put(PIN_CS, 1);
    gpio_put(PIN_DC, 0);
    gpio_put(PIN_nRESET, 1);

    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SDI, GPIO_FUNC_SPI);
    spi_init(spi0, VIDEO_BAUD);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

    LCD_Setup();
    LCD_Clear(0x0000);
}

unsigned video_frame_count(void)
{
    return PLAY_NUM_FRAMES;
}

// Scale a 120x160 frame up 2x into the RAM buffer and send it to the screen.
void video_show_frame(unsigned i)
{
    if (i >= PLAY_NUM_FRAMES) i = PLAY_NUM_FRAMES - 1;
    spi_set_baudrate(spi0, VIDEO_BAUD);       // score screens may have slowed it
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    const uint8_t *src = g_play_frames[i];

    for (uint16_t sy = 0; sy < SRC_H; sy++) {
        const uint16_t *src_row = (const uint16_t *)(src + (uint32_t)sy * SRC_W * 2u);
        uint32_t out_row0 = (uint32_t)(sy * 2u) * DST_W;
        uint32_t out_row1 = out_row0 + DST_W;

        for (uint16_t sx = 0; sx < SRC_W; sx++) {
            uint16_t px = src_row[sx];
            uint32_t col = (uint32_t)sx * 2u;
            g_full_240x320[out_row0 + col]      = px;
            g_full_240x320[out_row0 + col + 1u] = px;
            g_full_240x320[out_row1 + col]      = px;
            g_full_240x320[out_row1 + col + 1u] = px;
        }
    }

    Picture full_pic = {
        .width = DST_W,
        .height = DST_H,
        .bytes_per_pixel = 2,
        .pixel_data = (uint8_t *)g_full_240x320
    };
    LCD_DrawPicture(0, 0, &full_pic);
}
