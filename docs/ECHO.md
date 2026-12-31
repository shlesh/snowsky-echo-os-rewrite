# Porting to the SNOWSKY ECHO

What differs from the Echo Mini, which GILB was written for. The full notes on the stock firmware are in
[snowsky-echo-fw](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md).

**Seen** means observed on a real ECHO by a person. **Read** means read from its V3.0.0 firmware, not yet tried with our
code.

| Part | ECHO | Echo Mini | State |
|---|---|---|---|
| Chip | Rockchip RKnanoD, two Cortex-M3 cores | the same | Read |
| Screen | 480 x 222, first visible panel row 49, very likely an ST7796-type controller, direction `36 28` | 320 x 170, row 35 | Seen: upright, right colours, all four edges |
| Buttons | the same five voltage ranges on ADC channel 1, but the volume keys the other way round: [below](#buttons) | | Seen |
| Audio chips | two on I2C at `0x60` and `0x66`, very likely CS43131 | the same | Read |
| Pins | the same, except that GPIO2.0 and GPIO2.1 have swapped jobs: [below](#pins) | | Read |
| Battery | the same measurement and levels | | Seen: 4184 to 4194 mV on a full one |
| Bluetooth | a separate module on UART1 with the same messages | the same | Seen: connects to real headphones. Sound in them: [not yet](BLUETOOTH.md) |
| Internal storage | the same 8 GB size, other areas: [below](#storage-layout) | 8 GB or 512 MB | Read from a real one |
| Update file | `ECHOV300.IMG`; the updater checks a marker and a repeated header, not a signature | `HIFIECnn.IMG`, `MINIVnnn.IMG` | Read; a modified stock image installs: seen |
| USB rescue mode | `2207:262d`: player off, hold every button but Power while plugging in | similar | Entering it, reading and writing: seen |

## Before the first image

1. Done: read the ECHO's internal storage layout and compare it with `firmware/drivers/emmc_layout.h`.
2. Done: write through the rescue mode ([below](#writing-through-the-rescue-mode)), so that a bad image can be undone.
3. Done: the panel's start commands and the pins below are in the drivers for `BOARD=echo`.
4. Done: [the test program](#the-test-program) ran on a real ECHO. The start, the screen, the buttons, the way into the
   rescue mode and the way back to the player's own firmware all work.
5. Done once: [the full firmware](#the-full-firmware) ran on a real ECHO on 2026-12-31, version 2ea18a9, put into copy 1 with
   `rescue_write.py try` and read back the same. It started at the first attempt, and its owner says it works well. What is
   known since then is in [Seen on a real ECHO](#seen-on-a-real-echo).

## The full firmware

`make cfw-img BOARD=echo AP_MIN_FREE=512` makes `build/ECHO_OS.IMG` (5,242,884 bytes) from our own parts only. The name is
not `ECHOVnnn.IMG` on purpose: the player's own updater would write that into both copies.

**What keeps a bad start from being the end:**

- First of all it sets the marks that make the next reset end in the USB rescue mode, and starts the watchdog. A hang
  or a fault in the first minute leads there by itself. After a minute of running the marks are taken back.
- It never writes copy 2, the official firmware, and copy 1 only for an update: the storage driver refuses every other sector
  below the music (`BOARD_FW_LOCKED` in `firmware/drivers/board.h`).
- Volume - held at power-on is meant to lead to the rescue mode before the storage is touched. It works in software, but did not
  on a real ECHO with b809f60 (2026-12-31, not explained yet). Holding every button but Power while plugging in does. A storage
  that does not answer leads there too. Volume + held opens Recovery.
- The storage's layout is taken as known when the chip has exactly the ECHO's size, so two different firmware copies do
  not confuse it.

**Checked in software:** `tools/echo_os_test.py` runs the finished file on `tools/echo_full.py`, a player with both cores,
the timer, the storage, a card, the clock chip, the sound chips' buses, the DMA, a Bluetooth module and a computer on the
USB cable (`tools/echo_usb.py`). It takes a few minutes and runs for every release:

| Test | What must happen |
|---|---|
| music | FLAC at 44.1 kHz 16 bit, FLAC at 96 kHz 24 bit and WAV at 48 kHz, one after the other: every sample as in the file |
| fast_clock | FLAC at 192 kHz 24 bit: the switch to the fast clock and back, its self-test, a PLL that does not lock, a start that ended in the middle of a switch, a storage without room for the record |
| moving | a name too long for its row runs to its end and starts again, the row that the cursor leaves glows out, nothing moves with the screen off or with Settings > Display > Animations off |
| covers | the picture inside a song, the folder's, a damaged one: made while the music plays without a gap, in Now Playing and in the album grid, kept for the next start |
| fonts | every font from the list while music plays without a gap, broken font files, the chosen one after a restart |
| update ... | a new version from a file: [Updating from a file](#updating-from-a-file) |
| card_change | a card is put in, plays, is pulled out in the middle of the song, and put back |
| card_covers | a 256 GB exFAT card: a cover is made on it, the card is not taken for pulled out, nothing stands still, and after a USB session the cover is not made again |
| off_and_on | a setting is kept, the storage passes `fsck`, the library is not read again |
| connect_then_play | headphones are connected, then a song starts: the module is told so and understands it, also after a pause and after very quick presses |
| headphones | a stand-in Bluetooth module with two headphones: connect, change over, one goes and comes back, their buttons, a volume for each, all kept over a switch-off; every step of the sound test |
| settings, new_looks, every_look | the sleep timer, the volume's step and limit, gain and filter, Home's rows; looks from a card, good and broken ones |
| usb_disk | a stand-in computer finds the internal storage and the card as two disks, reads them, changes a setting, adds a song and ejects; nothing outside the disks can be read or written; a charger that never answers; a start with the cable in |
| volume | pressed and held while a song plays: both sound chips follow, and no code is loaded for it |
| games, cable, bluetooth | each game starts and ends; a cable and a Bluetooth module that never answers do not stop the music |
| keys_at_start | the rescue mode, Recovery, and off again when Power is let go at once |
| hang, crash, dead_storage | the rescue mode |

All the time, a run also stops when a pin is driven that is an input on the ECHO, anything is written below the music, the
watchdog is not fed, a card's or the storage's registers are used while their clock is off, or a sound block is written to
while it is played.

## Seen on a real ECHO

One player, 2026-12-31, from its log (`ECHOLOG.TXT`) and its owner. Version facdd71 unless noted.

| What | Result |
|---|---|
| FLAC, 96 kHz 24 bit | plays without a gap, with about a quarter of the processor; a jump inside a song takes 33 ms |
| Storage | no error, nothing stuck |
| Battery | 4194 to 4160 mV in 7.5 minutes of music with the screen off. Too short to say how long it lasts |
| USB disk | failed in 2ea18a9 ([why](#usb-a-device-never-a-host)); works in facdd71: Windows shows the internal storage and the card |
| Card, 256 GB, exFAT | plays, but was taken for pulled out three times while it was in, each time around the making of a cover: the music stopped, and the card came back 2 s later. In b809f60 a cover was made while a song played: not pulled out, longest pause 0.18 s (one session of 100 s) |
| New cover folder on that card | the player stood still for 1.3 s |
| Covers after a USB session | made again although they were there |
| Bluetooth | connects; **no sound in the headphones**, also in b809f60. 0.1.53 starts songs as FiiO's firmware does: still silent, also at full volume ([more](BLUETOOTH.md)) |
| Screen on again after 80 s in the dark | one underrun, a short dropout (0.1.53) |
| Volume + | noticed 90 ms after the press. In b809f60: 30 ms |

Repairs for the card, the folder, the covers and Volume + are in b809f60, which runs on the player. In its first log, 105 s long with a
minute of music and one new cover, the card stayed in, nothing stood still for longer than 0.2 s, and Volume + is quick. That is too
short to call the first three confirmed.


- **The card.** Every 2 s the card is asked whether it is still there. That was done with the bus clock of the card's
  controller switched off, so the question never went out, and what was read back was left over from something else. This is in
  GILB as well.
- **The folder.** A new folder is cleared first, on this card 128 KB. That went backwards, one sector at a time; forwards the
  storage queue joins them.
- **Covers.** After a USB session the cover was looked for before the card was back. Now it is looked for once more before one
  is made.
- **Volume +.** The key with the lowest voltage may act at once, the others wait 60 ms, as the voltage passes them on its way
  down. On the Echo Mini that key is Volume -, on the ECHO Volume +.

Not looked at one by one yet: headphones in and out, the USB DAC, games, how long the battery lasts, more than one player.

**What the software test cannot show:** whether it is fast enough (arithmetic takes no time there; [Clocks](#clocks) has what was
measured on Echo Minis), how it sounds, a real card's and a
real Bluetooth module's timing, a real computer's USB timing, the USB DAC, and how long the battery lasts.

**The first start on a player** (its owner has to say yes first): `python tools/rescue_write.py try ECHO_OS.IMG report.txt`,
as with the test program below. It changes 8,833 sectors of copy 1 and nothing else. Then:

1. Unplug, press reset, hold Power until Home appears. Black for ten seconds: plug it into the computer, it should be in the
   rescue mode.
2. The buttons in a list, then music from the internal storage: a 16 bit FLAC, then one with 24 bit and 96 kHz or more.
3. A card in and out, headphones in and out, a cable in and out, volume, screen off and on.
4. Off and on again. Then `GILB/`, `GILB.TXT` and `ECHOLOG.TXT` on the internal storage: the log says what happened.

## The test program

`make probe BOARD=echo` makes `build/probe/ECHO_TEST.IMG` from `firmware/probe`. It draws and it reads buttons and pins.
No storage, sound, USB or Bluetooth driver is in it. It answers what the stock firmware's code could not:

| Page | Shows |
|---|---|
| 1 | the last six button presses with their readings, the battery, the pins of the card slot, the sockets and the charger. A `*` marks a pin that has changed since the start |
| 2 | red, green, blue, white, a grey ramp, and a white line that must be visible on all four edges |
| 3 | registers of the chip as its boot ROM leaves them |

Hold Menu for the next page, hold Return to go back to the rescue mode. What it showed on a real ECHO is in the tables
below.

**The way back** does not need any of that to work. Before it touches a pin, the program sets the marks that make the
next reset end in the rescue mode, and starts the watchdog: if it hangs, it restarts there by itself. Without a button
for some minutes it goes there too. Holding the five buttons while plugging in USB should work whatever is installed,
because the boot ROM looks at them before any firmware runs.

**Checked in software:** `tools/probe_test.py` runs the finished file in `tools/echo_emu.py`, an ECHO as far as this program
needs one. It fails when the program drives a pin that is an input on the ECHO, gives any pin a level the stock
firmware does not, sends the panel other commands, draws outside the picture, or does not find its way back. It runs for
every release. It needs `pip install unicorn`.

**On a player** (its owner has to say yes first). In the rescue mode, on Windows:

    python tools/rescue_write.py try ECHO_TEST.IMG report.txt     into copy 1; copy 2 keeps the player's firmware
    python tools/rescue_write.py back report2.txt                 copy 1 as it was, taken from copy 2

`try` refuses when the player's own firmware is not whole in copy 2. Both commands write copy 1's header last: stopped half
way, copy 1 has none and the player should start from copy 2. The tests stop them at every single write. Both were done on
a real ECHO.

What starting an image needs, for making the full one:

- The table at `0x208`: row 0 {the code's place in the file, `0x03050000`, its size, the data's place}, row 1
  {`0x03004000`, the data's size, where the zeros start, how many}. The entry is the data's first two words. A place in the
  file is the address - `0x03050000` + `0x200`.
- The boot ROM starts the copy with the newer date in its header (seen). How it compares year, month and day is not known, so
  our files have the last day of the year, newer in every way than the stock firmware.
- The rescue mode refuses "read memory" (command `0x17`), so a program cannot be run from memory over USB.

## Storage layout

Read from a real ECHO on stock 3.0.0 through the rescue mode, with `tools/rescue_read.py`, which can only read.
Sectors of 512 bytes; the chip's loader counts from storage sector `0x2000`.

| Loader sector | Storage sector | What |
|---|---|---|
| not readable | `0x40` ... | the boot ROM's own blocks |
| `0x00000` | `0x02000` | firmware copy 1: 75,360 sectors, then a copy of its header |
| `0x0A000` | `0x0C000` | with our firmware in copy 1, an update is put together here first ([below](#updating-from-a-file)) |
| `0x12800` | `0x14800` | up to `0x14000`: remains of older images; unused |
| `0x14000` | `0x16000` | firmware copy 2, the same header |
| `0x28000` | `0x2A000` | `SAVE`: the player's settings, and small tables up to `0x28C00` |
| `0x28C00` | `0x2AC00` | the stock firmware's media library, up to `0x7C840` |
| `0x8C000` | `0x8E000` | the music storage: partition table, one partition from sector 64 of 14,688,192 sectors |
| `0x8C03F` | `0x8E03F` | its sector 63, in no partition: our record of the fast clock ([Clocks](#clocks)) |

- The firmware area is `0x28000` sectors (80 MiB), so an image can have up to `0x14000` (40 MiB). The Echo Mini has 68 MiB.
- The music storage's size over USB, 14,688,256 sectors, ends exactly at the chip's end (15,269,888).
- `emmc_layout()` finds all of this without a change; `firmware/drivers/tests/test_emmc_layout.c` has these numbers.
- Firmware copy 1 was byte for byte the image installed by the normal update, so that is how an update is stored.
- Copy 1 and copy 2 were identical. The stock updater finishes copy 1 before it touches copy 2.
- GILB's boot log writes to loader sector `0x10EA4`, free on the Echo Mini and inside the firmware here. It is
  switched off for the ECHO (`firmware/services/bootcrumb.c`).

To read your own player: `python tools/rescue_read.py report.txt backup.bin`, on Windows with the WinUSB driver
for USB `2207:262D` (Zadig). The backup is for restoring that player; it holds FiiO's firmware, so do not publish it.

## Updating from a file

`ECHO_OS.IMG` on the music storage or the card is looked for at the start, when a USB disk session ends, and from Settings >
System > Firmware update (`firmware/services/echo_update.c`):

1. The whole file is read: its marks, its length, the header's copy, the checksum. Copy 2 has to have the marks of a firmware too,
   and without a cable the battery at least 3.6 V. Nothing has been written yet.
2. It is copied behind copy 1, to loader sector `0xA000`, every block read back, up to three tries each. The header stays out, so
   nothing takes this for a firmware. From here on neither the file system nor the card matters.
3. Copy 1's header is cleared, the rest is copied from there and read back, the checksum compared, and the header written last.
4. On the cable the player restarts: the reset of the rescue mode without its marks. On battery it switches off, because a reset
   lets go of the power hold.
5. The new version finds itself in the file and deletes it.

The code is a part loaded on demand like the others, but everything it uses while copy 1 is written is in memory already.

**Checked in software** (`update`, `update_card`, `update_damaged`, `update_refused`, `update_stuck`, `update_usb` in
`tools/echo_os_test.py`): after no single write is there a copy 1 that has a header and is not whole, whichever moment the power
fails; no sector but copy 1's half is written; lost writes are repeated; damaged, cut off and other players' files change nothing.

**Not seen on a player yet:** the update itself, a normal start after such a reset, and the boot ROM taking copy 2 when copy 1 has no
header.

## Writing through the rescue mode

`tools/rescue_write.py` was tried on a real ECHO. It wrote 1 and 32 sectors to an unused place (loader sector
`0x13F00`), read them back and put the old content back. Then it wrote firmware copy 2 over itself, 75,361 sectors,
and read it back the same. Copy 1, the settings and the sectors around both had not changed. It took 52 seconds.

What this does not show yet: a player with broken firmware coming back to life. The boot ROM's loader does not
depend on the firmware, so it should.

    python tools/rescue_write.py check ECHOV300.IMG report.txt      the test above, with the installed file
    python tools/rescue_write.py restore ECHOV300.IMG report.txt    writes both copies, asks first
    python tools/rescue_write.py try | back                         our firmware or the test program: see above

The tool accepts only a stock-type ECHO image whose header, marker and checksum are right, and our own two files, and it
cannot write outside the firmware area.

## Pins

From the stock 3.0.0 code; module and address of each are in the
[OS notes](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md#pins). How our code differs by board:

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

Seen on a real ECHO with the test program:

| Pin | Reads |
|---|---|
| GPIO0.11, card | 0 with a card, 1 without. Only with bit 3 of `0x50010014` at 0, as the stock firmware sets it; with the Echo Mini's 1 there it is always 0 |
| GPIO0.13, headphones | 1 with a plug |
| GPIO2.8 | 1 with nothing in the second socket. With a plug: not tried. The stock code treats high as "a plug", `board_jack()` low |
| GPIO2.3, "charged" | 1, without a cable and with one, the battery at 4.19 V. Not seen at 0 yet, so 100 % is shown only from 4.05 V up |
| GPIO0.12, 1.11, 2.9 | 0, 1, 0 |

**Panel**: reset high 50 ms, low 150 ms, high 30 ms, then one fixed list of 24 commands and `36 68`. The stock code
does not ask the panel for an ID. The row window starts at 49. With `68` our picture is upside down, because the stock firmware
draws its rows from the bottom up; ours needs `36 28`.

## Clocks

Both cores run at 96 MHz. That is enough for most music, not for all of it. By the instructions each format needs and 2.6 clock
cycles each, as measured on Echo Minis with the same chip, the decoders' core is busy for this much of its time:

| Format | at 96 MHz | at 448 MHz |
|---|---|---|
| FLAC, 44.1 kHz 16 bit | 16 % | 4 % |
| FLAC, 96 kHz 24 bit | 42 % | 9 % |
| FLAC, 192 kHz 24 bit | 85 % | 18 % |
| MP3, 320 kbit/s | 79 % | 17 % |
| HE-AAC v2 | 150 %: not possible | 32 % |
| APE, "extra high" | 285 %: not possible | 61 % |

So a song that would need more than 60 %, the equalizer included, gets the fast clock: 224 MHz and 448 MHz
(`firmware/services/cpuclk.c`). By its code FiiO's own firmware plays FLAC on the ECHO with even more, 480 MHz for the decoders'
core, with the same memory settings and without a change of voltage ([OS notes](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md#clocks)).

At the first switch after a start both cores measure their clock and test their arithmetic, memory and code before the song
goes on. When something is wrong, the player goes back to 96 MHz, plays on, and does not try again with this build. That it was
trying is written down before the switch, so a player that hangs in it starts without the fast clock the next time.

On the Echo Mini that record lies in the firmware area. On the ECHO it is in sector 63 of the music storage, between the partition
table and the first partition. Before every write the player looks at the partition table again. It writes only if no
partition starts before sector 64 and the sector is empty or already its own. Without the record there is no fast clock.
A storage formatted without a partition table, or with GPT, has no room for it.

## Buttons

From left to right, readings of ADC channel 1 on a real ECHO; 1023 with none pressed, and on channel 2 always:

| Power | Volume + | Volume - | Play | Menu | Return |
|---|---|---|---|---|---|
| GPIO2.5 | 0 | 121 | 242 | 365 | 488 |

On the Echo Mini the lowest range is Volume -. `firmware/services/input.c` has both.

## Ideas from the stock firmware

- Done: **gain** (the sound chips' register `0x080000`: `0x10` low, `0x31` high) and the **digital filter** (register
  `0x090000`, five values), Settings > Playback. The stock menu writes the same values the same way, while music plays too.
- **A second volume table**, chosen by GPIO2.8.
- **Safe development**: `board_reboot_rockusb()` restarts a player into the rescue mode from software. A test image should
  offer it on a button and fall back to it when it does not get through its start.
- **Files over Bluetooth** look impossible: the module has no message for them and none for being visible to a phone.

## USB: a device, never a host

Two settings can make the chip's USB block a host, which waits for a gadget: bit 29 of `GUSBCFG` (`0x6008000C`), and bit 9 of
`UOC_CON1` (`0x500100B4`) with bit 10 clear. The second one is outside the USB block, so resetting the block does not
clear it. In 2ea18a9 the player was left like that, and a computer did **not see it at all**: Windows listed nothing, not
even a failed attempt. The repair in facdd71 confirmed the cause: the same player now shows up on the same computer.

A start without a cable makes the block a host for a moment, to wake the part that notices a cable (`usb_probe_rknanoc.c`).
On the ECHO the step that ended this was left out together with the supply pins it also moves. Now every start ends it, and
every USB session (`core_init()` in `usb_msc_rknanoc.c`) sets both back first.

## How the screen size works

`BOARD=echo` sets `PANEL_ECHO`, which changes `DISPLAY_W`, `DISPLAY_H` and `PANEL_ROW_OFFSET` in
`firmware/drivers/display.h`. Drawing code takes its places from those. The built-in layouts for this screen are in
`firmware/ui/layout_text_echo.inc`; [LAYOUTS.md](LAYOUTS.md) explains the format, with the Echo Mini's numbers.

Check after a change to shared code: the Echo Mini simulator (`make sim BOARD=8g`) must still draw the same screens.

## Releases

`.github/workflows/release.yml` runs on every push to `main`: the tests, a build for the player's chip, and the
Windows and Linux simulators, each started and played with before anything is published. The version is
`0.1.<number of commits>`, also shown in Settings > System > About. If a test fails, no release appears.

**The firmware file for the player**, `ECHO_OS.IMG`, is in every release, alone and in `*-player.zip` with the install tools and
[INSTALL.md](INSTALL.md). It is the very file that passed `tools/echo_os_test.py`, not a second build, and has no file of FiiO's
in it. The Windows check also runs the install tools. `release/PLAYER_IMAGE` is its part of the release notes: keep the known
faults in it up to date.

To build the same packages by hand: `sh tools/make_release.sh 0.1.0 dist DIR` (`DIR`: SDL's mingw folder, see
`sim/Makefile`).

## The chip's memory

Code that stays loaded has 162,048 bytes. Free (arm-none-eabi-gcc 13.2.1): 640 bytes in the Echo Mini's build for 8 GB, 688
in the ECHO's. The release build stops below 512, so new features belong in overlays, loaded only
while they are used ([MEMORY_MAP.md](MEMORY_MAP.md)). `make` prints the numbers.

## Host tests

`sh tools/check.sh` runs them all side by side in about a minute. It needs `lame`, `flac`, `ffmpeg`, `vorbis-tools`,
`opus-tools`, `mtools`, `dosfstools` and `libsdl2-dev`. Eight checks no longer match GILB's own drawing code and fail
the same way in GILB at the imported commit: two in `test_display_list`, four in `test_font_ppm`, one in `test_text`
and one in `tools/test_fs_write.py` (the text in a screenshot). `check.sh` allows these eight and no others;
`make host-tests` stops at the first.
