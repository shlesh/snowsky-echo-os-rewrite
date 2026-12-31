# Covers

The ECHO shows the picture that is inside a song, in Now Playing and in Library > Albums. Nothing has to be prepared on a
PC. This is for `BOARD=echo` only, tested in software, not yet on a player.

**Where the picture comes from**, in this order:

1. the picture inside the song: FLAC, MP3, M4A, WMA, DSF, WAV, AIFF, APE and WavPack
2. a picture beside it whose name starts with `cover`, `folder`, `front` or `album`, ending in `.jpg` or `.jpeg`. OGG, Opus
   and DFF songs always use this one

It has to be a JPEG, in colour or grey: the ordinary kind of any usual size, the progressive kind up to 2048 pixels wide.
PNG and CMYK pictures are not read, and then the album's colour block with its letters stays. Files made with `tools/make_covers.py` work as before and are used as they are.

**The first time** a cover is seen, it appears a moment after the song has started, because the player makes it while the music
plays. Then it is kept, in `GILB/COVERS`, in exactly the sizes the screen needs (35 KB for Now Playing, 14 KB for the grid),
and it is there at once. Songs of one album in one folder share it.

- **Changed a picture?** Library > Refresh library also throws the kept covers away.
- While the library is being read (the first time, or after new songs), new covers wait until that is done.
- **Not wanted?** Settings > Display > Songs' covers.
- The covers of a card's songs are on the card if the library's data is there, else on the internal storage.

## How it stays out of the music's way

- It works 3 ms at a time, once per pass of the main loop, and only while the music has enough in reserve, on the same terms
  as the library's own job (`audio_write_ok`).
- The picture is never in memory as a whole. The decoder (`firmware/services/jpeg.c`, 28 KB of memory) keeps one row of
  blocks, and works at the smallest scale that is still a quarter larger than needed: a large picture costs less than its
  size suggests.
- What it writes goes through the storage's queue. A cover that was not finished has the wrong length and is made again.
- A damaged picture ends in "no cover". The unit test (`firmware/services/tests/run_cover.sh`) feeds it more than a thousand
  damaged ones for every commit, and the player test `covers` plays songs with a good, a missing and a damaged
  picture and compares every sample.
