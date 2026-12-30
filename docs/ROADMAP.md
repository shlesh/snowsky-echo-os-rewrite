# Roadmap

What is planned, in this order where one thing needs another. [ECHO.md](ECHO.md) has the hardware side.

**Rule for everything below:** small, fast and safe. Music must never stutter because of a theme, a game, an
animation or Bluetooth. Code that is not needed all the time is loaded only while it runs.

- [x] GILB's screens at the ECHO's 480 x 222
- [x] Every button customizable (Settings > Buttons)
- [x] **Automatic releases**: every commit is tested, built and published with its own version
- [ ] **A firmware file you can install.** First, on a real ECHO: read the storage layout (done), prove that the stock
      firmware can be restored through USB rescue mode, check the pins, start a first image that only draws and reads
      buttons. After that every release has the file to download and install
- [ ] **New look**: Now Playing, quick panel, button hints, animations (sketch: [ui-preview.html](../design/ui-preview.html))
- [ ] **More to customize**: colours, fonts, layouts, animations, what Home and Now Playing show
- [x] **Many built-in themes**: 26, six colours each for the new ones, checked for readable text
- [ ] **Themes and UIs as files to install**: one file each, checked before use, chosen and removed on the player.
      From the SD card or USB, and over Bluetooth if the ECHO's Bluetooth chip can receive files (not known yet)
- [ ] **More Bluetooth features**, once it is known what the chip can do
- [ ] **A few small games**, loaded only while you play them
- [ ] **A guidebook** for making and sharing your own themes and UIs, also with the help of an AI agent
