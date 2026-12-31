# Bluetooth on the ECHO

The sound goes to a separate Bluetooth module inside the player. The firmware talks to it with short text messages
(`firmware/services/bt_proto.h`). Settings > Bluetooth, or Home > Bluetooth, has everything about it.

> **Currently broken on a real ECHO:** headphones connect, but there is no sound in them. The rest of this page is how it is
> meant to work.

**What is known** (a real ECHO with real headphones, 2026-12-31, from its log and its owner):

- Up to facdd71 "unmute" and "resumed" were sent in the same moment when a song started, and the module answered neither. It
  answers every other message with `CKKK` after about 110 ms.
- Since b809f60 messages go out one at a time, 150 ms apart and in the order of FiiO's firmware, and "unmute" is repeated until
  it is answered (`tx_step()` in `firmware/drivers/bt_jieli.c`). The module now answers both. **Still nothing is heard**, also
  with the volume turned up by some 30 dB.
- So the sound itself does not get there. The two pins that send it to the module instead of the socket, GPIO2.1 = 1 and
  GPIO2.14 = 0, are the ones FiiO's firmware uses. The sound chips are set up as for the socket, in both firmwares.
- Compared once more with FiiO's firmware, a song started differently in two ways. FiiO's says "resumed" only after a pause,
  ours said it before the first song too. FiiO's says "unmute" again once the sound runs, ours said it once, before that.
  Since 0.1.53 ours does both as FiiO's does. **It did not help**: still silent, also at full volume.
- The same headphones play music with FiiO's firmware on the same player, so the hardware is fine.
- Steps 1 and 2 of the sound test gave no music. Step 2 gave a hiss, so the module does send something. Steps 3 to 7 have not
  been tried yet.
- FiiO's firmware compared with ours once more, part by part: every message and its length, the serial port, how the module is
  switched on, every pin, every register of the sound chips. All the same for a playing song. Two differences are left, and
  that either is the reason is a guess:
  - When the headphones send the key message `CC` during a song, FiiO's Bluetooth screen answers `CH00` and "unmute", ours
    only "unmute" (step 3).
  - FiiO's Bluetooth screen pauses the song when it opens and starts it again once the headphones are connected, so the sound
    chips start after the module. Ours can have either order (step 4).

## Sound test

Settings > Bluetooth > Sound test, shown while headphones are connected. Start a song first. The test tries one way after
another to get the music into the headphones. Volume + or - goes on to the next, or wait 7 seconds; PLAY says that you hear
it. The screen then shows the number of the step, and it is in `ECHOLOG.TXT` too.

| Step | What it tries |
|---|---|
| 1 | "unmute" once more |
| 2 | "paused", "resumed", "unmute" |
| 3 | the message `CH00`, which FiiO's Bluetooth screen sends, then "unmute" |
| 4 | the module switched off and on and connected again while the song plays |
| 5, 6 | the two pins at 0 and 0, then at 0 and 1 |
| 7 | the pins at 1 and 0 again, now switched while the song plays |

What the step that helped has set stays until the headphones are connected again.

New headphones start at -20 dB.

It is tested with a stand-in module that behaves like this (`Bluetooth` in `tools/echo_full.py`, tests `connect_then_play`,
`sound_test` and `headphones` in `tools/echo_os_test.py`).

## What it does

| Row | What it is |
|---|---|
| Bluetooth | on or off. On: the last headphones are connected, or with none remembered a search starts |
| your headphones | up to four, the last used first. PLAY connects, disconnects, or changes over from the others |
| found ones | PLAY connects and remembers them; a fifth pair takes the place of the oldest |
| Scan for devices | a new search |
| Volume | Player, or fixed at -6 or 0 dB: the headphones then get the full signal and set the volume themselves |
| If they disconnect | Pause (and play on when they are back), or Play on |
| Their buttons | On, or Off for headphones that press them by themselves |
| Sound test | see above |
| Disconnect, Forget | Forget names the headphones it means |

- Each pair keeps its own volume. The headphone socket has another one. New headphones start at -20 dB, as they
  have an amplifier of their own.
- When headphones go out of reach they are tried again after 2 s, then less and less often.
- Buttons can get the action **Bluetooth on / off** (Settings > Buttons).
- With Bluetooth on and nothing connected or playing for 5 minutes the module is switched off, and on again when you play.

## Their buttons

Play, pause, next and previous. Four presses of next and previous within 2 s each do more, and end on the song you
started on:

| Presses | Does |
|---|---|
| next, previous, next, previous | the next play mode |
| next, next, previous, previous | 3 dB louder |
| next, previous, previous, next | 3 dB quieter |

## In GILB.TXT

`bt=on|off`, `bt_mac=` and `bt_name=` the headphones used last, `bt_volume=` their volume, `bt_fixed=-6|0`, and for each
pair used before a line `bt_more=<address> <dB> <name>` (1 instead of the dB: none yet). `show=` holds the two choices above
with other settings of the ECHO.

## What the module cannot do

It only sends: no phone can play to the ECHO, and no files can come over Bluetooth. It does not say which codec it uses or how
full the headphones' battery is.
