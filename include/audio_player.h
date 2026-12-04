#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#include <stdint.h>
#include <stdbool.h>

void player_init(void);
void player_update(void);

// Songs are numbered 1..3. In the game build only the song for the chosen
// difficulty (easy/medium/hard environment) is stored in flash, as song 1.
bool player_play_song(uint8_t song_number);
void player_stop(void);
void player_pause(void);
void player_resume(void);
void player_restart(void);

bool player_is_playing(void);

// True once samples are actually being played, and the time_us_64() value
// at which that began. The game clock (arrow timing, video) starts there.
bool     player_has_started(void);
uint64_t player_start_time_us(void);

#endif
