// SD card check: mount, list the root folder, time a read, then stream the
// song through the audio pin for ~10 s.   Build env: card_test
#ifdef CARD_TEST
#include <stdio.h>
#include "pico/stdlib.h"
#include "ff.h"
#include "audio.h"
#include "audio_player.h"

#ifndef ANIM
#define ANIM 1
#endif
#if ANIM == 1
#define F "EZ.WAV"
#elif ANIM == 2
#define F "MD.WAV"
#else
#define F "HD.WAV"
#endif

int main(void)
{
    stdio_init_all();
    sleep_ms(3000);
    printf("\n=== SD test ===\n");

    static FATFS fs;
    FRESULT r = f_mount(&fs, "", 1);
    printf("mount: %s (code %d)\n", r == FR_OK ? "OK" : "FAILED", (int)r);
    if (r != FR_OK) {
        printf("Check: wiring (MISO GP28 + 10k pull-up, CS GP29, SCK GP30, MOSI GP31), 3.3 V, card is FAT32.\n");
        for (;;) sleep_ms(1000);
    }

    DIR dir; FILINFO fi;
    printf("Files in card root:\n");
    if (f_opendir(&dir, "") == FR_OK) {
        while (f_readdir(&dir, &fi) == FR_OK && fi.fname[0])
            printf("  %-14s %10lu bytes\n", fi.fname, (unsigned long)fi.fsize);
        f_closedir(&dir);
    }

    FIL f;
    r = f_open(&f, F, FA_READ);
    printf("open %s: %s (code %d)\n", F, r == FR_OK ? "OK" : "FAILED", (int)r);
    if (r == FR_OK) {
        static uint8_t buf[2048];
        UINT got, total = 0;
        uint32_t t0 = time_us_32();
        while (total < 512 * 1024 && f_read(&f, buf, sizeof buf, &got) == FR_OK && got)
            total += got;
        uint32_t us = time_us_32() - t0;
        printf("read %u bytes in %lu ms = %lu KB/s (need >= 90 KB/s)\n", total,
               (unsigned long)(us / 1000), (unsigned long)((uint64_t)total * 1000 / (us ? us : 1)));
        f_close(&f);
    }

    player_init();
    if (!player_play_song(1)) { printf("song failed to start\n"); for (;;) sleep_ms(1000); }
    printf("Playing %s on GP36 for 10 s...\n", F);
    absolute_time_t end = make_timeout_time_ms(10000);
    while (!time_reached(end))
        player_update();
    printf("Audio underruns: %lu (0 is perfect)\n", (unsigned long)audio_get_underruns());
    player_stop();
    for (;;) sleep_ms(1000);
}
#endif
