# Make your own look

A look is one text file. It holds the colours and, if you want, where everything goes on every screen: the cover, the
title, the spectrum, the rows of a list, the clock. No programming, nothing to build, and a mistake cannot harm the player.

Four to start from are in [`themes/`](../themes): Night City, Phosphor, Gallery and Studio.

![The same player with Studio, Phosphor, Gallery and Night City](images/looks.png)

## In five minutes

1. Download the simulator for Windows or Linux from the [releases](https://github.com/shlesh/snowsky-echo-os-rewrite/releases)
   and unpack it. The examples, this guide and the two tools are in it. You also need [Python 3](https://www.python.org/).
2. Copy one of the files in `themes` to a new name, such as `themes/Lagoon.txt`. The file's name is the look's name: up to
   23 letters, and not one the player already has.
3. Show it in the simulator (Linux: `./echo-sim`):

   ```sh
   echo-sim.exe --scale 2 --look "themes/Lagoon.txt" demo.img
   ```

4. Open the file in any text editor, change a colour, save. The simulator shows it at once, each time you save.
5. Check it, and get a picture of nine screens (`Lagoon.png`):

   ```sh
   python tools/look.py "themes/Lagoon.txt"
   ```

   Every problem is named with its line. No lines means it is good.

## Put it on the player

Copy the file to a microSD card, into the folder `GILB/THEMES` (make the folders if they are not there). With the card in
the player choose **Settings > Display > Look for new themes**, then pick it in **Settings > Display > Theme**. It is
copied to the player's own storage, so it stays when you take the card out.

| The file has | Folder on the card |
|---|---|
| colours, with or without screens | `GILB/THEMES` |
| screens only, no colours (it works with every theme: Settings > Display > Layout) | `GILB/LAYOUTS` |
| letters, made from a TTF file with `tools/make_font.py` ([FONTS.md](FONTS.md)) | `GILB/FONTS` |
| the three colours of the Retro look (`glass`, `ink`, `highlight`) | `GILB/THEMES/RETRO` |

With the player connected as a USB disk you can also copy the file straight into the same folder there. To remove a look,
delete its file. To share one, send the file.

## The file

```
# Lagoon: what stands before the first [screen] is colours, one a line.
background=#04141F
text=#E0F7FA
accent=#2DD4BF

# Screens. The ones you leave out stay as they are.
[np]
cover 14 38 132 noart=hue pause=1
text 160 62 306 field=title font=t17
bar 14 181 452 5 kind=progress
```

- One thing on each line. A line that starts with `#` is a note for people.
- The player skips a line it does not understand and goes on. That is safe, but silent: use the checker.
- Colours have to be in the first 1000 bytes of the file, before the screens.

### Colours

`#RRGGBB`. Write at least the first ten; the others follow from the theme Classic or from these.

| Name | Where |
|---|---|
| `background`, `surface` | the screen; the header, panels and blocks |
| `text`, `text_dim` | words; less important words |
| `accent`, `on_accent` | what stands out; words on it |
| `sel_bg`, `sel_text` | the chosen row; its words |
| `value` | the words on the right of a row |
| `divider` | lines |
| `text_off` | what cannot be chosen |
| `header_bg` | the header |
| `background2`, `header_bg2` | a second colour: the background or the header fades into it |
| `bar_fill`, `bar_track`, `scroll` | bars and their empty part; the scroll bar |
| `badge_bg`, `badge_text`, `hires` | the FLAC and 24/96 badges; the hi-res colour |
| `danger`, `success`, `warn` | messages |
| `sel_style` | not a colour: `flat`, `gradient` (to `sel_bg2`) or `outline` for the chosen row |

### Screens

`[np]` Now Playing · `[list]` a row of every list · `[header]` the top line · `[idle]` the clock · `[lyrics]` ·
`[next]` Up next · `[spectrum]` · `[question]` · `[slider]` · `[info]` · `[eq]` · `[rename]`

Everything that can stand in them, with all options, is in [LAYOUTS.md](LAYOUTS.md). Its examples are for the Echo Mini's
smaller screen; the ECHO's own screens are in
[`layout_text_echo.inc`](../firmware/ui/layout_text_echo.inc) and make a better start.

The screen has 480 x 222 pixels; 0,0 is at the top left.

| Rows | |
|---|---|
| 0 - 25 | the header, when it is 26 high (`height 26`, up to 32) |
| 26 - 221 | yours |
| 190 - 221 | the volume and the seek bar cover this while they show |

A text's `y` is the line its letters stand on, not its top. The letters reach up from there by:

| Font | Above | Below | Good for |
|---|---|---|---|
| `s8` | 8 | 2 | small numbers |
| `b13`, `m13` | 12 | 4 | most words; `m13` is heavier |
| `t17` | 15 | 5 | titles |
| `d28` | 22 | 1 | big times (digits) |
| `px` | 12 | 4 | pixel letters |
| `seg=40x60x6` | 60 | 0 | seven-segment digits, up to 63 high |

### Five rules for a look that works

1. **Words must be easy to read.** Light on dark or dark on light. The checker measures it. If a file's text has the colour
   of its background, the player uses black or white.
2. **Long titles.** `wrap=2 up=4 grow=18` puts a long title on two lines and moves everything with `flow=1` down. Try the
   demo song with the long name.
3. **The live spectrum needs its own place** in `[np]`: no words, badges or cover may reach into it, into the times or into
   the progress bar. Then the player draws them without reading anything from the storage, and the music has it to itself.
   The checker names the line that is in the way, and until it moves the bars stay off.
4. **`[list]` needs a `label`** at least 120 wide, and **`[np]` a `field=title`** at least 80 wide. Without them the player
   uses its own rows or its own Now Playing, so nobody ends up with an empty screen.
5. **Look at the picture small.** The real screen fits in the palm of a hand.

## With an AI agent

An agent that can run programs on your computer can do the whole job: write the file, run the tools, look at the picture
and correct it. Open it in the simulator's folder and give it this:

> Read docs/MAKE_A_LOOK.md and docs/LAYOUTS.md in this folder, and the four files in themes. Make a new look for the
> SNOWSKY ECHO as one file, themes/NAME.txt: **say here what you want: a mood, colours, a film, a device, where the cover
> goes**. Write the colours and the screens [np], [list], [header] and [idle]. Then run
> `python tools/look.py "themes/NAME.txt"`, correct everything it reports, open the picture it makes and look at each of the
> nine screens: words that touch or are cut off, too little contrast, uneven edges. Repeat until the tool reports nothing and
> the picture is good. Change only that file.

An agent without access to your computer can write the file as well: give it these two documents and one example, save what it
writes, run the tool yourself and tell it what the tool says.

## What cannot go wrong

A look is data. The player reads it, it never runs it. Files that are broken, empty, far too long or pure noise are part of
the tests every version has to pass before it is released, together with every look in this repository: the player has to
stay readable with each of them, and the music has to go on without a gap while they are copied.
