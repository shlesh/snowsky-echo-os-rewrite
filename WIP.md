# Unfinished: hardware support and a first test image for the ECHO

Not merged into main. **Do not install anything built from this branch**: nothing here has run on a player.

Done:
- `BOARD=echo` in the drivers: the two swapped pins by their job (`PIN2_SOUND`, `PIN2_SUPPLY` in `board.h`), power hold
  and switch-off, the sound path, the USB supply, the storage layout, the update file names, the panel's start commands.
  Both Echo Mini builds came out byte for byte as before (checked before the `PANEL_PIO_ONLY` switch: check again).
- `firmware/probe`: a program that only draws and reads buttons and pins. No storage, sound, USB or Bluetooth driver is
  linked. It sets the marks for the USB rescue mode and starts the watchdog before it touches a pin.
- `tools/probe_img.py` packs it, `tools/echo_emu.py` is an ECHO in software, `tools/probe_test.py` runs the image in it.

Still to do:
1. `probe_test.py` stops at "the light comes on before the picture". That is the check, not the program: the made-up clock
   stands still while the screen is drawn, so both have the same time. Compare the order instead. Then the other scenarios.
2. Look at the test's pictures. Run it in the release workflow's chip job (`pip install unicorn`).
3. `tools/rescue_write.py`: a command that writes the test image to copy 1 only and one that puts the old copy 1 back.
4. Ask the player's owner before writing it. Copy 2 keeps the official firmware.

Learned, for docs/ECHO.md:
- The start table of the stock image: row 0 {code's place in the file, 0x03050000, size, the data's place}, row 1
  {0x03004000, data size, start of zeros, their size}; the entry is the data's first two words. A place in the file is
  the address - 0x03050000 + 0x200.
- The boot ROM starts the copy with the newer date in its header (known from the Echo Mini).
- The rescue mode refuses "read memory" (command 0x17), so a program cannot be run from memory over USB.
