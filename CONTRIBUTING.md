# Helping out

Thank you for looking. Reports, looks, fonts, games and code are all welcome.

## Reporting a fault

Open an [issue](https://github.com/shlesh/snowsky-echo-os-rewrite/issues/new/choose). What helps most:

- the version (Settings > System > About),
- what you did, what you expected and what happened,
- the part of `ECHOLOG.TXT` around it. The file is on the player's internal storage.

**`ECHOLOG.TXT` can have song names and the address of your headphones in it.** Look through it before you post it.
Never post `backup.bin`: it has FiiO's firmware and your settings in it.

"It works on mine" is useful too, above all for the things in the README that nobody has tried on a real player.

## Sharing a look, a font or a game

- A look is one text file: [docs/MAKE_A_LOOK.md](docs/MAKE_A_LOOK.md). `python3 tools/look.py` checks it.
- Fonts need a licence that allows sharing, such as the SIL Open Font License.
- Games are built with the [SDK](sdk/README.md) and must not need any file made by somebody else.

## Sending code

1. Fork, make a branch, change one thing at a time.
2. `sh tools/check.sh` has to pass, and for changes to the firmware `python3 tools/echo_os_test.py` too.
   [README](README.md#build-it) lists what they need.
3. Open a pull request against `main` and say what was tried, and where: simulator, player in software, or a real player.

`main` is what people install. Every push to it runs all tests and publishes a release. Work in progress stays on a branch.

## The rules

- **The music comes first.** Nothing on the screen may make a song stutter. Code that is not always needed is loaded only while
  it runs, and the always-loaded part has a [limit](docs/MEMORY_MAP.md).
- **The way back stays open.** Nothing writes to FiiO's copy of the firmware or outside the places in
  `firmware/drivers/board.h`.
- **Works means seen.** Only what a person saw on a real player is written down as working. Everything else says "in software"
  or "not tried".
- **Nothing of FiiO's in here:** no firmware, pictures, sounds or decompiled code, also not in an issue.
- **The Echo Mini builds go on linking**: the shared code is GILB's.
- Your code is published under [GPL-3.0](LICENSE).
