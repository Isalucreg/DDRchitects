// High-score table. With -DCARD_AUDIO (the card_* builds) it is loaded from and
// saved to SCORES.TXT on the SD card; otherwise it lives in RAM only.
#ifndef HISCORE_H
#define HISCORE_H
#include <stdint.h>
#include "game_types.h"
#include "display.h"      // NUM_SCORES

typedef struct {
    char     initials[4];
    uint32_t score;
} HighScore;

void hiscore_load(void);                                   // read SCORES.TXT (no-op without SD)
int  hiscore_insert(Mode m, uint32_t score, const char *initials);  // saves; rank or -1
const HighScore *hiscore_get(Mode m, int rank);

#endif
