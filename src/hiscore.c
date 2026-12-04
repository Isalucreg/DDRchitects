#include "hiscore.h"

// Scores go to the SD card in the card_* builds (song from card) and the
// scores_* builds (song in flash, card used only for SCORES.TXT).
#if defined(CARD_AUDIO) || defined(CARD_SCORES)
#define HS_SD 1
#endif
#include <stdio.h>
#include <string.h>

#ifdef HS_SD
#include "sd_io.h"
#define SCORE_FILE "SCORES.TXT"
#endif

static HighScore table[NUM_MODES][NUM_SCORES];

const HighScore *hiscore_get(Mode m, int rank)
{
    return &table[m][rank];
}

#ifdef HS_SD
// File format, one line per entry:  <mode> <rank> <INITIALS> <score>
static void save_to_sd(void)
{
    sd_lock();
    if (sd_ensure_mounted()) {
        FIL f;
        if (f_open(&f, SCORE_FILE, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
            for (int m = 0; m < NUM_MODES; m++)
                for (int i = 0; i < NUM_SCORES; i++)
                    f_printf(&f, "%d %d %s %lu\n", m, i,
                             table[m][i].initials,
                             (unsigned long)table[m][i].score);
            f_close(&f);
        } else {
            printf("SD: cannot write %s\n", SCORE_FILE);
        }
    }
    sd_unlock();
}
#endif

void hiscore_load(void)
{
    for (int m = 0; m < NUM_MODES; m++)          // empty table: "---" and 0
        for (int i = 0; i < NUM_SCORES; i++) {
            strcpy(table[m][i].initials, "---");
            table[m][i].score = 0;
        }
#ifdef HS_SD
    sd_lock();
    if (sd_ensure_mounted()) {
        FIL f;
        if (f_open(&f, SCORE_FILE, FA_READ) == FR_OK) {
            char line[48];
            while (f_gets(line, sizeof line, &f)) {
                int m, i; char ini[8]; unsigned long sc;
                if (sscanf(line, "%d %d %7s %lu", &m, &i, ini, &sc) == 4 &&
                    m >= 0 && m < NUM_MODES && i >= 0 && i < NUM_SCORES) {
                    table[m][i].score = (uint32_t)sc;
                    strncpy(table[m][i].initials, ini, 3);
                    table[m][i].initials[3] = '\0';
                }
            }
            f_close(&f);
        }   // no file yet = empty table
    }
    sd_unlock();
#endif
}

int hiscore_insert(Mode m, uint32_t score, const char *initials)
{
    for (int i = 0; i < NUM_SCORES; i++) {
        if (score > table[m][i].score) {
            for (int j = NUM_SCORES - 1; j > i; j--)
                table[m][j] = table[m][j - 1];          // shift lower ones down
            table[m][i].score = score;
            strncpy(table[m][i].initials, initials, 3);
            table[m][i].initials[3] = '\0';
#ifdef HS_SD
            save_to_sd();
#endif
            return i;
        }
    }
    return -1;
}
