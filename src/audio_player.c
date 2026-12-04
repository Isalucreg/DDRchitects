#include "audio_player.h"
#include "audio.h"
#include <stdio.h>

#include "pico/stdlib.h"

// ANIM is set by the PlatformIO environment: 1=easy, 2=medium, 3=hard.
// Only that difficulty's song is compiled in, so the flash holds one song
// (all three songs plus a video would not fit in 16 MB).
#ifndef ANIM
#define ANIM 1
#endif

#ifdef CARD_AUDIO
// Song comes from the SD card (EZ.WAV / MD.WAV / HD.WAV in the card root).
#include "ff.h"
#include "sd_io.h"
#if ANIM == 1
#define SONG_FILE "EZ.WAV"
#elif ANIM == 2
#define SONG_FILE "MD.WAV"
#else
#define SONG_FILE "HD.WAV"
#endif
#elif ANIM == 1
#include "easy_audio.h"
#define SONG_SAMPLES easy_samples
#define SONG_COUNT_SAMPLES EASY_SAMPLES_COUNT
#elif ANIM == 2
#include "medium_audio.h"
#define SONG_SAMPLES medium_samples
#define SONG_COUNT_SAMPLES MEDIUM_SAMPLES_COUNT
#elif ANIM == 3
#include "hard_audio.h"
#define SONG_SAMPLES hard_samples
#define SONG_COUNT_SAMPLES HARD_SAMPLES_COUNT
#else
#error "ANIM must be 1, 2 or 3"
#endif

#ifndef CARD_AUDIO
typedef struct
{
    const int16_t *samples;
    size_t sample_count;
} audio_song_t;

static const audio_song_t songs[] = {
    { SONG_SAMPLES, SONG_COUNT_SAMPLES }
};


#define SONG_COUNT (sizeof(songs) / sizeof(songs[0]))
#else
#define SONG_COUNT 1

// ---- SD card streaming ---------------------------------------------------
// 44-byte-style WAV: we walk the chunks to find "fmt " and "data".
#define SD_CHUNK_BYTES 2048            // one f_read (4 sectors)
static FIL     sd_file;
static bool    sd_open = false;
static uint32_t sd_data_start = 0;     // file offset of first PCM byte
static uint32_t sd_bytes_left = 0;     // PCM bytes not yet read
static int16_t sd_stage[SD_CHUNK_BYTES / 2];
static size_t  sd_stage_len = 0;       // samples in stage
static size_t  sd_stage_pos = 0;       // next sample to submit
uint32_t g_sd_read_errors = 0;

static void sd_close_song_locked(void)      // caller holds the SD lock
{
    if (sd_open) { f_close(&sd_file); sd_open = false; }
    sd_stage_len = sd_stage_pos = 0;
    sd_bytes_left = 0;
}

static void sd_close_song(void)
{
    sd_lock();
    sd_close_song_locked();
    sd_unlock();
}

static bool sd_open_song_locked(void);
static bool sd_open_song(void)
{
    sd_close_song();
    sd_lock();
    bool ok = sd_open_song_locked();
    sd_unlock();
    return ok;
}

static bool sd_open_song_locked(void)
{
    if (!sd_ensure_mounted()) return false;
    FRESULT r = f_open(&sd_file, SONG_FILE, FA_READ);
    if (r != FR_OK) { printf("SD: cannot open %s (FatFs error %d)\n", SONG_FILE, (int)r); return false; }
    sd_open = true;

    uint8_t hdr[12];
    UINT br;
    if (f_read(&sd_file, hdr, 12, &br) != FR_OK || br != 12 ||
        hdr[0] != 'R' || hdr[1] != 'I' || hdr[2] != 'F' || hdr[3] != 'F' ||
        hdr[8] != 'W' || hdr[9] != 'A' || hdr[10] != 'V' || hdr[11] != 'E') {
        printf("SD: %s is not a WAV file\n", SONG_FILE);
        sd_close_song_locked();
        return false;
    }
    uint32_t pos = 12;
    bool fmt_ok = false;
    while (1) {
        uint8_t ch[8];
        if (f_read(&sd_file, ch, 8, &br) != FR_OK || br != 8) break;
        uint32_t sz = ch[4] | (ch[5] << 8) | (ch[6] << 16) | ((uint32_t)ch[7] << 24);
        pos += 8;
        if (ch[0]=='f' && ch[1]=='m' && ch[2]=='t' && ch[3]==' ' && sz >= 16) {
            uint8_t f[16];
            if (f_read(&sd_file, f, 16, &br) != FR_OK || br != 16) break;
            uint16_t tag = f[0] | (f[1] << 8), chans = f[2] | (f[3] << 8);
            uint32_t rate = f[4] | (f[5] << 8) | (f[6] << 16) | ((uint32_t)f[7] << 24);
            uint16_t bits = f[14] | (f[15] << 8);
            fmt_ok = (tag == 1 && chans == 1 && rate == 44100 && bits == 16);
            if (!fmt_ok)
                printf("SD: %s must be 44100 Hz mono 16-bit PCM (got tag %u, %u ch, %lu Hz, %u bit)\n",
                       SONG_FILE, tag, chans, (unsigned long)rate, bits);
            pos += 16;
            sz -= 16;
        }
        if (ch[0]=='d' && ch[1]=='a' && ch[2]=='t' && ch[3]=='a') {
            if (!fmt_ok) break;
            uint32_t avail = (uint32_t)f_size(&sd_file) - pos;
            sd_data_start = pos;
            sd_bytes_left = (sz < avail ? sz : avail) & ~1u;
            return true;
        }
        pos += sz + (sz & 1);
        if (f_lseek(&sd_file, pos) != FR_OK) break;
    }
    printf("SD: no usable audio data in %s\n", SONG_FILE);
    sd_close_song_locked();
    return false;
}

// Move at most one chunk from the card into the audio ring buffer.
// Returns true when the whole song has been handed to the ring buffer.
static bool sd_feed(void)
{
    // 1) push whatever is staged
    if (sd_stage_pos < sd_stage_len) {
        sd_stage_pos += audio_submit_samples(&sd_stage[sd_stage_pos],
                                             sd_stage_len - sd_stage_pos);
        if (sd_stage_pos < sd_stage_len) return false;
    }
    if (sd_bytes_left == 0) return true;

    // 2) only touch the card when the ring has room for a whole chunk
    size_t free_slots = (AUDIO_BUFFER_SIZE - 1) - audio_get_buffered_samples();
    if (free_slots < SD_CHUNK_BYTES / 2) return false;

    UINT want = sd_bytes_left < SD_CHUNK_BYTES ? sd_bytes_left : SD_CHUNK_BYTES, got = 0;
    sd_lock();
    FRESULT r = f_read(&sd_file, sd_stage, want, &got);
    sd_unlock();
    if (r != FR_OK || got == 0) {
        g_sd_read_errors++;
        sd_bytes_left = 0;                  // give up: song ends early
        sd_stage_len = sd_stage_pos = 0;
        return true;
    }
    sd_bytes_left -= got;
    sd_stage_len = got / 2;
    sd_stage_pos = audio_submit_samples(sd_stage, sd_stage_len);
    return false;
}
#endif

static int current_song = -1;
static size_t sample_position = 0;

static bool initialized = false;
static bool paused = false;
static bool playing = false;
static bool playback_started = false;
static volatile uint64_t playback_start_us = 0;

static void print_current_song(void)
{
    if (current_song < 0)
    {
        printf("Current song: None\n");
    }
    else
    {
        printf("Current song: Song %d\n", current_song + 1);
    }
}


void player_init(void)
{
    audio_init(44100);
#ifdef CARD_AUDIO
    sd_open = false;
#endif

    current_song = -1;
    sample_position = 0;

    paused = false;
    playing = false;
    initialized = true;

    printf("Audio player initialized.\n");
    print_current_song();
}


bool player_play_song(uint8_t song_number)
{
    if (!initialized)
        return false;

    if (song_number < 1 || song_number > SONG_COUNT)
    {
        printf("Invalid song number.\n");
        return false;
    }

    audio_stop();
    audio_reset();
#ifdef CARD_AUDIO
    if (!sd_open_song())
        return false;
#endif

    current_song = song_number - 1;
    sample_position = 0;

    paused = false;
    playing = true;
    playback_started = false;

    print_current_song();

    return true;
}

void player_update(void)
{
    if (!initialized || !playing || paused)
        return;

#ifdef CARD_AUDIO
    bool all_submitted = sd_feed();
#else
    const audio_song_t *song = &songs[current_song];

    // Feed more samples into the audio buffer.
    if (sample_position < song->sample_count)
    {
        size_t remaining = song->sample_count - sample_position;

        size_t submitted = audio_submit_samples(
            &song->samples[sample_position],
            remaining
        );

        sample_position += submitted;
    }
    bool all_submitted = sample_position >= song->sample_count;
#endif

    // Start playback once the buffer has enough samples.
    if (!playback_started &&
        audio_get_buffered_samples() >= AUDIO_BUFFER_SIZE / 2)
    {
        audio_play();
        playback_start_us = time_us_64();
        playback_started = true;
    }

    // Finish when all samples have been submitted and played.
    if (playback_started &&
        all_submitted &&
        audio_get_buffered_samples() == 0)
    {
        audio_stop();
#ifdef CARD_AUDIO
        sd_close_song();
#endif

        playing = false;
        playback_started = false;
        current_song = -1;

        print_current_song();
        printf("Playback finished.\n");
    }
}

void player_stop(void)
{
    if (!initialized)
        return;

    audio_stop();
    audio_reset();
#ifdef CARD_AUDIO
    sd_close_song();
#endif

    current_song = -1;
    sample_position = 0;

    playing = false;
    paused = false;
    playback_started = false;

    print_current_song();
    printf("Playback stopped.\n");
}

void player_pause(void)
{
    if (!initialized || !playing || paused)
        return;

    audio_pause();

    paused = true;

    printf("Playback paused.\n");
}

void player_resume(void)
{
    if (!initialized || !playing || !paused)
        return;

    paused = false;

    if (playback_started)
    {
        audio_play();
    }

    printf("Playback resumed.\n");
}

void player_restart(void)
{
    if (!initialized || current_song < 0)
        return;

    uint8_t song_number = current_song + 1;

    player_play_song(song_number);

    printf("Playback restarted.\n");
}

bool player_is_playing(void)
{
    return playing && !paused;
}


bool player_has_started(void)
{
    return playing && playback_started;
}

uint64_t player_start_time_us(void)
{
    return playback_start_us;
}
