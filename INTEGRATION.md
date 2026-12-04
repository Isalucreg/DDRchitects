# DDRchitects: one board, whole game

## Flash it
PlatformIO > pick ONE env: `easy`, `medium` or `hard` > Upload
(or `python choose_and_flash.py`). Only one video + one song fit in the 16 MB
flash, so difficulty is chosen when you flash.

Per-teammate test builds (each has its own `main`): `display_test`,
`trellis_test`, `audio_test`, `video_test`.

## Wiring (one Proton board, common GND)
| Part | Proton pins |
|---|---|
| Arrow TFT (SPI0) | SDI GP23, SCK GP22, CS GP21, DC GP19, RESET GP20 |
| Score TFTs (same SPI0 wires as the arrow TFT) | MOSI GP23, SCK GP22, DC GP18, RESET GP15 |
| Status screen CS / High-score screen CS | GP16 / GP17 |
| NeoTrellis (I2C1) | SDA GP2, SCL GP3 (address 0x2E) |
| Speaker (PWM) | GP36 (through a series resistor/cap or amp) |
| SD card (SPI1, optional) | MISO GP28 (+10 kΩ pull-up to 3.3 V), CS GP29, SCK GP30, MOSI GP31 |
TFT VCC + backlight on 3.3 V. Leave GP0/GP1 (serial monitor) and GP24 (SWD) free.
The SD card is not used: the audio is stored in flash.

## How it runs
- Core 0: audio feeding, NeoTrellis polling, scoring (`src/main.c`).
- Core 1: all screens (`video.c` arrows, `display.c` score screens).
- Press any arrow to start. Hit arrows as they reach the top receptors.
  PERFECT = 100, GOOD = 50. After the song: UP/DOWN change a letter,
  RIGHT = next/confirm, LEFT = back; the score goes on the high-score screen.
  Press any arrow to play again. High scores are RAM only (lost on power-off).

## Things to tune
- `CHART_OFFSET_MS` (top of `src/main.c`, or `-DCHART_OFFSET_MS=...` in
  platformio.ini): shift if hits feel early/late versus the music.
- `WIN_PERFECT_MS` / `WIN_GOOD_MS`: hit windows.

## Generated data
`include/charts.h` (when each arrow lands, read off the video frames) and
`include/frame_plan.h` (frames kept so video + audio fit in flash) come from
`python tools/gen_game_data.py` (needs numpy). Easy and medium drop a few
evenly spaced video frames (they hold the previous picture); hard keeps all.

## SD-card audio (optional)
Songs can be streamed from the SD card instead of flash: build `card_easy`, `card_medium` or `card_hard`
(all video frames are then kept). Format the card FAT32 and copy `audio/EZ.wav`, `MD.wav`, `HD.wav`
to the card root. Check wiring first with env `card_test` (mounts, lists files, read speed, 10 s of audio).
Use `card_nopad_easy` to play with the bot instead of the NeoTrellis. The flash-audio envs
(`easy`/`medium`/`hard`) still work unchanged.

High scores: in the card_* builds the table is loaded from / saved to `SCORES.TXT` on the card
(created automatically after the first qualifying game; plain text, safe to delete to reset).
Flash-audio builds keep scores in RAM only.

High scores only on the card (song stays in flash): build `scores_easy` / `scores_medium` / `scores_hard`
(or `scores_nopad_easy`). The card needs just a FAT32 format; `SCORES.TXT` is created automatically.
