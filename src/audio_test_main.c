// audio_test_main.c -- Connor's stand-alone audio player (serial commands
// 1/2/3, stop, pause, resume, restart). Build with PlatformIO > audio_test.
// In the game build only one song is stored (song 1 = the chosen difficulty).
#ifdef AUDIO_TEST
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "audio_player.h"

#define COMMAND_BUFFER_SIZE 32

int main(void)
{
    stdio_init_all();

    player_init();

    char command_buffer[COMMAND_BUFFER_SIZE];
    size_t command_length = 0;

    printf("\nAvailable commands:\n");
    printf("1       - Play Song 1\n");
    printf("2       - Play Song 2\n");
    printf("3       - Play Song 3\n");
    printf("stop    - Stop playback\n");
    printf("pause   - Pause playback\n");
    printf("resume  - Resume playback\n");
    printf("restart - Restart current song\n\n");

    while (true)
    {
        //keep audio buffer filled
        player_update();

        //check for terminal input without block
        int ch = getchar_timeout_us(0);

        if (ch != PICO_ERROR_TIMEOUT)
        {
            if (ch == '\r' || ch == '\n')
            {
                if (command_length > 0)
                {
                    command_buffer[command_length] = '\0';

                    if (strcmp(command_buffer, "1") == 0)
                        player_play_song(1);

                    else if (strcmp(command_buffer, "2") == 0)
                        player_play_song(2);

                    else if(strcmp(command_buffer,"3") == 0) 
                        player_play_song(3);

                    else if (strcmp(command_buffer, "stop") == 0)
                        player_stop();

                    else if (strcmp(command_buffer, "pause") == 0)
                        player_pause();

                    else if (strcmp(command_buffer, "resume") == 0)
                        player_resume();

                    else if (strcmp(command_buffer, "restart") == 0)
                        player_restart();

                    else
                        printf("Unknown command: %s\n", command_buffer);

                    command_length = 0;
                }
            }
            else if (ch == '\b' || ch == 127)
            {
                if (command_length > 0)
                    command_length--;
            }
            else if (command_length < COMMAND_BUFFER_SIZE - 1)
            {
                command_buffer[command_length++] = (char)ch;
            }
        }

        tight_loop_contents();
    }
}
#endif
