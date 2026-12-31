# Fonts

**Settings > Display > Font.** The list shows each font in its own letters while you scroll. RETURN keeps the one you had.
This is for `BOARD=echo` only, tested in software, not yet on a player.

![The six other fonts in the simulator](images/fonts.png)

| Name | What it is like |
|---|---|
| Standard | plain and even; the one the screens were drawn for |
| Tech | square corners, as on instruments |
| Round | soft and friendly |
| Clear | wide, with letters and digits that are hard to mix up |
| Serif | like a book |
| Code | every letter as wide as the next, as in a terminal |
| Slim | narrow: more of a long title fits |

All of them have the same letters as the standard one, Hindi too, and digits of one width, so that running times do not
wobble. The small pixel letters (badges, the battery's number) and the start screen's clock have their own drawings and
stay as they are.

## Your own font

Any TTF or OTF file works, best one with little contrast between thick and thin strokes. On a PC with Python, in a copy of this repository:

```sh
pip install pillow fonttools
python3 tools/make_font.py "My Font" MyFont-Regular.ttf MyFont-Bold.ttf --picture my-font.png
```

Look at the picture first. For a font that has all weights in one file give the two you want: `--weights 400,650`.

Copy `My Font.fnt` to a card, into the folder `GILB/FONTS`, put the card into the player and choose
**Settings > Display > Look for new themes**. It is copied to the player's own storage and is in the Font list from then on.
With the player connected as a USB disk you can also copy it there yourself, into the same folder.

- The name of the file is the name in the list: up to 15 letters.
- Most fonts do not allow passing on files made from them. Those under the SIL Open Font License do.

## How it works

- A font is one file with five sizes of drawn letters, at most 96,256 bytes. It goes into the memory that the standard font
  had, so it takes no more memory than that and draws as fast. It can be changed while music plays.
- Every size has the standard one's line height, so a font cannot push anything off its place on a screen. A file with
  other lines, a missing size, or damage is not taken, and the standard letters are used.
- `firmware/drivers/tests/test_fonts.c` compares the letters of all six with the standard one's and reads and draws
  18,000 damaged files with the compiler's memory checks, for every commit. The player test `fonts` goes through the whole
  list while music plays and compares every sample of the songs, then switches the player off and on.
