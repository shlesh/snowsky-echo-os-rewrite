# Unfinished: the full firmware as a file for the ECHO

Not merged into main. **Do not write `build/ECHO_OS.IMG` to a player yet**: it has never been started anywhere, not even
in software, and the first two points under "Before a player" are not done.

    make -j4 cfw-img BOARD=echo REVERSE_LISTS=1 AP_MIN_FREE=512      gives build/ECHO_OS.IMG

## What works

- The full firmware links for the ECHO: 160,276 of 162,048 bytes of code, 177,500 of 180,160 bytes of memory, and every
  overlay fits. The bigger screen needed smaller drawing bands: 10 rows instead of 16 (`DISPLAY_BAND_ROWS` in
  `firmware/drivers/display.h`, ECHO only). The games are in (`PROGRAMS=1` for the ECHO, `firmware/ap.mk`).
- `tools/echo_img.py` packs it from our own parts only, 5,242,884 bytes. `tools/probe_img.py` uses the same function, and
  the test program comes out the same byte for byte as before.
- Checked on the finished file: its checksum, the header's copy, the size by the updater's rule, the entry, and the sums
  of all 25 modules.
- `sh tools/check.sh` passes with these changes (they include the 10-row bands in the simulator). The Echo Mini build
  (`BOARD=8g`) differs from the one before in 4 bytes: the link's own stamp.

## What does not work yet

- Nobody has started this file. `tools/echo_emu.py` runs the test program but not the full firmware.
- `tools/rescue_write.py` refuses this file, and should until the points below are done.
- `docs/ECHO.md` still says that `BOARD=echo` builds only the simulator and the test program, and that the full firmware was
  not linked yet. The build is not in the release checks.

## Before a player, in this order

1. **Keep it from writing the firmware area.** `ap_ui_loop()` calls `fw_update_repair()` at every start: when copy 2 looks
   damaged it writes copy 1 over it. Our storage driver has never run on an ECHO, so one wrong read there could replace
   the official firmware in copy 2, which is the way back. The update offered after a USB disk session, in Settings and in
   Recovery writes both copies too. Simplest: `emmc_fw_write()` refuses everything for `BOARD_ECHO`, and the repair and the
   update search are left out for it, behind one switch in `board.h` to turn round later.
2. **The header's date.** It is the day of the build. The boot ROM starts the copy with the newer date, and how it
   compares is not known: as a number, January 2027 is less than December 2026, and then the player would start copy 2.
   Use the last day of the year, as `tools/probe_img.py` does.
3. **Start it in software.** `tools/echo_emu.py` needs, beyond what the test program uses: SysTick with its interrupt (all
   waiting and the keys hang on it, 100 a second), the storage controller at `0x60030000` (polled, data through its FIFO,
   an eMMC of 15,269,888 sectors with the layout in `docs/ECHO.md`), an empty card slot at `0x60020000`, I2C, the USB
   block's cable bits, and the DMA and VOP or a refusal that makes the screen fall back to plain writes. Then: Home on
   the screen, no pin rule broken, nothing written below the music storage (storage sector `0x8E000`).
4. The watchdog starts late, just before the music resumes (`ap_ui.c`). A hang before that needs the five buttons and USB.
   For a first try it should start earlier, with the rescue marks set as the test program does.
5. A command in `tools/rescue_write.py` for it: copy 1 only, by the name `SNOWSKY ECHO OS` in the header, header last, and
   `back` for this size as well (it knows only the test program's 257 sectors).
6. The results of the test program on the real player: screen, buttons, GPIO2.8, the pins of the sockets.
7. The owner's yes for this file. The yes so far was for the test program only.

Never name the file `ECHOVnnn.IMG` before it has run: the player's own updater writes both copies.
