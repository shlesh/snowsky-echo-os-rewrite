# Where the work stands

Paused on 2026-12-31. Read this first when you go on.

- `main` is what people see and get. **Every push to it runs all tests and publishes a public release**, unless the newest
  commit's message has `[skip ci]` in it. Work happens on `echo-firmware`.
- Newest version: **0.1.53** (`b148dae`), installed on the owner's player in copy 1; FiiO's V3.0.0 is in copy 2. Later commits
  changed notes and scripts only, not the firmware.
- What works on the real player: [README](../README.md#what-works-and-what-does-not), in detail
  [ECHO.md](ECHO.md#seen-on-a-real-echo). What is planned: [ROADMAP.md](ROADMAP.md).

## 1. Bluetooth is silent

What is known is in [BLUETOOTH.md](BLUETOOTH.md). In short: the headphones connect, the module answers every message, no music at
any volume. The same headphones play with FiiO's firmware on the same player, so the fault is ours.

**Next: steps 3 to 7 of the sound test**, on the installed 0.1.53. Both tries so far ended at step 2, with PLAY pressed on a hiss.
Headphones connected but out of the ears, a song playing, volume at about half, Settings > Bluetooth > Sound test. Skip 1 and
2 with a volume button, give 3 to 7 their full 7 seconds, press PLAY only for real music. The result is on the screen and in
`ECHOLOG.TXT`.

| If | then |
|---|---|
| step 3 plays | answer `CC` with `CH00` and "unmute" (`firmware/drivers/bt_jieli.c`), and send `CH00` once after connecting |
| step 4 plays | the order matters: switch the module on when the sound chips are up, or start the song again after connecting |
| step 5, 6 or 7 plays | the pins (`route()` in `bt_jieli.c` and the end of the start in `dac_cs43131.c`) |
| none plays | the next version, below |

**The next version, if none plays:**

1. Read the pins back while a song goes to the headphones and log them: the inputs `0x40160050`, `0x40170050`, `0x50030050`, not what
   was written; above all GPIO2.1, 2.14, 2.2, 1.4, 2.0, 0.14 and 2.7. Log `0x500100C4` too: its bit 0 takes GPIO2.14 away for JTAG.
2. Read back the sound chips' registers in the same moment.
3. Do both things FiiO's firmware does and ours does not: `CH00` after `CC`, and pause and start the song around connecting.
4. After that: FiiO's V3.0.0 itself in the software player (`tools/echo_full.py`) with the stand-in module, and compare what it
   does step by step. Reading it has not shown the reason; running it might.

**Compared and the same** (no need to do it again): every message, its length and who sends it; the serial port; the module's
switching on; level, direction, function and pull of every pin that FiiO's code touches while a song plays; the values in the sound
chips. The scripts are in [`tools/fiio`](../tools/fiio/README.md). Not compared: the I2S settings (FiiO `0x3056084`, ours
`dac_cs43131.c`). They are the same for the socket, which works.

Also seen once: the module sent `CCOK` 1.7 s after connecting. Our code took it for the key `CC`.

## 2. Things to confirm on a player

- **Updating by copying the file.** Made in 0.1.52, never used on a real player. The next version is the first chance: copy
  `ECHO_OS.IMG` onto the player, eject, let it restart. If the screen stays black for 10 s: reset button, then hold Power.
- **The card** taken for pulled out, and the short freezes around covers: repaired in `b809f60`, good in one short session.
  Needs an evening of normal use with a log.
- The list of things not tried in the README.

## 3. Smaller faults

- **Volume - and Power** do not reach the rescue mode. Every log starts with `keys: at power-on the ladder read 1023..1023`:
  no button seen at 0.04 s. `boot_key_sample()` in `firmware/startup/ap_ui.c` gives up after 50 ms, probably too early (a guess).
- **One underrun** when the screen goes on again after a while in the dark (249.3 s in that log, 80 s after it went off).
- **The interface**: button hints and more animation are still to come.

## Working on it

```sh
make -j4 cfw-img BOARD=echo AP_MIN_FREE=512 VERSION=0.1.99      # build/ECHO_OS.IMG
sh tools/check.sh                                                # every test but the player in software
python3 tools/echo_os_test.py build/ECHO_OS.IMG --elf build/cfw/rechord_ap.elf   # 29 tests on that player
```

- The always-loaded code has 516 bytes left of the 512 that must stay free. New things go into overlays; the Bluetooth page's
  has about 3.5 KB left.
- Change the Echo Mini builds as little as possible: `make cfw-ap BOARD=8g` and `BOARD=512m` with `REVERSE_LISTS=1 AP_MIN_FREE=512`
  must still link.
- Player logs hold song names and headphone addresses. They never go into this repository, nor does anything made by FiiO.
- "Works" is only written down for what a person saw on a player.
