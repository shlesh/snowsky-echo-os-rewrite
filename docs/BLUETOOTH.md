# Bluetooth on the ECHO

The sound goes to a separate Bluetooth module inside the player. The firmware talks to it with short text messages
(`firmware/services/bt_proto.h`). Settings > Bluetooth, or Home > Bluetooth, has everything about it.

**Works on a real ECHO since b809f60 (2026-12-31):** its owner hears music in their headphones.

In the version before, the headphones connected but stayed silent. The player's log shows that the module answers every message with `CKKK` after about 110 ms, except when a song started: then "unmute" and
"resumed" were sent in the same moment, and neither was answered. So the module most likely missed both and stayed muted.
FiiO's firmware leaves 100 ms between the two. Now messages go out one at a time, 150 ms apart, in FiiO's order, and "unmute"
is repeated until it is answered (`tx_step()` in `firmware/drivers/bt_jieli.c`). The volume was also very low, -42 dB; new
headphones now start at -20 dB. Which of these changes was the one that mattered was not tried out one by one.

Not tried on a player yet: two pairs, going out of reach and coming back, the headphones' buttons.

It is tested with a stand-in module that behaves like this (`Bluetooth` in `tools/echo_full.py`, tests `connect_then_play` and
`headphones` in `tools/echo_os_test.py`).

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
