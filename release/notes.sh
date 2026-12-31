#!/bin/sh
# notes.sh TAG DIST_DIR -- the text of a release (.github/workflows/release.yml)
set -eu
git log -1 --format='%B'
if [ -f "$2/ECHO_OS.IMG" ]; then
    sed "s|@REPO@|$GH_REPO|g; s|@TAG@|$1|g" release/PLAYER_IMAGE
else
    cat <<T

**This release runs on a computer, not on the player.**
T
fi
cat <<T

The same firmware in a window, to try it without a player:

| File | What |
|---|---|
| \`*-windows-simulator.zip\` | Unpack, double-click \`Start.cmd\`. For sound, run \`winget install ffmpeg\` once |
| \`*-linux-simulator.tar.gz\` | Unpack, \`./start.sh\`. Needs \`libsdl2-2.0-0\` and \`ffmpeg\` |
| \`ui-preview.html\` | A sketch of the look that is planned; opens in a browser |

Keys: arrows = VOL+ / VOL-, Enter = PLAY, Esc = RETURN, M = MENU, P = POWER. Six made-up songs are included.
T
