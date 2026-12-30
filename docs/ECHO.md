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
| Pins | the same, except that GPIO2.0 and GPIO2.1 have swapped jobs: [below](#pins) | | Read |
| Battery | the same measurement and levels | | Read |
| Bluetooth | a separate module on UART1 with the same messages | the same | Read |
| Internal storage | the same 8 GB size, other areas: [below](#storage-layout) | 8 GB or 512 MB | Read from a real one |
| Update file | `ECHOV300.IMG`; the updater checks a marker and a repeated header, not a signature | `HIFIECnn.IMG`, `MINIVnnn.IMG` | Read; a modified stock image installs: seen |
| USB rescue mode | `2207:262d`: player off, hold every button but Power while plugging in | similar | Entering it, reading and writing: seen |

## Before the first image

1. Done: read the ECHO's internal storage layout and compare it with `firmware/drivers/emmc_layout.h`.
2. Done: write through the rescue mode ([below](#writing-through-the-rescue-mode)), so that a bad image can be undone.
3. Write the ECHO's panel setup (`firmware/drivers/panel_init_rknanoc.c`) and put the pins below into
   `board_rknanoc.c`, `dac_cs43131.c` and `bt_jieli.c`.
4. Make the first test image only draw on the screen and read the buttons. It must not write to storage. It should also show the levels of GPIO0.11, GPIO0.13, GPIO2.3 and
   GPIO2.8, to settle the socket question below.

Until then `make BOARD=echo` builds the simulator and nothing else.

## Storage layout

Read from a real ECHO on stock 3.0.0 through the rescue mode, with `tools/rescue_read.py`, which can only read.
Sectors of 512 bytes; the chip's loader counts from storage sector `0x2000`.

| Loader sector | Storage sector | What |
|---|---|---|
| not readable | `0x40` ... | the boot ROM's own blocks |
| `0x00000` | `0x02000` | firmware copy 1: 75,360 sectors, then a copy of its header |
| `0x12800` | `0x14800` | up to `0x14000`: remains of older images; unused |
| `0x14000` | `0x16000` | firmware copy 2, the same header |
| `0x28000` | `0x2A000` | `SAVE`: the player's settings, and small tables up to `0x28C00` |
| `0x28C00` | `0x2AC00` | the stock firmware's media library, up to `0x7C840` |
| `0x8C000` | `0x8E000` | the music storage: partition table, one partition from sector 64 of 14,688,192 sectors |

- The firmware area is `0x28000` sectors (80 MiB), so an image can have up to `0x14000` (40 MiB). The Echo Mini has 68 MiB.
- The music storage's size over USB, 14,688,256 sectors, ends exactly at the chip's end (15,269,888).
- `emmc_layout()` finds all of this without a change; `firmware/drivers/tests/test_emmc_layout.c` has these numbers.
- Firmware copy 1 was byte for byte the image installed by the normal update, so that is how an update is stored.
- Copy 1 and copy 2 were identical. The stock updater finishes copy 1 before it touches copy 2.
- GILB's boot log writes to loader sector `0x10EA4`, free on the Echo Mini and inside the firmware here. It is
  switched off for the ECHO (`firmware/services/bootcrumb.c`).

To read your own player: `python tools/rescue_read.py report.txt backup.bin`, on Windows with the WinUSB driver
for USB `2207:262D` (Zadig). The backup is for restoring that player; it holds FiiO's firmware, so do not publish it.

## Writing through the rescue mode

`tools/rescue_write.py` was tried on a real ECHO. It wrote 1 and 32 sectors to an unused place (loader sector
`0x13F00`), read them back and put the old content back. Then it wrote firmware copy 2 over itself, 75,361 sectors,
and read it back the same. Copy 1, the settings and the sectors around both had not changed. It took 52 seconds.

What this does not show yet: a player with broken firmware coming back to life. The boot ROM's loader does not
depend on the firmware, so it should.

    python tools/rescue_write.py check ECHOV300.IMG report.txt      the test above, with the installed file
    python tools/rescue_write.py restore ECHOV300.IMG report.txt    writes both copies, asks first

The tool accepts only a stock-type ECHO image whose header, marker and checksum are right, and it cannot write
outside the firmware area.

## Pins

From the stock 3.0.0 code; module and address of each are in the
[OS notes](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md#pins). What must change in our code:

| Job | ECHO | Echo Mini in our code |
|---|---|---|
| sound: headphones | GPIO2.1 = 0, GPIO2.14 = 1 | GPIO2.0 = 0, GPIO2.14 = 1 |
| sound: Bluetooth | GPIO2.1 = 1, GPIO2.14 = 0 | GPIO2.0 = 1, GPIO2.14 = 0 |
| sound: muted | GPIO2.1 = 1, GPIO2.14 = 1 | GPIO2.0 = 1, GPIO2.14 = 1 |
| sound chips on | GPIO2.14 = 1, GPIO2.1 = 1, GPIO1.4 = 0, GPIO2.2 = 1, 11 ms; no reset pulse | 512 MB: the same with GPIO2.0. 8 GB: a reset pulse on GPIO2.1 |
| USB supply: normal | GPIO0.14 = 1, GPIO2.0 = 1 | 512 MB: GPIO0.14 = 1, GPIO2.1 by a strap pin |
| USB supply: no charging | GPIO0.14 = 0, GPIO2.0 = 1 | 512 MB: the same with GPIO2.1 |
| USB supply: battery only | GPIO0.14 = 0, GPIO2.0 = 0 | 512 MB: the same with GPIO2.1 |
| switching off | GPIO0.14 = 0, GPIO2.0 = 0, 5 ms, GPIO2.6 = 0 | GPIO2.6 = 0 |

**The Echo Mini's pins must never run on an ECHO**: its mute and reset writes would switch the ECHO's supply.

The same on both: backlight GPIO2.4, panel reset GPIO2.15, power key GPIO2.5, power hold GPIO2.6, sound chips' supply
GPIO2.2 and GPIO1.4, Bluetooth GPIO2.7 / 2.16 / 2.17, card detect GPIO0.11, "charged" GPIO2.3, clock chip on GPIO2.12 / 2.13.

To check on a real ECHO: GPIO2.8. The stock code treats high as "a plug in the second socket", where `board_jack()`
has low for the Echo Mini.

**Panel**: reset high 50 ms, low 150 ms, high 30 ms, then one fixed list of 24 commands and `36 68`. The stock code
does not ask the panel for an ID. The row window starts at 49.

## Ideas from the stock firmware

- **Gain option**: the stock firmware sets the sound chips' register `0x080000` to `0x10` or `0x31` from an option. Our driver
  always uses `0x10`.
- **Filter option**: it writes five different values to register `0x090000`, very likely the digital filter.
- **A second volume table**, chosen by GPIO2.8.
- **Safe development**: `board_reboot_rockusb()` restarts a player into the rescue mode from software. A test image should
  offer it on a button and fall back to it when it does not get through its start.
- **Files over Bluetooth** look impossible: the module has no message for them and none for being visible to a phone.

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
ECHO). Add it only when the four steps at the top are done, `make cfw-img BOARD=echo` builds an `ECHOVnnn.IMG` without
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
