# Buttons and shortcuts

Every button and combination in GILB, on both looks (Modern and Retro). The Echo Mini has six
buttons: **POWER**, **VOL+**, **VOL-**, **PLAY**, **BACK** and **MENU**. Each button means the same
thing everywhere; a screen adds to it, never changes it.

A **tap** is a short press, a **hold** is about half a second or longer, and **twice** / **3 times**
are quick taps in a row.

## Which way the volume buttons go

Two build settings give the volume buttons their defaults. Release notes say which a build uses.

| Build | In lists and menus | Volume (and anything that goes up or down) |
|---|---|---|
| Stock direction (`REVERSE_LISTS=0`) | VOL+ moves up | VOL+ raises it |
| `REVERSE_LISTS=1` (8 GB releases) | **VOL- moves up** | VOL+ raises it |
| `REVERSE_LISTS=1 SWAP_VOLUME=1` (512 MB beta 2) | **VOL- moves up** | **VOL- raises it** |

"Goes up or down" means the volume, sliders, the Custom EQ's bands, seeking and the brightness
shortcut. The tables below say **VOL up** / **VOL down** for "the button that raises" / "the one that
lowers", and **list up** / **list down** for moving in lists. The power-on buttons are the same in every
build. (Code: `firmware/ui/nav.h`, `KEY_LIST_UP` and `KEY_VOL_UP`.)

## Changing what the buttons do

**Settings > Buttons** changes all of this on the player:

- **While playing**: the action for a press and for a hold of VOL+, VOL-, PLAY, MENU and BACK (the ECHO's RETURN), and
  for PLAY pressed twice and 3 times. VOL+, VOL- and PLAY also work with the screen off, for the actions you can hear and
  Favourite.
- **In menus**: MENU pressed and held, BACK held, PLAY held.
- **Up in lists**, **Volume up**: which volume button does it.
- **Hold time**: 0.3, 0.5 or 0.7 s. **Scroll speed**: half, normal or double.
- **Reset the buttons**.

The actions: Nothing, Louder, Quieter, Next track, Previous track, Play / pause, Now Playing / library, Options, Home,
Back, Cover / lyrics, Favourite, Play mode, Next theme, Screen off, Lock keys, and on the ECHO Sleep timer (each press:
15, 30, 60, 90 minutes, off) and Bluetooth on / off.

Some things cannot be changed, so that no setting can lock you out: POWER, BACK's press and PLAY's press in menus, and
the shortcut bar. If nothing on Now Playing leaves it, BACK's press does. When a volume button's press is the volume and
its hold is something else, the hold takes the press's step back. Twice, then hold, still seeks.

What each comes with:

| While playing | SNOWSKY ECHO | Echo Mini |
|---|---|---|
| VOL+ press / hold | Louder / Previous track | Louder / Louder |
| VOL- press / hold | Quieter / Next track | Quieter / Quieter |
| PLAY press / hold | Play / Cover, lyrics | Play / Next track |
| PLAY twice / 3 times | Next / Previous track | Next / Previous track |
| MENU press / hold | Options / Favourite | Library / Options |
| BACK press / hold | Back / Home | Cover, lyrics / Home |

| In menus | SNOWSKY ECHO | Echo Mini |
|---|---|---|
| MENU press / hold | Options / Home | Now Playing / Options |
| BACK hold | Now Playing | Home |
| PLAY hold | what the list does | what the list does |

In `GILB.TXT` this is one line, `buttons=`, written when something is not the default: a letter for each place in the
order above (`BTN_*` in `firmware/services/config.h`), `a` for Nothing, `b` for Louder and so on, `z` for what the list
does; then `a`, `b` or `c` for the hold time and the scroll speed.

On the ECHO, Options lists first what one changes while listening: Favourite, Play mode, the Queue, Sleep timer and Next
theme; then Add to playlist, Go to folder, Track info and Lock keys. Play mode, Sleep timer and Next theme change with every
press and the list stays open.

**The tables below are the Echo Mini's.**

## Everywhere

| Button | What it does |
|---|---|
| POWER tap | Screen off / on |
| POWER hold 1 s | Power menu |
| POWER hold 2 s | Power off |
| BACK | Back one level |
| BACK hold | Home |
| MENU | Switch between Now Playing and the library |
| MENU hold | Options for the current screen |
| PLAY hold (on a menu or Settings) | Go to Now Playing |
| VOL+ held, then VOL- | The shortcut bar (below) |

## Lists (Folders, the Library, Settings)

| Button | What it does |
|---|---|
| list up / list down | Move; hold to scroll faster |
| PLAY | Open, or play the song |
| PLAY hold on an album, artist, All songs or Favourites | Play it all without opening it |

## Now Playing

| Button | What it does |
|---|---|
| PLAY | Pause / play |
| PLAY twice | Next song |
| PLAY 3 times | Previous song |
| PLAY hold | Next song |
| VOL up / VOL down | Volume (a bar shows the level) |
| VOL up twice, then hold | Seek forward; let go to jump there |
| VOL down twice, then hold | Seek back |
| BACK | Next view: cover → lyrics → up next → visualiser → cover |
| MENU | Back to the list you played from |

## With the screen off

The music keeps playing, and these still work without looking:

| Button | What it does |
|---|---|
| PLAY (tap, twice, 3 times, hold) | As on Now Playing |
| VOL up / VOL down | Volume |
| VOL twice, then hold | Seek |
| POWER, BACK or MENU | Wake the screen |

## The shortcut bar

Hold **VOL+**, then press **VOL-** while still holding it. The order matters: the player cannot
see VOL+ once VOL- is down (both buttons share one wire), so starting with VOL- only changes the
volume or moves in a list. Hold VOL+ for a moment (about 0.2 s) before pressing VOL-. A bar appears at the top for
2 seconds; press one of these while it shows:

| Button | What it does |
|---|---|
| PLAY | Screenshot, saved on the player's internal storage |
| MENU | Lock / unlock the keys, against presses in a pocket |
| BACK | Redraw the screen |
| VOL up / VOL down | Brightness |

If nothing is pressed, the bar goes away by itself.

**Locked keys:** while locked, every button but POWER does nothing (a tap shows how to unlock).
Lock from the shortcut bar (MENU), from Options (MENU hold) or from the power menu (POWER hold 1 s);
unlock with **VOL+ held, then VOL-, then MENU**.

## Values and editors (sliders, the Custom EQ)

| Button | Slider (brightness and similar settings) | Custom EQ |
|---|---|---|
| VOL up / VOL down | Change the value | Raise / lower the band |
| PLAY | Done | Next band |
| PLAY hold | Back to the default | Band to 0 dB |
| BACK | Cancel | Back |

## USB DAC mode

| Button | What it does |
|---|---|
| VOL up / VOL down | The player's volume, on top of the computer's or phone's |
| PLAY | Play / pause on the computer or phone |
| PLAY hold | Next song on the computer or phone |
| BACK | End USB DAC mode |
| POWER | Screen off / on (with the screen off, a tap or a hold wakes it) |

## At power-on

| Button | What it does |
|---|---|
| POWER held about 1 s | Start the player (a quick tap switches it straight back off, so a bump in a pocket doesn't turn it on) |
| VOL+ held while starting | Recovery menu (update or USB disk, when something is wrong) |
| VOL- held while starting | The boot ROM's USB loader, for repairing a player that won't start (`docs/FLASHING.md`) |

With a USB cable plugged in, the player starts without the hold.
