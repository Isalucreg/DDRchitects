// video_test_main.c -- Isabelle's stand-alone arrow-screen demo (plays the
// video once, free-running). Build with PlatformIO > video_test.
// The game itself uses src/video.c, which holds the same drawing code.
#ifdef VIDEO_TEST
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "lcd.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/****************************************** */
#define PIN_SDI    23
#define PIN_CS     21
#define PIN_SCK    22
#define PIN_DC     19
#define PIN_nRESET 20
#define ANIMATION
#define SRC_W 120u
#define SRC_H 160u
#define DST_W 240u
#define DST_H 320u
/****************************************** */
#include "animations.h"   // must come after #define ANIMATION
/****************************************** */

void init_spi_lcd() {
    gpio_set_function(PIN_CS, GPIO_FUNC_SIO);
    gpio_set_function(PIN_DC, GPIO_FUNC_SIO);
    gpio_set_function(PIN_nRESET, GPIO_FUNC_SIO);

    gpio_set_dir(PIN_CS, GPIO_OUT);
    gpio_set_dir(PIN_DC, GPIO_OUT);
    gpio_set_dir(PIN_nRESET, GPIO_OUT);

    gpio_put(PIN_CS, 1); // CS high
    gpio_put(PIN_DC, 0); // DC low
    gpio_put(PIN_nRESET, 1); // nRESET high

    // initialize SPI0, requesting 100 MHz
    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SDI, GPIO_FUNC_SPI);
    spi_init(spi0, 100 * 1000 * 1000);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

// Picture* load_image(const char* image_data);
// void free_image(Picture* pic);
static Picture g_static_pic;

static Picture* load_image(const char* image_data) {
    if (!image_data) {
        return NULL;
    }
    g_static_pic.width = SRC_W;
    g_static_pic.height = SRC_H;
    g_static_pic.bytes_per_pixel = 2;
    g_static_pic.pixel_data = (uint8_t*)image_data;
    return &g_static_pic;
}

static void free_image(Picture* pic) {
    (void)pic;
}

static uint16_t g_full_240x320[DST_W * DST_H]; /* 153,600 bytes */

static void draw_120x160_scaled_2x(const Picture *src_pic) {
    if (!src_pic || !src_pic->pixel_data) {
        return;
    }

    for (uint16_t sy = 0; sy < SRC_H; sy++) {
        const uint16_t *src_row = (const uint16_t *)(src_pic->pixel_data + (uint32_t)sy * SRC_W * 2u);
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

int main() {
    stdio_init_all();

    init_spi_lcd();

    LCD_Setup();
    LCD_Clear(0x0000); // Clear the screen to black

    #ifdef ANIMATION
    // Every other frame, as in the original code
    for (int i = 0; i < (int)FLASH_NUM_FRAMES; i += 2) {
        Picture* frame_pic = load_image((const char*)FRAMES[i]);
        if (frame_pic) {
            draw_120x160_scaled_2x(frame_pic);
            free_image(frame_pic);
        }
        sleep_ms(100); // Adjust delay as needed
    }
    #endif

    LCD_Clear(0xFC18); //shows animation stopped

    for(;;);
}
#endif
