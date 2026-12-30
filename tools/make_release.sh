#!/bin/sh
# make_release.sh VERSION OUT_DIR SDL_WIN -- the files of a release (.github/workflows/release.yml):
#   snowsky-echo-os-VERSION-windows-simulator.zip, -linux-simulator.tar.gz, ui-preview.html
# SDL_WIN: see sim/Makefile. Run from anywhere; build/release/ is made again.
set -eu
[ $# -eq 3 ] || { sed -n '2,5p' "$0"; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
ver=$1
mkdir -p "$2"
out=$(cd "$2" && pwd)
sdl=$(cd "$3" && pwd)
work=$root/build/release
rm -rf "$work"
mkdir -p "$work"
cd "$root"
make -s -j"$(nproc)" -C sim BOARD=echo VERSION="$ver" OUT="$work/linux" > "$work/linux.log" 2>&1 || { tail -30 "$work/linux.log"; exit 1; }
make -s -j"$(nproc)" -C sim BOARD=echo VERSION="$ver" OUT="$work/win" SDL_WIN="$sdl" > "$work/win.log" 2>&1 || { tail -30 "$work/win.log"; exit 1; }
sh sim/mkdemo.sh "$work/demo.img"

common() {  # the files both packages have
    cp "$work/demo.img" LICENSE THIRD_PARTY.md release/OFL.txt design/ui-preview.html "$1/"
    mkdir -p "$1/tools" "$1/docs/images"
    cp tools/look.py tools/theme_check.py "$1/tools/"
    cp docs/MAKE_A_LOOK.md docs/LAYOUTS.md "$1/docs/"
    cp docs/images/looks.png "$1/docs/images/"
    cp -r themes "$1/"
    cat > "$1/README.txt" <<T
SNOWSKY ECHO OS $ver - simulator

This is the new firmware running in a window on a computer. It is NOT for the player:
do not copy anything from here to a SNOWSKY ECHO.

$2

Keys: arrow up / down = VOL+ / VOL-, Enter = PLAY, Esc = RETURN, M = MENU, P = POWER.
Hold a key for its second action. Everything can be changed in Settings > Buttons.
demo.img holds six made-up songs. What you change is kept in it.

Make your own look: docs/MAKE_A_LOOK.md. Four to start from are in the folder themes.

Source and licence (GPL-3.0): https://github.com/shlesh/snowsky-echo-os-rewrite/tree/v$ver
T
}

n=snowsky-echo-os-$ver-windows-simulator
p=$work/$n
mkdir -p "$p"
common "$p" "Start: double-click Start.cmd. Songs need ffmpeg, once: open PowerShell and run
    winget install ffmpeg"
x86_64-w64-mingw32-strip -o "$p/echo-sim.exe" "$work/win/rechord_sim_echo.exe"
for f in "$sdl/../LICENSE.txt" "$sdl/../COPYING.txt"; do [ ! -f "$f" ] || cp "$f" "$p/SDL-licence.txt"; done
printf '@echo off\r\ncd /d "%%~dp0"\r\necho-sim.exe --scale 2 demo.img\r\nif errorlevel 1 pause\r\n' > "$p/Start.cmd"
sed -i 's/$/\r/' "$p/README.txt"
rm -f "$out/$n.zip"
(cd "$work" && zip -qr "$out/$n.zip" "$n")

n=snowsky-echo-os-$ver-linux-simulator
p=$work/$n
mkdir -p "$p"
common "$p" "Start: sudo apt install libsdl2-2.0-0 ffmpeg, then ./start.sh"
strip -o "$p/echo-sim" "$work/linux/rechord_sim_echo"
printf '#!/bin/sh\ncd "$(dirname "$0")" && exec ./echo-sim --scale 2 demo.img\n' > "$p/start.sh"
chmod +x "$p/start.sh"
tar -C "$work" -czf "$out/$n.tar.gz" "$n"

cp design/ui-preview.html "$out/"
ls -l "$out"
