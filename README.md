# SNOWSKY ECHO OS

Open-source firmware for the **FiiO SNOWSKY ECHO** music player (the 480 x 222 one, not the Echo Mini):
clearer controls, themes, smoother screens and a few small games.

> **An early version you can install: [docs/INSTALL.md](docs/INSTALL.md).** It runs on one real ECHO since 2026-12-31, music
> plays without gaps there. FiiO's firmware stays on the player as a second copy, and one command brings it back.
>
> **Bluetooth is currently broken:** headphones connect, but there is no sound in them. The headphone socket works.

For fixes to the official firmware that already work today, such as the skipping FLAC songs, see
[snowsky-echo-fw](https://github.com/shlesh/snowsky-echo-fw).

![Home, library, song list, Now Playing, lyrics, up next and spectrum in the simulator](docs/images/simulator-screens.png)

![The Cyberpunk theme and the button settings in the simulator](docs/images/cyberpunk-and-buttons.png)

![Twenty of the built-in themes in the simulator](docs/images/themes.png)

![Four looks from a file: Studio, Phosphor, Gallery and Night City](docs/images/looks.png)

![The album grid and Now Playing with the songs' own covers, in three looks](docs/images/covers.png)

![The six other fonts, each in Now Playing with another theme](docs/images/fonts.png)

**[Make your own look](docs/MAKE_A_LOOK.md)**: one text file with colours and screens, by hand or with an AI agent.

![Home with Games, Rowfall and Wallop in the simulator](docs/images/games.png)

## Install it

**[docs/INSTALL.md](docs/INSTALL.md)**, step by step, for Windows. The file is in every
[release](https://github.com/shlesh/snowsky-echo-os-rewrite/releases). Only for the SNOWSKY ECHO, never for an Echo Mini.

## Try it without a player

The planned interface, in a browser: download [`design/ui-preview.html`](design/ui-preview.html) and open it. Click or
hold its buttons. Every button and most of the look can be changed in its Settings.

**The real code, in the simulator:** take the newest version from the
[releases](https://github.com/shlesh/snowsky-echo-os-rewrite/releases), for Windows or Linux. Every commit makes one.

Or build it with your own music (Linux, or WSL on Windows):

```sh
sudo apt install build-essential libsdl2-dev ffmpeg mtools dosfstools
make sim BOARD=echo
sim/mkimage.sh ~/Music build/sim/internal.img
build/sim/rechord_sim_echo build/sim/internal.img
```

[`sim/README.md`](sim/README.md) lists the keys and options. `sh tools/check.sh` runs every test.

## Status

- [x] Screens at the ECHO's size, in the simulator
- [x] Volume - moves up in lists by default (Settings, Buttons)
- [x] Every button can be given another action, for a press and for a hold (Settings, Buttons; [docs/KEYS.md](docs/KEYS.md))
- [x] Hold time and scroll speed settings
- [x] Sleep timer (hold POWER, or give it to a button)
- [x] Volume step and limit, and as in the official firmware high gain and five digital filters (Settings, Playback)
- [x] What Home lists, which view Now Playing starts with, the live spectrum on or off (Settings, Display)
- [x] The covers inside your songs, in Now Playing and in the album grid, without preparing anything on a PC
      ([docs/COVERS.md](docs/COVERS.md))
- [x] Bluetooth: four remembered headphones with a volume each, changed over with one press; music pauses when they go
      and plays on when they are back ([docs/BLUETOOTH.md](docs/BLUETOOTH.md)). **Currently broken on a real ECHO: they connect, but without sound**
- [x] 26 themes (Settings, Display, Theme; the screen shows each one while you scroll), Cyberpunk first
- [x] Looks as files: colours and whole screens in one text file, copied from a card to the player
      ([docs/MAKE_A_LOOK.md](docs/MAKE_A_LOOK.md))
- [x] Seven fonts, and your own from a TTF file (Settings, Display, Font; [docs/FONTS.md](docs/FONTS.md))
- [x] Three small games (Home, Games; [docs/GAMES.md](docs/GAMES.md))
- [x] A tested release for every commit, for Windows and Linux ([docs/ECHO.md](docs/ECHO.md#releases))
- [x] A firmware file for the player in every release, and a proven way back ([docs/INSTALL.md](docs/INSTALL.md))
- [ ] Sound over Bluetooth
- [ ] Updating by copying the new file onto the player: made, tried in software only so far

What comes next: [docs/ROADMAP.md](docs/ROADMAP.md).

[`docs/ECHO.md`](docs/ECHO.md) has the hardware facts and what is still open.

## Credits

This is a modified version of [**GILB**](https://github.com/AlanRSV/GILB) by AlanRSV, custom firmware for the
Echo Mini, taken at commit `15d3fe5`. GILB is a fork of ReChord, started by Bruno Moraga
([brnomt](https://github.com/brnomt/ReChord)), with the firmware GILB builds on written by
[dragarok](https://github.com/dragarok/ReChord). The first custom firmware for the Echo Mini was
[RECHO](https://recho.atzkey.workers.dev) by Atzkey. Nearly everything here is their work; the git history shows
what was changed for the ECHO. Decoders and fonts have their own authors and licences:
[`THIRD_PARTY.md`](THIRD_PARTY.md).

Not made or supported by FiiO. No FiiO firmware is in this repository.

## Licence

[GPL-3.0](LICENSE), as GILB.
