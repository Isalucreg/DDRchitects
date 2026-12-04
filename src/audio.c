#include "audio.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/timer.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"

static int16_t audio_buffer[AUDIO_BUFFER_SIZE];

static volatile uint32_t write_index = 0;
static volatile uint32_t read_index = 0;
static volatile bool playing = false;
static volatile uint32_t underruns = 0;

static uint audio_slice;
static uint audio_channel;

static uint16_t pwm_top;
static uint16_t pwm_period;
static repeating_timer_t sample_timer;
static uint32_t audio_sample_rate = 44100;
static uint32_t sample_interval_base = 0;
static uint32_t sample_interval_remainder = 0;
static uint32_t sample_interval_accumulator = 0;

static uint16_t pcm_to_pwm(int16_t sample)
{
    uint32_t value = (uint32_t)((int32_t)sample + 32768);
    return (uint16_t)((value * pwm_period) >> 16);
}

static bool audio_sample_callback(repeating_timer_t *timer)
{
    sample_interval_accumulator += sample_interval_remainder;

    uint32_t next_interval_us = sample_interval_base;

    if (sample_interval_accumulator >= audio_sample_rate) {
        sample_interval_accumulator -= audio_sample_rate;
        next_interval_us++;
    }

    timer->delay_us = -(int64_t)next_interval_us;


    if (!playing) {
        pwm_set_chan_level(audio_slice, audio_channel,
                           pwm_period / 2);
        return true;
    }

    uint32_t read = read_index;
    uint32_t write = write_index;

    if (read == write) {
        pwm_set_chan_level(audio_slice, audio_channel,
                           pwm_period / 2);
        underruns++;
        return true;
    }

    int16_t sample = audio_buffer[read];

    read_index = (read + 1) & (AUDIO_BUFFER_SIZE - 1);

    pwm_set_chan_level(audio_slice, audio_channel,
                       pcm_to_pwm(sample));

    return true;
}

void audio_init(uint32_t sample_rate)
{
    audio_slice = pwm_gpio_to_slice_num(AUDIO_PWM_PIN);
    audio_channel = pwm_gpio_to_channel(AUDIO_PWM_PIN);

    write_index = 0;
    read_index = 0;
    playing = false;
    underruns = 0;

    gpio_set_function(AUDIO_PWM_PIN, GPIO_FUNC_PWM);

    // Set PWM carrier frequency to approximately 100 kHz.
    uint32_t system_clock = clock_get_hz(clk_sys);
    pwm_top = (uint16_t)(system_clock / 100000u - 1u);
    pwm_period = pwm_top + 1u;

    pwm_set_clkdiv(audio_slice, 1.0f);
    pwm_set_wrap(audio_slice, pwm_top);

    pwm_set_chan_level(audio_slice, audio_channel,
                       pwm_period / 2);

    pwm_set_enabled(audio_slice, true);

    // Start the sample timer at approximately 22 us.
    // The callback adjusts subsequent intervals to achieve 44.1 kHz.
    // Configure sample timing using the requested sample rate.
    if (sample_rate == 0 || sample_rate > 1000000u) {
        sample_rate = AUDIO_SAMPLE_RATE;
    }

    audio_sample_rate = sample_rate;
    sample_interval_base = 1000000u / audio_sample_rate;
    sample_interval_remainder = 1000000u % audio_sample_rate;
    sample_interval_accumulator = 0;

    add_repeating_timer_us(
        -(int64_t)sample_interval_base,
        audio_sample_callback,
        NULL,
        &sample_timer
    );
}

void audio_play(void)
{
    playing = true;
}

void audio_pause(void)
{
    uint32_t state = save_and_disable_interrupts();

    playing = false;

    restore_interrupts(state);

    pwm_set_chan_level(audio_slice, audio_channel, pwm_period / 2);
}

void audio_stop(void)
{
    uint32_t state = save_and_disable_interrupts();

    playing = false;
    read_index = write_index;

    restore_interrupts(state);
}

void audio_reset(void)
{
    uint32_t state = save_and_disable_interrupts();

    playing = false;
    read_index = 0;
    write_index = 0;
    underruns = 0;

    restore_interrupts(state);

    pwm_set_chan_level(audio_slice, audio_channel, pwm_period / 2);
}


size_t audio_submit_samples(const int16_t *samples, size_t count)
{
    if (samples == NULL) {
        return 0;
    }

    size_t submitted = 0;

    while (submitted < count) {
        uint32_t write = write_index;
        uint32_t next = (write + 1) & (AUDIO_BUFFER_SIZE - 1);

        if (next == read_index) {
            break;
        }

        audio_buffer[write] = samples[submitted];

        __compiler_memory_barrier();

        write_index = next;
        submitted++;
    }

    return submitted;
}

size_t audio_get_buffered_samples(void)
{
    uint32_t write = write_index;
    uint32_t read = read_index;

    return (write - read) & (AUDIO_BUFFER_SIZE - 1);
}

uint32_t audio_get_underruns(void)
{
    uint32_t state = save_and_disable_interrupts();

    uint32_t result = underruns;

    restore_interrupts(state);

    return result;
}
