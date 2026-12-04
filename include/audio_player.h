#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#include <stdint.h>
#include <stdbool.h>

void player_init(void);
void player_update(void);

bool player_play_song(uint8_t song_number);
void player_stop(void);
void player_pause(void);
void player_resume(void);
void player_restart(void);


bool player_is_playing(void);

#endif