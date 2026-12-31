# Documentation

## Using the player

| | |
|---|---|
| [INSTALL.md](INSTALL.md) | install, update, go back to FiiO's firmware |
| [KEYS.md](KEYS.md) | every button and shortcut, and how to change them |
| [BLUETOOTH.md](BLUETOOTH.md) | Bluetooth, **currently without sound**, and the sound test |
| [COVERS.md](COVERS.md) | where the covers come from |
| [GAMES.md](GAMES.md) | the three games |

## Making something for it

| | |
|---|---|
| [MAKE_A_LOOK.md](MAKE_A_LOOK.md) | colours and screens in one text file: start here |
| [LAYOUTS.md](LAYOUTS.md) | every word a screen's description can use |
| [FONTS.md](FONTS.md) | a font of your own from a TTF file |
| [../sdk/README.md](../sdk/README.md) | games and programs, with the [functions they can call](../sdk/API.md) |
| [PROGRAMS.md](PROGRAMS.md) | how a program is loaded, and what it may not do |

## Working on the firmware

| | |
|---|---|
| [../CONTRIBUTING.md](../CONTRIBUTING.md) | reporting faults, sending changes, the rules |
| [ECHO.md](ECHO.md) | the ECHO: pins, storage, screen, clocks, what was seen on a real one, tests, releases |
| [MEMORY_MAP.md](MEMORY_MAP.md) | where everything lies in memory, and code that is loaded on demand |
| [HARDWARE.md](HARDWARE.md) | the Echo Mini's hardware, from ReChord, partly in Spanish |
| [../sim/README.md](../sim/README.md) | the simulator, its keys, options and scripts |
| [../tools/fiio/README.md](../tools/fiio/README.md) | scripts for reading FiiO's own firmware |
| [ROADMAP.md](ROADMAP.md) | what is planned |
| [PICK_UP.md](PICK_UP.md) | where the work stands and what comes next |

FiiO's own firmware for the ECHO, its file format, storage and faults:
[snowsky-echo-fw](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md).

Some pages come from GILB and speak of the Echo Mini. Where the ECHO differs, [ECHO.md](ECHO.md) is right.

## Words used here

| Word | Meaning |
|---|---|
| ECHO, Echo Mini | two different players. This firmware is for the ECHO |
| stock | FiiO's own firmware |
| copy 1, copy 2 | the player keeps its firmware twice. This one goes into copy 1, FiiO's stays in copy 2 |
| rescue mode | the chip's own USB loader, which works with any firmware or none |
| core A, core B | the chip's two processors: A has the screen, storage and buttons, B decodes the music |
| overlay | code that is loaded into memory only while it is needed |
