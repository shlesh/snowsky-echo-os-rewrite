# Roadmap

What is planned, in this order where one thing needs another. [ECHO.md](ECHO.md) has the hardware side.

**Rule for everything below:** small, fast and safe. Music must never stutter because of a theme, a game, an
animation or Bluetooth. Code that is not needed all the time is loaded only while it runs.

- [x] GILB's screens at the ECHO's 480 x 222
- [x] Every button customizable (Settings > Buttons)
- [x] **Automatic releases**: every commit is tested, built and published with its own version
- [x] **A firmware file you can install**: in every release since 2026-12-31 ([INSTALL.md](INSTALL.md)), after it ran on one
      real ECHO
- [ ] **Sound over Bluetooth.** Headphones connect, but nothing is heard ([BLUETOOTH.md](BLUETOOTH.md))
- [ ] **Updating without the rescue mode**: copy the new file onto the player and restart it. Made
      ([ECHO.md](ECHO.md#updating-from-a-file)), tried in software only so far
- [ ] **New look** (sketch: [ui-preview.html](../design/ui-preview.html)). Done: Now Playing, the album grid, the quick
      changes on MENU, long titles that run, the glow behind the cursor. Still to come: button hints, more animation
- [x] **More to customize**: colours, layouts, every button, what Home and Now Playing show, volume step and limit,
      sleep timer, what moves in lists (long titles run through their row, the cursor leaves a glow), seven fonts and
      your own ([FONTS.md](FONTS.md))
- [x] **Each song's own cover**, read by the player while the music plays ([COVERS.md](COVERS.md))
- [x] **Many built-in themes**: 26, six colours each for the new ones, checked for readable text
- [x] **Themes and UIs as files to install**: one file each, checked before use, chosen and removed on the player.
      From the SD card or USB. Not over Bluetooth: the ECHO's Bluetooth module has no way to receive files
- [x] **More Bluetooth features**, within what the module offers: four remembered headphones, their keys, a volume for
      each, a pause when they go ([BLUETOOTH.md](BLUETOOTH.md)). In software; on a real ECHO they connect without sound
- [x] **A few small games**, loaded only while you play them: [GAMES.md](GAMES.md). Played on a real ECHO: Adder
- [x] **A guidebook** ([MAKE_A_LOOK.md](MAKE_A_LOOK.md)) for making and sharing your own themes and UIs, also with the help of an AI agent
