#!/bin/sh
# notes.sh TAG DIST_DIR -- the text of a release (.github/workflows/release.yml)
set -eu
git log -1 --format='%B'
if ls "$2"/ECHOV*.IMG > /dev/null 2>&1; then
    cat release/PLAYER_IMAGE
else
    cat <<T

**This release runs on a computer, not on the player yet.** Do not copy anything from here to a SNOWSKY ECHO: what
still has to be checked first is in [docs/ECHO.md](https://github.com/$GH_REPO/blob/$1/docs/ECHO.md#before-the-first-image).
T
fi
cat <<T

| File | What |
|---|---|
| \`*-windows-simulator.zip\` | Unpack, double-click \`Start.cmd\`. For sound, run \`winget install ffmpeg\` once |
| \`*-linux-simulator.tar.gz\` | Unpack, \`./start.sh\`. Needs \`libsdl2-2.0-0\` and \`ffmpeg\` |
| \`ui-preview.html\` | A sketch of the look that is planned; opens in a browser |

Keys: arrows = VOL+ / VOL-, Enter = PLAY, Esc = RETURN, M = MENU, P = POWER. Six made-up songs are included.
T
