// Shared access to the SD card. Both cores may use FatFs (core 0 streams the
// song, core 1 loads/saves high scores), so every FatFs call must be made
// between sd_lock() and sd_unlock().
#ifndef SD_IO_H
#define SD_IO_H
#include <stdbool.h>
#include "ff.h"

void sd_lock(void);
void sd_unlock(void);
// Mount the card if it is not mounted yet. Call with the lock held.
bool sd_ensure_mounted(void);

#endif
