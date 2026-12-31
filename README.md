# SNOWSKY ECHO OS

[![Release](https://img.shields.io/github/v/release/shlesh/snowsky-echo-os-rewrite?include_prereleases&label=release)](https://github.com/shlesh/snowsky-echo-os-rewrite/releases)
[![Tests](https://github.com/shlesh/snowsky-echo-os-rewrite/actions/workflows/release.yml/badge.svg)](https://github.com/shlesh/snowsky-echo-os-rewrite/actions/workflows/release.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue.svg)](LICENSE)

Open-source firmware for the **FiiO SNOWSKY ECHO** music player. It replaces the player's menus, playback and settings, and lets
you change nearly everything about them: buttons, colours, fonts, whole screens.

![Now Playing, Home, the album grid, lyrics, the spectrum and the queue in the simulator](docs/images/screens.png)

> [!WARNING]
> **An early version, tried on one player so far.** Music over the headphone socket works. **Bluetooth is currently broken:**
> headphones connect, but there is no sound in them. FiiO's firmware stays on the player as a second copy, and one command
> [brings it back](docs/INSTALL.md#the-way-back).

> [!IMPORTANT]
> Only for the SNOWSKY **ECHO**, the one with the 480 x 222 screen. Never install it on an **Echo Mini**: that one has
> [GILB](https://github.com/AlanRSV/GILB), which this project is based on.

[Install](#install) · [What works](#what-works) · [Try it on a computer](#try-it-on-a-computer) ·
[Documentation](#documentation) · [Build it](#build-it) · [Help out](#help-out)

## Features

- **Music:** FLAC, WAV, AIFF, ALAC, MP3, AAC, Ogg Vorbis, Opus, APE, WavPack, WMA and DSD. Library by song, album, artist,
  genre and year, favourites, playlists, a queue, lyrics, equalizer, sleep timer, volume limit, gain and digital filters.
- **Covers:** each song's own cover, read by the player itself. Nothing to prepare on a computer ([more](docs/COVERS.md)).
- **Buttons:** every button can have another action, one for a press and one for a hold ([more](docs/KEYS.md)).
- **Looks:** 26 themes, seven fonts or [your own](docs/FONTS.md), and whole screens described in
  [one text file](docs/MAKE_A_LOOK.md) that you copy onto the player and share.
- **Games:** Adder, Rowfall and Wallop, loaded only while you play them ([more](docs/GAMES.md)).
- **Updates:** copy one file onto the player ([more](docs/INSTALL.md#a-newer-version)).

<details>
<summary><b>More pictures</b></summary>

Twenty of the built-in themes:

![Twenty of the built-in themes](docs/images/themes.png)

Four looks from a file, Studio, Phosphor, Gallery and Night City:

![Four looks from a file](docs/images/looks.png)

Covers in three looks:

![The album grid and Now Playing with covers, in three looks](docs/images/covers.png)

Six more fonts:

![Six fonts, each in Now Playing with another theme](docs/images/fonts.png)

Games:

![Home with Games, Rowfall and Wallop](docs/images/games.png)

All pictures are from the simulator, which runs the same code as the player.

</details>

## What works

Seen by a person on a real SNOWSKY ECHO, with the versions up to 0.1.53 (2026-12-31):

| | State |
|---|---|
| Start, screen, all buttons | Works |
| Music over the headphone socket (FLAC up to 96 kHz, 24 bit) | Works, without gaps |
| 256 GB card with exFAT, library, covers | Works |
| The player as a USB disk (Windows) | Works |
| Themes, settings, Adder | Works |
| Installing, with FiiO's firmware kept as the second copy | Works |
| **Sound over Bluetooth** | **Broken**: headphones connect and stay silent ([what is known](docs/BLUETOOTH.md)) |
| Volume - and Power into the rescue mode | Broken. [The other way](docs/INSTALL.md#1-rescue-mode) works |
| Card taken for pulled out while a song plays | Repaired in 0.1.51, needs longer use to be sure |
| A short dropout when the screen goes on again | Seen once |

**Not tried on a real player yet**, only in software: updating by copying the file, other formats than FLAC, plugging headphones
in and out during a song, the USB DAC, the sleep timer, gain and filters, looks from a file, Rowfall and Wallop, and battery life.
If you try one of them, please [tell us](https://github.com/shlesh/snowsky-echo-os-rewrite/issues), also when it works.

## Install

You need a Windows computer and a USB cable. **At your own risk:** this is young software from volunteers.

1. Download `snowsky-echo-os-...-player.zip` from the
   [newest release](https://github.com/shlesh/snowsky-echo-os-rewrite/releases) and unpack it.
2. Follow the **[installation guide](docs/INSTALL.md)**. It has every step: the USB driver, a backup, installing, and the way back.

Your music and your card are not touched. From 0.1.52 on, a newer version only needs `ECHO_OS.IMG` copied onto the player.

**Only want FiiO's own firmware without its worst faults?** [snowsky-echo-fw](https://github.com/shlesh/snowsky-echo-fw) has
fixes for it, among them the skipping FLAC songs and the card size limit.

## Try it on a computer

The [releases](https://github.com/shlesh/snowsky-echo-os-rewrite/releases) have a simulator for Windows and Linux with six
made-up songs. It runs the player's real code in a window: `Start.cmd` on Windows, `./start.sh` on Linux.

Arrow keys = Volume + and -, Enter = Play, Esc = Return, M = Menu, P = Power.

## Documentation

**[All documents](docs/README.md)**, sorted by what you want to do. The most wanted ones:

| I want to | Read |
|---|---|
| install, update or go back | [Installation guide](docs/INSTALL.md) |
| know what a button does, or change it | [Buttons](docs/KEYS.md) |
| make and share a look of my own | [Make your own look](docs/MAKE_A_LOOK.md) |
| write a game or a program | [SDK](sdk/README.md) |
| know how the player's hardware works | [Hardware and porting notes](docs/ECHO.md) |
| know how FiiO's firmware works | [Notes on FiiO's firmware](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md) |

## Build it

On Ubuntu or Debian, or in WSL on Windows. The simulator, with your own music:

```sh
sudo apt install build-essential libsdl2-dev ffmpeg mtools dosfstools
make sim BOARD=echo
sim/mkimage.sh ~/Music build/sim/internal.img
build/sim/rechord_sim_echo build/sim/internal.img
```

The firmware file for the player, `build/ECHO_OS.IMG`:

```sh
sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi
make cfw-img BOARD=echo AP_MIN_FREE=512
```

The tests, on the host and on a player in software:

```sh
sudo apt install lame flac vorbis-tools opus-tools exfatprogs
sh tools/check.sh
pip install unicorn==2.1.4
python3 tools/echo_os_test.py
```

| Folder | What is in it |
|---|---|
| `firmware/ui`, `firmware/theme` | screens, layouts, themes |
| `firmware/services` | file system, library, settings, covers, updates |
| `firmware/player`, `firmware/coreb` | playback and the decoders, which run on the chip's second core |
| `firmware/drivers`, `firmware/startup` | the hardware and the start |
| `sim` | the simulator |
| `sdk` | games and programs that load from a file |
| `themes` | looks to copy onto the player |
| `tools` | tests, the installer, the tools for looks and fonts |

Every change on `main` runs all tests and is published as a release only when every one passes.

## Help out

The most useful things right now are a report from **another SNOWSKY ECHO** and an idea about the
[silent Bluetooth](docs/BLUETOOTH.md). [CONTRIBUTING.md](CONTRIBUTING.md) says how to report a fault, share a look or send code.
What is planned is in the [roadmap](docs/ROADMAP.md).

## Credits

This is a modified version of [**GILB**](https://github.com/AlanRSV/GILB) by AlanRSV, custom firmware for the
Echo Mini, taken at commit `15d3fe5`. GILB is a fork of ReChord, started by Bruno Moraga
([brnomt](https://github.com/brnomt/ReChord)), with the firmware GILB builds on written by
[dragarok](https://github.com/dragarok/ReChord). The first custom firmware for the Echo Mini was
[RECHO](https://recho.atzkey.workers.dev) by Atzkey. Nearly everything here is their work; the git history shows
what was changed for the ECHO. Decoders and fonts have their own authors and licences:
[THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

[GPL-3.0](LICENSE), as GILB.

Not made, supported or approved by FiiO. SNOWSKY and FiiO are names of their owners. No FiiO firmware is in this repository.
