// video.h -- arrow screen (the TFT that plays the falling-arrow video).
// SPI0: SDI GP23, SCK GP22, CS GP21, DC GP19, RESET GP20 (see lcd.c).
// Every call must come from the same core as the score screens (display.c),
// because both share the one-screen-at-a-time lcd.c driver.
#ifndef VIDEO_H
#define VIDEO_H

#include <stdint.h>

#define VIDEO_FRAME_US 133333u   // the video runs at 7.5 frames per second

void     video_init(void);              // SPI0 + LCD setup, black screen
unsigned video_frame_count(void);       // number of frames in the video
void     video_show_frame(unsigned i);  // draw frame i (0 .. count-1)

#endif
