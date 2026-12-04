
#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include <stddef.h>

// Audio format: 16-bit signed PCM, mono, 44.1 kHz
#define AUDIO_MONO 1
#define AUDIO_STEREO 2
#define AUDIO_CHANNELS AUDIO_MONO
#define AUDIO_BITS_PER_SAMPLE 16

// Audio configuration
#define AUDIO_SAMPLE_RATE 44100
#define AUDIO_PWM_PIN 36
#ifdef CARD_AUDIO
#define AUDIO_BUFFER_SIZE 8192   // ~186 ms: rides out SD card stalls
#else
#define AUDIO_BUFFER_SIZE 2048
#endif

// Initialize audio hardware
void audio_init(uint32_t sample_rate);

// Start playback
void audio_play(void);
void audio_pause(void);
void audio_stop(void);

void audio_reset(void);

// Submit signed 16-bit PCM samples
size_t audio_submit_samples(const int16_t *samples, size_t count);
size_t audio_get_buffered_samples(void);

// Get number of buffer underruns
uint32_t audio_get_underruns(void);

#endif
