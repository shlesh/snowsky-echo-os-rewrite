# Porting to the SNOWSKY ECHO

What differs from the Echo Mini, which GILB was written for. The full notes on the stock firmware are in
[snowsky-echo-fw](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md).

**Seen** means observed on a real ECHO. **Read** means read from its V3.0.0 firmware, not yet tried with our code.

| Part | ECHO | Echo Mini | State |
|---|---|---|---|
| Chip | Rockchip RKnanoD, two Cortex-M3 cores | the same | Read |
| Screen | 480 x 222, first visible panel row 49, very likely an ST7796-type controller | 320 x 170, row 35 | Read |
| Buttons | the same five voltage ranges on ADC channel 1; power on GPIO2.5 | the same | Read; which button gives which range is very likely the same too |
| Audio chips | two on I2C at `0x60` and `0x66`, very likely CS43131 | the same | Read |
| Pins | nearly all the same | | Read; battery, charging, sockets and Bluetooth need checking one by one |
| Internal storage | about 7.5 GB, FAT32 | 8 GB or 512 MB | Seen; the stock firmware finds its areas the way `emmc_layout()` does (Read), with a bigger firmware area whose size has not been read yet |
| Update file | `ECHOV300.IMG`; the updater checks a marker and a repeated header, not a signature | `HIFIECnn.IMG`, `MINIVnnn.IMG` | Read; a modified stock image installs: seen |
| USB rescue mode | `2207:262d`: player off, hold every button but Power while plugging in | similar | Entering it: seen. Restoring through it: not tried |

## Before the first image

1. Read the ECHO's internal storage layout and compare it with `firmware/drivers/emmc_layout.h`:
   `tools/rescue_read.py`, which can only read.
2. Restore the stock firmware through the rescue mode once, so that a bad image can always be undone.
3. Write the ECHO's panel setup (`firmware/drivers/panel_init_rknanoc.c`) and check every pin in
   `firmware/drivers/board_rknanoc.c`.
4. Make the first test image only draw on the screen and read the buttons. It must not write to storage.

Until then `make BOARD=echo` builds the simulator and nothing else.

## How the screen size works

`BOARD=echo` sets `PANEL_ECHO`, which changes `DISPLAY_W`, `DISPLAY_H` and `PANEL_ROW_OFFSET` in
`firmware/drivers/display.h`. Drawing code takes its places from those. The built-in layouts for this screen are in
`firmware/ui/layout_text_echo.inc`; [LAYOUTS.md](LAYOUTS.md) explains the format, with the Echo Mini's numbers.

Check after a change to shared code: the Echo Mini simulator (`make sim BOARD=8g`) must still draw the same screens.

## Releases

`.github/workflows/release.yml` runs on every push to `main`: the tests, a build for the player's chip, and the
Windows and Linux simulators, each started and played with before anything is published. The version is
`0.1.<number of commits>`, also shown in Settings > System > About. If a test fails, no release appears.

**The firmware file for the player** is part of the workflow but switched off. It turns on when the file
`release/PLAYER_IMAGE` exists; its text goes into the release notes (how to install, what has been tried on a real
ECHO). Add it only when the four steps above are done, `make cfw-img BOARD=echo` builds an `ECHOVnnn.IMG` without
any file of FiiO's, and that image has run on a real ECHO.

To build the same packages by hand: `sh tools/make_release.sh 0.1.0 dist DIR` (`DIR`: SDL's mingw folder, see
`sim/Makefile`).

## The chip's memory

Code that stays loaded has 162,048 bytes. With Settings > Buttons and all themes in, 1,152 of them are free (Echo Mini build,
arm-none-eabi-gcc 13.2.1). The release build stops below 512, so new features belong in overlays, loaded only
while they are used ([MEMORY_MAP.md](MEMORY_MAP.md)). The ECHO's bigger screen has not been linked for the chip yet.

## Host tests

`sh tools/check.sh` runs them all side by side in about a minute. It needs `lame`, `flac`, `ffmpeg`, `vorbis-tools`,
`opus-tools`, `mtools`, `dosfstools` and `libsdl2-dev`. Eight checks no longer match GILB's own drawing code and fail
the same way in GILB at the imported commit: two in `test_display_list`, four in `test_font_ppm`, one in `test_text`
and one in `tools/test_fs_write.py` (the text in a screenshot). `check.sh` allows these eight and no others;
`make host-tests` stops at the first.
