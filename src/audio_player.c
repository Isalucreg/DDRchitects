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

#if ANIM == 1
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

typedef struct
{
    const int16_t *samples;
    size_t sample_count;
} audio_song_t;

static const audio_song_t songs[] = {
    { SONG_SAMPLES, SONG_COUNT_SAMPLES }
};


#define SONG_COUNT (sizeof(songs) / sizeof(songs[0]))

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
        sample_position >= song->sample_count &&
        audio_get_buffered_samples() == 0)
    {
        audio_stop();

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
